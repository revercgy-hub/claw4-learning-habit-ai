#include "claw4_audio.h"
#include "config.h"
#include "board_algorithms.h"
#include <algorithm>
#include <array>
#include <utility>
#include <esp_log.h>
#include <esp_timer.h>
#include <cmath>

Claw4Audio::Claw4Audio(std::function<void(bool)> amplifier)
    : amplifier_(std::move(amplifier)) {
    duplex_ = true;
    input_sample_rate_ = output_sample_rate_ = 16000;
    input_reference_ = true;
    input_channels_ = 2; // Metalio interleaved microphone / reference slots.
    i2s_chan_config_t channels = I2S_CHANNEL_DEFAULT_CONFIG(XIAOZHI_I2S_PORT(0), I2S_ROLE_SLAVE);
    channels.dma_desc_num = AUDIO_CODEC_DMA_DESC_NUM;
    channels.dma_frame_num = AUDIO_CODEC_DMA_FRAME_NUM;
    channels.auto_clear_after_cb = true;
    ESP_ERROR_CHECK(i2s_new_channel(&channels, &tx_handle_, &rx_handle_));
    i2s_std_config_t config = {};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk = AUDIO_BCLK;
    config.gpio_cfg.ws = AUDIO_WS;
    config.gpio_cfg.dout = AUDIO_DOUT;
    config.gpio_cfg.din = AUDIO_DIN;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle_, &config));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_handle_, &config));
    ESP_LOGI("Claw4Audio", "I2S slave 16kHz stereo32; mic+reference; bounded IO");
    ESP_LOGI("Claw4Audio", "Software playback reference delay_frames=%u source=accepted_post_volume_TX alignment=uncalibrated",
             unsigned(kPlaybackReferenceDelayFrames));
}

void Claw4Audio::BeginReferenceSession() {
    std::lock_guard<std::mutex> lock(reference_mutex_);
    playback_reference_.Begin();
    last_reference_write_us_ = 0;
}

void Claw4Audio::EndReferenceSession() {
    std::lock_guard<std::mutex> lock(reference_mutex_);
    playback_reference_.End();
    last_reference_write_us_ = 0;
}

void Claw4Audio::EnableInput(bool enable) {
    std::lock_guard<std::mutex> lock(input_mutex_);
    if (input_enabled_ == enable) return;
    ESP_ERROR_CHECK(enable ? i2s_channel_enable(rx_handle_) : i2s_channel_disable(rx_handle_));
    AudioCodec::EnableInput(enable);
}

void Claw4Audio::EnableOutput(bool enable) {
    std::lock_guard<std::mutex> lock(output_mutex_);
    if (output_enabled_ == enable) return;
    if (!enable) amplifier_(false);
    ESP_ERROR_CHECK(enable ? i2s_channel_enable(tx_handle_) : i2s_channel_disable(tx_handle_));
    if (enable) BeginReferenceSession();
    else EndReferenceSession();
    if (enable) amplifier_(true);
    AudioCodec::EnableOutput(enable);
}

bool Claw4Audio::InputData(std::vector<int16_t>& data) {
    const int read = Read(data.data(), static_cast<int>(data.size()));
    if (read != static_cast<int>(data.size())) {
        std::fill(data.begin(), data.end(), 0);
        return false; // Never feed an uninitialized/partial frame to the AFE.
    }
    return true;
}

int Claw4Audio::Read(int16_t* dest, int samples) {
    std::lock_guard<std::mutex> lock(input_mutex_);
    if (!input_enabled_ || samples <= 0) return 0;
    std::array<int32_t, 256> buffer{};
    int total = 0;
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    uint64_t frame_mic_energy = 0;
    uint32_t frame_mic_peak = 0;
    uint32_t frame_mic_samples = 0;
#endif
    while (total < samples) {
        const int count = std::min(samples - total, static_cast<int>(buffer.size()));
        size_t bytes = 0;
        const auto err = i2s_channel_read(rx_handle_, buffer.data(), count * sizeof(int32_t),
                                          &bytes, 200);
        if (err != ESP_OK || bytes != count * sizeof(int32_t)) {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            ++m1_i2s_read_failures_;
            {
                std::lock_guard<std::mutex> reference_lock(reference_mutex_);
                if (audio_window_start_us_ == 0) audio_window_start_us_ = esp_timer_get_time();
                ++audio_window_.rx_fail;
                if (reference_write_in_flight_) ++audio_window_.rx_fail_inflight;
            }
            ReportM1InputStats();
            ReportAudioWindow();
#endif
#if CONFIG_CLAW4_M0_DIAGNOSTICS
            ++read_failures_;
            ReportInputStats();
#endif
            return 0;
        }
        std::lock_guard<std::mutex> reference_lock(reference_mutex_);
        const int64_t now = esp_timer_get_time();
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        if (audio_window_start_us_ == 0) audio_window_start_us_ = now;
#endif
        if (!reference_write_in_flight_ && last_reference_write_us_ != 0 &&
            now - last_reference_write_us_ >= kReferenceIdleResetUs) {
            playback_reference_.End();
            last_reference_write_us_ = 0;
        }
        for (int i = 0; i < count; ++i) {
            // Candidate 05 measured full-width slots; >>12 added 24 dB before
            // saturation. Normalize first; any later gain must be explicit.
            dest[total + i] = claw4::DecodePcm16(buffer[i]);
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            if ((total + i) % 2 == 0) {
                const int64_t value = dest[total + i];
                const uint32_t magnitude = static_cast<uint32_t>(value < 0 ? -value : value);
                frame_mic_energy += static_cast<uint64_t>(value * value);
                frame_mic_peak = std::max(frame_mic_peak, magnitude);
                ++frame_mic_samples;
                audio_window_.mic_energy += static_cast<uint64_t>(value * value);
                ++audio_window_.rx_frames;
            }
#endif
            if ((total + i) % 2 == 1) {
                // Hardware R slot was silent on Candidate20. Feed the accepted
                // post-volume TX stream as an uncalibrated AFE reference.
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
                const bool active = playback_reference_.active();
                bool valid = false;
                dest[total + i] = playback_reference_.Next(&valid);
                if (valid) {
                    ++audio_window_.ref_valid;
                    if (dest[total + i] == 0) ++audio_window_.ref_zero;
                    const int64_t ref = dest[total + i];
                    audio_window_.ref_energy += static_cast<uint64_t>(ref * ref);
                } else {
                    ++audio_window_.ref_shortage;
                    if (!active) ++audio_window_.ref_inactive;
                    if (active) ++audio_window_.ref_underflow;
                    if (reference_write_in_flight_) ++audio_window_.ref_shortage_inflight;
                }
#else
                dest[total + i] = playback_reference_.Next();
#endif
            }
#if CONFIG_CLAW4_M0_DIAGNOSTICS
            const unsigned channel = (total + i) % 2;
            // ch=1 describes the AFE reference; raw_peak_ is the physical RX.
            const int64_t value = dest[total + i];
            const uint32_t magnitude = value < 0 ? -value : value;
            energy_[channel] += value * value;
            peak_[channel] = std::max(peak_[channel], magnitude);
            if (claw4::IsNearFullScalePcm16(dest[total + i])) {
                ++near_full_scale_[channel];
            }
            const int64_t raw = buffer[i];
            raw_peak_[channel] = std::max(raw_peak_[channel], uint32_t(raw < 0 ? -raw : raw));
            // Full-width normalization has no out-of-range conversion. Raw
            // near-full-scale peaks still need independent source analysis.
            if (tx_nonzero_active_.load(std::memory_order_relaxed)) {
                ++tx_overlap_samples_[channel];
                tx_overlap_peak_[channel] = std::max(tx_overlap_peak_[channel], magnitude);
            }
            ++samples_[channel];
#endif
        }
        total += count;
    }
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    m1_mic_energy_ += frame_mic_energy;
    m1_mic_peak_ = std::max(m1_mic_peak_, frame_mic_peak);
    m1_mic_samples_ += frame_mic_samples;
#endif
    ReportReferenceStats();
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    ReportM1InputStats();
    ReportAudioWindow();
#endif
#if CONFIG_CLAW4_M0_DIAGNOSTICS
    ReportInputStats();
#endif
    return total;
}

#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
void Claw4Audio::ReportAudioWindow() {
    int64_t now = 0;
    AudioWindow window;
    int64_t start = 0;
    bool active = false;
    unsigned pending = 0;
    {
        std::lock_guard<std::mutex> lock(reference_mutex_);
        now = esp_timer_get_time();
        if (audio_window_start_us_ == 0) audio_window_start_us_ = now;
        if (now - audio_window_start_us_ < 1000000) return;
        start = audio_window_start_us_;
        audio_window_start_us_ = now;
        window = audio_window_;
        audio_window_ = {};
        active = playback_reference_.active();
        pending = static_cast<unsigned>(playback_reference_.pending_size());
    }
    // esp_timer uptime bounds codec bookkeeping instants. TX count is driver
    // acceptance, not speaker onset or physical acoustic alignment.
    ESP_LOGI("Claw4Audio", "M1_AUDIO_WINDOW t0=%lld t1=%lld rx=%u rx_fail=%u rx_fail_tx=%u tx=%u ref_ok=%u ref_zero=%u ref_short=%u short_tx=%u",
             static_cast<long long>(start), static_cast<long long>(now),
             unsigned(window.rx_frames), unsigned(window.rx_fail),
             unsigned(window.rx_fail_inflight), unsigned(window.tx_frames),
             unsigned(window.ref_valid), unsigned(window.ref_zero),
             unsigned(window.ref_shortage), unsigned(window.ref_shortage_inflight));
    ESP_LOGI("Claw4Audio", "M1_AUDIO_ENERGY t1=%lld mic_sum_sq=%llu ref_sum_sq=%llu tx_calls=%u tx_write_us_max=%u inactive=%u underflow=%u active=%u pending=%u",
             static_cast<long long>(now),
             static_cast<unsigned long long>(window.mic_energy),
             static_cast<unsigned long long>(window.ref_energy),
             unsigned(window.tx_calls), unsigned(window.tx_write_us_max),
             unsigned(window.ref_inactive), unsigned(window.ref_underflow),
             unsigned(active), pending);
}

void Claw4Audio::ReportM1InputStats() {
    const int64_t now = esp_timer_get_time();
    if (last_m1_stats_us_ == 0) {
        last_m1_stats_us_ = now;
        return;
    }
    if (now - last_m1_stats_us_ < 1000000) return;
    const unsigned rms = m1_mic_samples_
        ? static_cast<unsigned>(std::sqrt(double(m1_mic_energy_) / m1_mic_samples_)) : 0;
    ESP_LOGI("Claw4Audio", "M1_INPUT_DIAG mic_n=%u rms=%u peak=%u i2s_read_failures=%u",
             unsigned(m1_mic_samples_), rms, unsigned(m1_mic_peak_),
             unsigned(m1_i2s_read_failures_));
    m1_mic_energy_ = 0;
    m1_mic_peak_ = 0;
    m1_mic_samples_ = 0;
    m1_i2s_read_failures_ = 0;
    last_m1_stats_us_ = now;
}
#endif

void Claw4Audio::ReportReferenceStats() {
    const int64_t now = esp_timer_get_time();
    if (now - last_reference_stats_us_ < 1000000) return;
    last_reference_stats_us_ = now;
    claw4::PlaybackReferenceDelay::Stats stats;
    bool active;
    unsigned pending;
    {
        std::lock_guard<std::mutex> lock(reference_mutex_);
        stats = playback_reference_.TakeStats();
        active = playback_reference_.active();
        pending = static_cast<unsigned>(playback_reference_.pending_size());
    }
    ESP_LOGI("Claw4Audio", "TX_REFERENCE source=accepted_software_post_volume delay_frames=%u alignment=uncalibrated active=%u overflow=%u underflow=%u stale_writes=%u discarded=%u pending=%u",
             unsigned(kPlaybackReferenceDelayFrames), unsigned(active),
             unsigned(stats.overflow), unsigned(stats.underflow),
             unsigned(stats.stale_writes), unsigned(stats.discarded), pending);
}

#if CONFIG_CLAW4_M0_DIAGNOSTICS
void Claw4Audio::ReportInputStats() {
    const int64_t now = esp_timer_get_time();
    if (now - last_stats_us_ < 1000000) return;
    for (unsigned ch = 0; ch < 2; ++ch) {
        const unsigned rms = samples_[ch] ? unsigned(std::sqrt(double(energy_[ch]) / samples_[ch])) : 0;
        ESP_LOGI("Claw4Audio", "INPUT ch=%u n=%u rms=%u peak=%u near_full_scale_n=%u raw_peak=%u read_failures=%u tx_overlap_n=%u tx_overlap_peak=%u tx_frames=%u",
                 ch, unsigned(samples_[ch]), rms, unsigned(peak_[ch]), unsigned(near_full_scale_[ch]),
                 unsigned(raw_peak_[ch]), unsigned(read_failures_), unsigned(tx_overlap_samples_[ch]),
                 unsigned(tx_overlap_peak_[ch]), unsigned(tx_frames_.load()));
        energy_[ch] = peak_[ch] = near_full_scale_[ch] = raw_peak_[ch] = samples_[ch] = 0;
        tx_overlap_samples_[ch] = tx_overlap_peak_[ch] = 0;
    }
    read_failures_ = 0;
    last_stats_us_ = now;
}
#endif

int Claw4Audio::Write(const int16_t* data, int samples) {
    std::lock_guard<std::mutex> lock(output_mutex_);
    if (!output_enabled_ || samples <= 0) return 0;
    uint64_t reference_token = 0;
    {
        std::lock_guard<std::mutex> reference_lock(reference_mutex_);
        // A new burst can arrive before RX has had a chance to flush idle TX.
        // Clear the old queue before accepting its first new sample.
        const int64_t now = esp_timer_get_time();
        if (last_reference_write_us_ != 0 &&
            now - last_reference_write_us_ >= kReferenceIdleResetUs) {
            playback_reference_.End();
            last_reference_write_us_ = 0;
        }
        // Duplex output may remain enabled between utterances. Recover after
        // a bounded queue overflow without taking over upstream playback.
        if (!playback_reference_.active()) playback_reference_.Begin();
        reference_token = playback_reference_.token();
        reference_write_in_flight_ = true;
    }
    std::array<int32_t, 512> buffer{};
    const int volume = std::clamp(PreviewVolume(), 0, 100);
    const int64_t factor = int64_t(volume) * volume * 65536 / 10000;
    int total = 0;
    while (total < samples) {
        const int count = std::min(samples - total, 256);
        for (int i = 0; i < count; ++i) {
            const auto sample = static_cast<int32_t>(std::clamp<int64_t>(
                int64_t(data[total + i]) * factor, INT32_MIN, INT32_MAX));
            buffer[i * 2] = buffer[i * 2 + 1] = sample;
        }
        size_t bytes = 0;
#if CONFIG_CLAW4_M0_DIAGNOSTICS
        tx_nonzero_active_.store(std::any_of(buffer.begin(), buffer.begin() + count * 2,
                                            [](int32_t value) { return value != 0; }));
#endif
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        const int64_t write_start_us = esp_timer_get_time();
#endif
        const auto err = i2s_channel_write(tx_handle_, buffer.data(), count * 2 * sizeof(int32_t),
                                           &bytes, 200);
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        const int64_t write_elapsed_us = esp_timer_get_time() - write_start_us;
#endif
#if CONFIG_CLAW4_M0_DIAGNOSTICS
        tx_nonzero_active_.store(false);
        tx_frames_.fetch_add(bytes / (2 * sizeof(int32_t)));
#endif
        const int written_frames = static_cast<int>(bytes / (2 * sizeof(int32_t)));
        {
            std::lock_guard<std::mutex> reference_lock(reference_mutex_);
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            if (audio_window_start_us_ == 0) audio_window_start_us_ = esp_timer_get_time();
            audio_window_.tx_frames += static_cast<uint32_t>(written_frames);
            ++audio_window_.tx_calls;
            audio_window_.tx_write_us_max = std::max(audio_window_.tx_write_us_max,
                static_cast<uint32_t>(std::min<int64_t>(write_elapsed_us, UINT32_MAX)));
#endif
            if (written_frames > 0) last_reference_write_us_ = esp_timer_get_time();
            for (int i = 0; i < written_frames; ++i) {
                playback_reference_.Push(reference_token, claw4::DecodePcm16(buffer[i * 2]));
            }
        }
        total += static_cast<int>(bytes / (2 * sizeof(int32_t)));
        if (err != ESP_OK || bytes != count * 2 * sizeof(int32_t)) {
            {
                std::lock_guard<std::mutex> reference_lock(reference_mutex_);
                reference_write_in_flight_ = false;
            }
            ESP_LOGW("Claw4Audio", "I2S output incomplete: %s", esp_err_to_name(err));
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            ReportAudioWindow();
#endif
            return total;
        }
    }
    {
        std::lock_guard<std::mutex> reference_lock(reference_mutex_);
        reference_write_in_flight_ = false;
    }
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    ReportAudioWindow();
#endif
    return total;
}
