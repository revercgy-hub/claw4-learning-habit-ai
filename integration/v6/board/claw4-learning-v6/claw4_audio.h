#pragma once
#include "audio/audio_codec.h"
#include "board_algorithms.h"
#include <functional>
#include <mutex>
#include <cstdint>
#include <cstddef>
#include <atomic>

// Only the electrical codec adapter. XiaoZhi owns capture, AFE and voice state.
class Claw4Audio final : public AudioCodec {
public:
    explicit Claw4Audio(std::function<void(bool)> amplifier);
    // Electrical TX reference session; XiaoZhi retains playback and wake ownership.
    // The upstream persistent setter writes NVS. Local preview changes are volatile.
    void PreviewVolume(int value) { preview_volume_.store(value); }
    int PreviewVolume() const {
        int value = preview_volume_.load();
        return value < 0 ? output_volume() : value;
    }
    void SetOutputVolume(int value) override {
        AudioCodec::SetOutputVolume(value);
        preview_volume_.store(-1);
    }
    void BeginReferenceSession();
    void EndReferenceSession();
    void EnableInput(bool enable) override;
    void EnableOutput(bool enable) override;
    bool InputData(std::vector<int16_t>& data) override;
protected:
    int Read(int16_t* data, int samples) override;
    int Write(const int16_t* data, int samples) override;
private:
    // Zero is an uncalibrated software ordering baseline, not acoustic alignment.
    static constexpr std::size_t kPlaybackReferenceDelayFrames = 0;
    // Duplex TX can stay enabled across utterances. Drop queued samples after
    // an idle gap so an old reference cannot survive indefinitely.
    static constexpr int64_t kReferenceIdleResetUs = 250000;
    std::function<void(bool)> amplifier_;
    std::atomic<int> preview_volume_{-1};
    std::mutex input_mutex_;
    std::mutex output_mutex_;
    std::mutex reference_mutex_;
    claw4::PlaybackReferenceDelay playback_reference_{
        kPlaybackReferenceDelayFrames};
    int64_t last_reference_write_us_ = 0; // Protected by reference_mutex_.
    bool reference_write_in_flight_ = false; // Protected by reference_mutex_.
    int64_t last_reference_stats_us_ = 0;
    void ReportReferenceStats();
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    struct AudioWindow {
        uint64_t mic_energy = 0, ref_energy = 0;
        uint32_t rx_frames = 0, rx_fail = 0, rx_fail_inflight = 0;
        uint32_t tx_frames = 0, tx_calls = 0, tx_write_us_max = 0;
        uint32_t ref_valid = 0, ref_zero = 0, ref_shortage = 0;
        uint32_t ref_shortage_inflight = 0, ref_inactive = 0, ref_underflow = 0;
    } audio_window_;
    int64_t audio_window_start_us_ = 0; // Protected by reference_mutex_.
    void ReportAudioWindow();
    uint64_t m1_mic_energy_ = 0;
    uint32_t m1_mic_peak_ = 0;
    uint32_t m1_mic_samples_ = 0;
    uint32_t m1_i2s_read_failures_ = 0;
    int64_t last_m1_stats_us_ = 0;
    void ReportM1InputStats();
#endif
#if CONFIG_CLAW4_M0_DIAGNOSTICS
    uint64_t energy_[2]{};
    uint32_t peak_[2]{};
    uint32_t near_full_scale_[2]{};
    uint32_t raw_peak_[2]{};
    uint32_t samples_[2]{};
    uint32_t read_failures_ = 0;
    uint32_t tx_overlap_samples_[2]{};
    uint32_t tx_overlap_peak_[2]{};
    std::atomic<bool> tx_nonzero_active_{false};
    std::atomic<uint32_t> tx_frames_{0};
    int64_t last_stats_us_ = 0;
    void ReportInputStats();
#endif
};
