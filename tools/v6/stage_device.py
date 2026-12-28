"""Create a fresh, exact-SHA XiaoZhi build tree with the reviewed Claw4 overlay."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path
from baseline import ROOT, verify_checkout

NVS_ERASE_ANCHOR = '''    // Initialize NVS flash for WiFi configuration
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing NVS flash to fix corruption");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);'''

NVS_FAIL_CLOSED = '''    // Preserve live NVS on initialization errors; recovery needs separate review.
    esp_err_t ret = nvs_flash_init();
    ESP_ERROR_CHECK(ret);'''

PREFLIGHT_OTA_URL = 'http://192.168.3.100:7443/xiaozhi/ota/'
PREFLIGHT_WS_URL = 'ws://192.168.3.100:7444/xiaozhi/v1/'

M1_ENDPOINT_PATCHES = {
    'main/ota.cc': (
        ('''    Settings settings("wifi", false);
    std::string url = settings.GetString("ota_url");
    if (url.empty()) {
        url = CONFIG_OTA_URL;
    }
    return url;''', '''    // M1 preflight never uses persisted wifi/ota_url.
    constexpr char kOtaUrl[] = "http://192.168.3.100:7443/xiaozhi/ota/";
    if (std::string(CONFIG_OTA_URL) != kOtaUrl) {
        ESP_LOGE(TAG, "M1 preflight OTA build URL mismatch");
        return {};
    }
    return kOtaUrl;'''),
        ('''    if (url.length() < 10) {
        ESP_LOGE(TAG, "Check version URL is not properly set");''', '''    if (url != "http://192.168.3.100:7443/xiaozhi/ota/") {
        ESP_LOGE(TAG, "M1 preflight OTA URL rejected");'''),
        ('''    has_activation_code_ = false;
    has_activation_challenge_ = false;''', '''    // Reject the response before any persistent protocol setting is changed.
    cJSON *preflight_ws = cJSON_GetObjectItem(root, "websocket");
    cJSON *preflight_url = cJSON_GetObjectItem(preflight_ws, "url");
    if (!cJSON_IsObject(preflight_ws) || !cJSON_IsString(preflight_url) ||
        std::string(preflight_url->valuestring) != "ws://192.168.3.100:7444/xiaozhi/v1/") {
        ESP_LOGE(TAG, "M1 preflight WebSocket URL rejected");
        cJSON_Delete(root);
        return std::unexpected(NetworkError::InvalidArgument());
    }
    has_activation_code_ = false;
    has_activation_challenge_ = false;'''),
        ('''    has_mqtt_config_ = false;
    cJSON *mqtt = cJSON_GetObjectItem(root, "mqtt");
    if (cJSON_IsObject(mqtt)) {
        Settings settings("mqtt", true);
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, mqtt) {
            if (cJSON_IsString(item)) {
                if (settings.GetString(item->string) != item->valuestring) {
                    settings.SetString(item->string, item->valuestring);
                }
            } else if (cJSON_IsNumber(item)) {
                if (settings.GetInt(item->string) != item->valueint) {
                    settings.SetInt(item->string, item->valueint);
                }
            }
        }
        has_mqtt_config_ = true;
    } else {
        ESP_LOGI(TAG, "No mqtt section found !");
    }''', '''    // Ignore any MQTT response and retain existing NVS bytes unchanged.
    has_mqtt_config_ = false;'''),
    ),
    'main/application.cc': (
        ('''    mcp_server.AddCommonTools();
    mcp_server.AddUserOnlyTools();''', '''    mcp_server.AddCommonTools();
    // M1 preflight excludes user-only tools with arbitrary HTTP/upgrade URLs.'''),
        ('''    // Check for new assets version
    CheckAssetsVersion();

    // Check for new firmware version
    CheckNewVersion();

    // Initialize the protocol
    InitializeProtocol();''', '''    // Keep the same activation worker until the fixed NAS configuration is valid.
    constexpr int kInitialRetryMs = 2000;
    constexpr int kMaxRetryMs = 30000;
    int retry_ms = kInitialRetryMs;
    for (;;) {
        const auto check = ota_->CheckVersion();
        if (check && ota_->HasWebsocketConfig()) {
            break;
        }
        ESP_LOGW(TAG, "Voice configuration unavailable, retrying in %d ms", retry_ms);
        if (retry_ms == kInitialRetryMs) {
            Schedule([this]() {
                if (GetDeviceState() == kDeviceStateActivating) {
                    // Local features require idle even while the voice service is unavailable.
                    SetDeviceState(kDeviceStateIdle);
                    Board::GetInstance().GetDisplay()->ShowNotification("语音服务暂不可用，正在重连");
                }
            });
        }
        vTaskDelay(pdMS_TO_TICKS(retry_ms));
        retry_ms = retry_ms >= kMaxRetryMs / 2 ? kMaxRetryMs : retry_ms * 2;
    }
    // MAIN_EVENT_ACTIVATION_DONE publishes the protocol on the main task.'''),
        ('''    ESP_LOGI(TAG, "Activation done");

    SystemInfo::PrintHeapStats();''', '''    const bool recovered = GetDeviceState() == kDeviceStateIdle;
    InitializeProtocol();
    ESP_LOGI(TAG, "Activation done");

    SystemInfo::PrintHeapStats();'''),
        ('''    // Protocol start may have already raised MAIN_EVENT_ERROR. Do not replace
    // that alert with the "ready" UI/sound — the main loop can process both
    // events back-to-back because the activation task is lower priority.''', '''    // Preserve a real protocol error raised during initialization.'''),
        ('''    if (!has_error) {
        auto display = Board::GetInstance().GetDisplay();
        std::string message = std::string(Lang::Strings::VERSION) + ota_->GetCurrentVersion();''', '''    if (!has_error) {
        // An idle-to-idle recovery does not emit MAIN_EVENT_STATE_CHANGED.
        DismissAlert();
        if (recovered && protocol_ && GetDeviceState() == kDeviceStateIdle) {
#if CONFIG_CLAW4_TIMER_PREVIEW
            // The ringer owns wake restoration until its playback drains.
            if (!Claw4TimerPreviewIsRinging() && !IsChatInterrupted())
#endif
                audio_service_.EnableWakeWordDetection(true);
        }
        auto display = Board::GetInstance().GetDisplay();
        std::string message = std::string(Lang::Strings::VERSION) + ota_->GetCurrentVersion();'''),
        ('''    if (!has_error) {
        Schedule([this]() {
            // Play the success sound to indicate the device is ready''', '''    if (!has_error && !recovered) {
        Schedule([this]() {
            // Play the success sound to indicate the device is ready'''),
        ('''    if (ota_->HasMqttConfig()) {
        protocol_ = std::make_unique<MqttProtocol>();
    } else if (ota_->HasWebsocketConfig()) {
        protocol_ = std::make_unique<WebsocketProtocol>();
    } else {
        ESP_LOGW(TAG, "No protocol specified in the OTA config, using MQTT");
        protocol_ = std::make_unique<MqttProtocol>();
    }''', '''    // M1 preflight has no MQTT fallback, even with persisted MQTT settings.
    if (!ota_->HasWebsocketConfig()) {
        last_error_message_ = "M1 preflight WebSocket configuration missing";
        xEventGroupSetBits(event_group_, MAIN_EVENT_ERROR);
        return;
    }
    protocol_ = std::make_unique<WebsocketProtocol>();'''),
        ('''            Schedule([this, url = std::string(audio_url->valuestring),
                      subtitles = std::move(subtitles)]() mutable {
                StartNotification(std::move(url), std::move(subtitles));
            });''', '''            // M1 preflight forbids notify HTTP URLs; TTS packets still use WebSocket audio.
            ESP_LOGW(TAG, "M1 preflight ignored notify audio URL");'''),
        ('''bool Application::UpgradeFirmware(const std::string& url, const std::string& version) {
    auto& board = Board::GetInstance();''', '''bool Application::UpgradeFirmware(const std::string& url, const std::string& version) {
    // No firmware writes from any M1 preflight caller.
    (void)url;
    (void)version;
    ESP_LOGE(TAG, "M1 preflight firmware upgrade disabled");
    return false;
    auto& board = Board::GetInstance();'''),
    ),
    'main/protocols/websocket_protocol.cc': (
        ('''    std::string url = settings.GetString("url");
    std::string token = settings.GetString("token");''', '''    std::string url = settings.GetString("url");
    if (url != "ws://192.168.3.100:7444/xiaozhi/v1/") {
        ESP_LOGE(TAG, "M1 preflight WebSocket URL rejected");
        SetError(Lang::Strings::SERVER_NOT_CONNECTED, url);
        return false;
    }
    std::string token = settings.GetString("token");'''),
    ),
}

# These anchors are from the pinned XiaoZhi AfeAudioEngine. A separate low-priority
# reporter logs; Feed and ProcessingTask only touch atomics.
M1_AFE_DIAG_PATCHES = {
    'main/audio/engines/afe_audio_engine.h': (
        ('#include <esp_afe_sr_models.h>\n',
         '#include <esp_afe_sr_models.h>\n#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS\nstruct M1AfeDiagState;\n#endif\n'),
        ('    std::atomic<uint32_t> control_generation_{0};\n',
         '''    std::atomic<uint32_t> control_generation_{0};
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    // The reporter owns a separate reference and never accesses this engine.
    M1AfeDiagState* m1_diag_ = nullptr;
    static void ReportM1AfeStats(M1AfeDiagState* state);
#endif
'''),
    ),
    'main/audio/engines/afe_audio_engine.cc': (
        ('#include <sstream>\n',
         '#include <sstream>\n#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS\n#include <new>\n#include <mutex>\n#include <esp_timer.h>\n#endif\n'),
        ('''#define TAG "AfeAudioEngine"

#if CONFIG_USE_AUDIO_PROCESSOR''',
         '''#define TAG "AfeAudioEngine"

#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
// M1_AFE_RUNTIME_DIAG: aggregate counters only. The reporter owns an independent
// reference, so engine destruction never waits for a lower-priority task.
struct M1AfeDiagState {
    std::atomic<uint32_t> references{1};
    std::atomic<bool> stop{false};
    std::atomic<bool> wake_enabled{false};
    std::atomic<bool> afe_active{false};
    std::atomic<uint32_t> feed_calls{0};
    std::atomic<uint32_t> feed_samples{0};
    std::atomic<uint32_t> feed_chunks{0};
    std::atomic<uint32_t> fetch_ok{0};
    std::atomic<uint32_t> fetch_fail{0};
    std::atomic<uint32_t> fetch_other{0};
    std::atomic<uint32_t> wake_detected{0};
    std::atomic<uint32_t> wake_other{0};
    std::atomic<uint32_t> wakenet_enable_apply{0};
    std::atomic<uint32_t> wakenet_disable_apply{0};
    // Cumulative control evidence survives gaps between serial captures.
    std::atomic<uint32_t> wakenet_enable_total{0};
    std::atomic<uint32_t> wakenet_disable_total{0};
    std::atomic<int32_t> wakenet_enable_rc{0};
    std::atomic<int32_t> wakenet_disable_rc{0};
    // Only ApplyAfeControls and the reporter touch this brief snapshot lock.
    std::mutex aec_mutex;
    bool aec_requested = false;
    uint32_t aec_apply_total = 0;
    int32_t aec_latest_rc = 0;
};

static void ReleaseM1AfeDiagState(M1AfeDiagState* state) {
    if (state->references.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        delete state;
    }
}
#endif

#if CONFIG_USE_AUDIO_PROCESSOR'''),
        ('''AfeAudioEngine::~AfeAudioEngine() {
    custom_wake_word_.reset();''',
         '''AfeAudioEngine::~AfeAudioEngine() {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    if (m1_diag_ != nullptr) {
        m1_diag_->stop.store(true, std::memory_order_release);
        ReleaseM1AfeDiagState(m1_diag_);
        m1_diag_ = nullptr;
    }
#endif
    custom_wake_word_.reset();'''),
        ('''    ESP_LOGI(TAG, "After AFE create: free=%u min=%u largest=%u",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    return true;''',
         '''    ESP_LOGI(TAG, "After AFE create: free=%u min=%u largest=%u",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    m1_diag_ = new (std::nothrow) M1AfeDiagState();
    if (m1_diag_ != nullptr) {
        // One reference belongs to this engine; the second belongs to the task.
        m1_diag_->references.fetch_add(1, std::memory_order_relaxed);
        const BaseType_t created = xTaskCreate(
            [](void* arg) {
                auto* state = static_cast<M1AfeDiagState*>(arg);
                while (!state->stop.load(std::memory_order_acquire)) {
                    vTaskDelay(pdMS_TO_TICKS(1000));
                    if (state->stop.load(std::memory_order_acquire)) break;
                    AfeAudioEngine::ReportM1AfeStats(state);
                }
                ReleaseM1AfeDiagState(state);
                vTaskDelete(nullptr);
            }, "m1_afe_diag", 4096, m1_diag_, 1, nullptr);
        if (created != pdPASS) {
            ReleaseM1AfeDiagState(m1_diag_);  // Task was not created.
            ReleaseM1AfeDiagState(m1_diag_);  // Engine reference.
            m1_diag_ = nullptr;
        }
    }
    if (m1_diag_ == nullptr) {
        ESP_LOGW(TAG, "M1 AFE diagnostic reporter unavailable");
    }
#endif
    return true;'''),
        ('''void AfeAudioEngine::Feed(std::vector<int16_t>&& data) {
    EventBits_t bits = xEventGroupGetBits(event_group_);''',
         '''void AfeAudioEngine::Feed(std::vector<int16_t>&& data) {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    if (m1_diag_ != nullptr) m1_diag_->feed_calls.fetch_add(1, std::memory_order_relaxed);
#endif
    EventBits_t bits = xEventGroupGetBits(event_group_);'''),
        ('''void AfeAudioEngine::EnableWakeWordDetection(bool enable) {
    if (!HasWakeWord()) {
        return;
    }''',
         '''void AfeAudioEngine::EnableWakeWordDetection(bool enable) {
    if (!HasWakeWord()) {
        return;
    }
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    if (m1_diag_ != nullptr) {
        m1_diag_->wake_enabled.store(enable, std::memory_order_relaxed);
    }
#endif'''),
        ('''    const bool afe_active =
        afe_data_ != nullptr && ((bits & kWakeWordEnabled) ||
                                 (kUseAfeForVoiceProcessing && (bits & kVoiceProcessingEnabled)));
    if (afe_active) {''',
         '''    const bool afe_active =
        afe_data_ != nullptr && ((bits & kWakeWordEnabled) ||
                                 (kUseAfeForVoiceProcessing && (bits & kVoiceProcessingEnabled)));
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    if (m1_diag_ != nullptr) m1_diag_->afe_active.store(afe_active, std::memory_order_relaxed);
#endif
    if (afe_active) {'''),
        ('''    input_buffer_.insert(input_buffer_.end(), data.begin(), data.end());
    size_t chunk_size = afe_iface_->get_feed_chunksize(afe_data_) * codec_->input_channels();
    while (input_buffer_.size() >= chunk_size) {
        afe_iface_->feed(afe_data_, input_buffer_.data());
        input_buffer_.erase(input_buffer_.begin(), input_buffer_.begin() + chunk_size);
    }''',
         '''#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
    if (m1_diag_ != nullptr) {
        m1_diag_->feed_samples.fetch_add(data.size() / codec_->input_channels(),
                                         std::memory_order_relaxed);
    }
#endif
    input_buffer_.insert(input_buffer_.end(), data.begin(), data.end());
    size_t chunk_size = afe_iface_->get_feed_chunksize(afe_data_) * codec_->input_channels();
    while (input_buffer_.size() >= chunk_size) {
        afe_iface_->feed(afe_data_, input_buffer_.data());
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        if (m1_diag_ != nullptr) m1_diag_->feed_chunks.fetch_add(1, std::memory_order_relaxed);
#endif
        input_buffer_.erase(input_buffer_.begin(), input_buffer_.begin() + chunk_size);
    }'''),
        ('''        if (bits & kWakeWordEnabled) {
            afe_iface_->enable_wakenet(afe_data_);
        } else {
            afe_iface_->disable_wakenet(afe_data_);
        }''',
         '''        if (bits & kWakeWordEnabled) {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            const int rc = afe_iface_->enable_wakenet(afe_data_);
            if (m1_diag_ != nullptr) {
                m1_diag_->wakenet_enable_rc.store(rc, std::memory_order_relaxed);
                m1_diag_->wakenet_enable_total.fetch_add(1, std::memory_order_relaxed);
                m1_diag_->wakenet_enable_apply.fetch_add(1, std::memory_order_relaxed);
            }
#else
            afe_iface_->enable_wakenet(afe_data_);
#endif
        } else {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            const int rc = afe_iface_->disable_wakenet(afe_data_);
            if (m1_diag_ != nullptr) {
                m1_diag_->wakenet_disable_rc.store(rc, std::memory_order_relaxed);
                m1_diag_->wakenet_disable_total.fetch_add(1, std::memory_order_relaxed);
                m1_diag_->wakenet_disable_apply.fetch_add(1, std::memory_order_relaxed);
            }
#else
            afe_iface_->disable_wakenet(afe_data_);
#endif
        }'''),
        ('''        if (result == nullptr || result->ret_value == ESP_FAIL) {
            if (result != nullptr) {
                ESP_LOGW(TAG, "AFE fetch failed: %d", result->ret_value);
            }
            continue;
        }

        EventBits_t bits = xEventGroupGetBits(event_group_);
        if (bits & kWakeWordEnabled) {
            HandleWakeWordResult(result);
        }''',
         '''#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        if (result == nullptr || result->ret_value == ESP_FAIL) {
            if (m1_diag_ != nullptr) m1_diag_->fetch_fail.fetch_add(1, std::memory_order_relaxed);
        } else if (result->ret_value == ESP_OK) {
            if (m1_diag_ != nullptr) m1_diag_->fetch_ok.fetch_add(1, std::memory_order_relaxed);
        } else {
            // Upstream still processes this result; keep its status separate.
            if (m1_diag_ != nullptr) m1_diag_->fetch_other.fetch_add(1, std::memory_order_relaxed);
        }
#endif
        if (result == nullptr || result->ret_value == ESP_FAIL) {
            if (result != nullptr) {
                ESP_LOGW(TAG, "AFE fetch failed: %d", result->ret_value);
            }
            continue;
        }

        EventBits_t bits = xEventGroupGetBits(event_group_);
        if (bits & kWakeWordEnabled) {
#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
            if (result->wakeup_state == WAKENET_DETECTED) {
                if (m1_diag_ != nullptr) {
                    m1_diag_->wake_detected.fetch_add(1, std::memory_order_relaxed);
                }
            } else {
                if (m1_diag_ != nullptr) m1_diag_->wake_other.fetch_add(1, std::memory_order_relaxed);
            }
#endif
            HandleWakeWordResult(result);
        }'''),
        ('''void AfeAudioEngine::ProcessingTask() {
    while (true) {''',
         '''#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
void AfeAudioEngine::ReportM1AfeStats(M1AfeDiagState* state) {
    ESP_LOGI(TAG, "M1_AFE_STATE wake=%u active=%u wn_on=%u wn_off=%u detected=%u other=%u",
             unsigned(state->wake_enabled.load(std::memory_order_relaxed)),
             unsigned(state->afe_active.load(std::memory_order_relaxed)),
             unsigned(state->wakenet_enable_apply.exchange(0, std::memory_order_relaxed)),
             unsigned(state->wakenet_disable_apply.exchange(0, std::memory_order_relaxed)),
             unsigned(state->wake_detected.exchange(0, std::memory_order_relaxed)),
             unsigned(state->wake_other.exchange(0, std::memory_order_relaxed)));
    ESP_LOGI(TAG, "M1_AFE_FLOW feed_calls=%u feed_samples=%u feed_chunks=%u fetch_ok=%u fetch_fail=%u fetch_other=%u",
             unsigned(state->feed_calls.exchange(0, std::memory_order_relaxed)),
             unsigned(state->feed_samples.exchange(0, std::memory_order_relaxed)),
             unsigned(state->feed_chunks.exchange(0, std::memory_order_relaxed)),
             unsigned(state->fetch_ok.exchange(0, std::memory_order_relaxed)),
             unsigned(state->fetch_fail.exchange(0, std::memory_order_relaxed)),
             unsigned(state->fetch_other.exchange(0, std::memory_order_relaxed)));
    ESP_LOGI(TAG, "M1_AFE_CTL on_total=%u on_rc=%d off_total=%u off_rc=%d",
             unsigned(state->wakenet_enable_total.load(std::memory_order_relaxed)),
             int(state->wakenet_enable_rc.load(std::memory_order_relaxed)),
             unsigned(state->wakenet_disable_total.load(std::memory_order_relaxed)),
             int(state->wakenet_disable_rc.load(std::memory_order_relaxed)));
    int64_t aec_snapshot_us;
    bool aec_requested;
    uint32_t aec_apply_total;
    int32_t aec_latest_rc;
    {
        std::lock_guard<std::mutex> lock(state->aec_mutex);
        aec_snapshot_us = esp_timer_get_time();
        aec_requested = state->aec_requested;
        aec_apply_total = state->aec_apply_total;
        aec_latest_rc = state->aec_latest_rc;
    }
    ESP_LOGI(TAG, "M1_AFE_AEC t_us=%lld requested=%u apply_total=%u latest_rc=%d",
             static_cast<long long>(aec_snapshot_us), unsigned(aec_requested),
             unsigned(aec_apply_total), int(aec_latest_rc));
}
#endif

void AfeAudioEngine::ProcessingTask() {
    while (true) {'''),
        ('''        if (enable_aec) {
            afe_iface_->enable_aec(afe_data_);
        } else {
            afe_iface_->disable_aec(afe_data_);
        }''', '''#if CONFIG_CLAW4_M1_INPUT_DIAGNOSTICS
        const int rc = enable_aec ? afe_iface_->enable_aec(afe_data_)
                                  : afe_iface_->disable_aec(afe_data_);
        if (m1_diag_ != nullptr) {
            std::lock_guard<std::mutex> lock(m1_diag_->aec_mutex);
            m1_diag_->aec_requested = enable_aec;
            m1_diag_->aec_latest_rc = rc;
            if (m1_diag_->aec_apply_total != UINT32_MAX) ++m1_diag_->aec_apply_total;
        }
#else
        if (enable_aec) {
            afe_iface_->enable_aec(afe_data_);
        } else {
            afe_iface_->disable_aec(afe_data_);
        }
#endif'''),
    ),
}


def patch_m1_afe_runtime_diagnostics(destination):
    """Apply the whole pinned-upstream patch, or reject drift without writing."""
    pending = {}
    states = []
    for relative, edits in M1_AFE_DIAG_PATCHES.items():
        path = destination / relative
        source = path.read_text(encoding='utf-8')
        updated = source
        for old, new in edits:
            if updated.count(new) == 1 and old not in updated.replace(new, '', 1):
                states.append('existing')
            elif updated.count(new) == 0 and updated.count(old) == 1:
                states.append('new')
                updated = updated.replace(old, new)
            else:
                raise ValueError(f'Upstream AFE diagnostic anchor drift: {path}: {old[:60]}')
        pending[path] = updated
    if len(set(states)) != 1:
        raise ValueError('Partial AFE diagnostic patch refused')
    if states[0] == 'new':
        for path, updated in pending.items():
            path.write_text(updated, encoding='utf-8', newline='\n')


def patch_m1_endpoints(destination):
    for relative, edits in M1_ENDPOINT_PATCHES.items():
        path = destination / relative
        for old, new in edits:
            replace_once(path, old, new)


def replace_once(path, old, new):
    source = path.read_text(encoding='utf-8')
    if source.count(old) != 1:
        raise ValueError(f'Upstream anchor drift: {path}: {old[:60]}')
    path.write_text(source.replace(old, new), encoding='utf-8', newline='\n')


def m1_input_diagnostics_kconfig(enabled):
    """Keep the M1 opt-in independent of the M0 local diagnostic app."""
    default = 'y' if enabled else 'n'
    return ('\nconfig CLAW4_M1_INPUT_DIAGNOSTICS\n'
            '    bool "Claw4 M1 input-only diagnostic counters"\n'
            '    depends on BOARD_TYPE_CLAW4_LEARNING_V6 && !CLAW4_M0_DIAGNOSTICS\n'
            f'    default {default}\n')


TIMER_PREVIEW_CORE = (
    'learning_domain/ids.h',
    'ports/clock_port.h',
    'ports/reminder_wake_port.h',
    'reminder/reminder_core.cpp',
    'reminder/reminder_core.h',
    'time/time_authority.cpp',
    'time/time_authority.h',
)

TIMER_PREVIEW_KCONFIG = """
config CLAW4_TIMER_PREVIEW
    bool
    depends on BOARD_TYPE_CLAW4_LEARNING_V6 && !CLAW4_M0_DIAGNOSTICS
    default y
"""


def stage_timer_preview(destination):
    core = ROOT / 'firmware/main'
    output = destination / 'main/claw4_timer_core'
    for relative in TIMER_PREVIEW_CORE:
        target = output / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(core / relative, target)
    replace_once(
        destination / 'main/CMakeLists.txt',
        'list(APPEND SOURCES ${BOARD_SOURCES})',
        'list(APPEND SOURCES ${BOARD_SOURCES})\n'
        'if(CONFIG_CLAW4_TIMER_PREVIEW)\n'
        '    list(APPEND SOURCES "claw4_timer_core/reminder/reminder_core.cpp"\n'
        '                        "claw4_timer_core/time/time_authority.cpp")\n'
        '    list(APPEND INCLUDE_DIRS "claw4_timer_core")\n'
        'endif()',
    )
    with (destination / 'main/Kconfig.projbuild').open('a', encoding='utf-8') as output:
        output.write(TIMER_PREVIEW_KCONFIG)
    replace_once(
        destination / 'main/CMakeLists.txt',
        '    EMBED_FILES ${LANG_SOUNDS} ${COMMON_SOUNDS}',
        '    EMBED_FILES ${LANG_SOUNDS} ${COMMON_SOUNDS} ${CLAW4_UI_FONT}',
    )
    replace_once(
        destination / 'main/CMakeLists.txt',
        'idf_component_register(SRCS ${SOURCES}',
        'if(CONFIG_CLAW4_TIMER_PREVIEW)\n'
        '    set(CLAW4_UI_FONT "${PROJECT_DIR}/managed_components/78__xiaozhi-fonts/cbin/font_noto_sans_common_20_4.bin" "${PROJECT_DIR}/managed_components/78__xiaozhi-fonts/cbin/font_noto_sans_common_30_4.bin")\n'
        'endif()\n'
        'idf_component_register(SRCS ${SOURCES}',
    )

    app = destination / 'main/application.cc'
    app_header = destination / 'main/application.h'
    replace_once(app_header, '#include <esp_timer.h>',
                 '#include <esp_timer.h>\n#include "sdkconfig.h"\n#include <atomic>')
    replace_once(
        app_header,
        '    void AbortSpeaking(AbortReason reason);',
        '    void AbortSpeaking(AbortReason reason);\n'
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '    bool PrepareTimerAlarmPlayback();\n'
        '    bool IsChatInterrupted() const { return chat_interrupted_.load(); }\n'
        '    void RequestChatButton(bool listen);\n'
        '#endif',
    )
    replace_once(
        app_header, '    std::deque<std::function<void()>> main_tasks_;',
        '    std::deque<std::function<void()>> main_tasks_;\n'
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '    std::atomic<bool> chat_interrupted_{false};\n'
        '#endif',
    )
    replace_once(
        app, '#include "application.h"',
        '#include "application.h"\n'
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        'bool Claw4TimerPreviewIsRinging();\n'
        '#endif',
    )
    for handler in ('HandleWakeWordDetectedEvent', 'HandleToggleChatEvent', 'HandleStartListeningEvent'):
        anchor = f'void Application::{handler}() {{'
        offline_wake = (
            '    if (!protocol_ && GetDeviceState() == kDeviceStateIdle) {\n'
            '        Board::GetInstance().GetDisplay()->ShowNotification("语音服务暂不可用，正在重连");\n'
            '        audio_service_.EnableWakeWordDetection(true);\n'
            '        return;\n'
            '    }\n'
        ) if handler == 'HandleWakeWordDetectedEvent' else ''
        replace_once(app, anchor, anchor + '\n'
                     '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
                     '    if (Claw4TimerPreviewIsRinging() || IsChatInterrupted()) return;\n'
                     + offline_wake + '#endif')
    replace_once(
        app, 'void Application::AbortSpeaking(AbortReason reason) {',
        """#if CONFIG_CLAW4_TIMER_PREVIEW
void Application::RequestChatButton(bool listen) {
    Schedule([this, listen]() {
        if (Claw4TimerPreviewIsRinging()) return;
        const auto state = GetDeviceState();
        if (listen) {
            if (state != kDeviceStateIdle) return;
            if (!protocol_) {
                Board::GetInstance().GetDisplay()->ShowNotification("语音服务暂不可用，正在重连");
                return;
            }
            if (SetDeviceState(kDeviceStateConnecting)) {
                if (IsChatInterrupted()) ESP_LOGI(TAG, "CHAT_BUTTON resume requested");
                else ESP_LOGI(TAG, "CHAT_BUTTON start requested");
                Schedule([this]() { ContinueOpenAudioChannel(GetDefaultListeningMode()); });
            }
            return;
        }
        if (state != kDeviceStateSpeaking && state != kDeviceStateListening) return;
        chat_interrupted_.store(true);
        SetDeviceState(kDeviceStateIdle);
        audio_service_.EnableVoiceProcessing(false);
        audio_service_.EnableWakeWordDetection(false);
        audio_service_.ResetDecoder();
        while (audio_service_.PopPacketFromSendQueue()) {}
        if (protocol_ && protocol_->IsAudioChannelOpened()) {
            if (state == kDeviceStateSpeaking) AbortSpeaking(kAbortReasonNone);
            protocol_->CloseAudioChannel();
        }
        ESP_LOGI(TAG, "CHAT_BUTTON interrupted");
    });
}

bool Application::PrepareTimerAlarmPlayback() {
    const auto state = GetDeviceState();
    if (state == kDeviceStateIdle) {
        if (audio_service_.IsWakeWordRunning()) audio_service_.EnableWakeWordDetection(false);
        return audio_service_.IsPlaybackIdle();
    }
    if (state != kDeviceStateSpeaking && state != kDeviceStateListening &&
        state != kDeviceStateConnecting) return false;
    if (SetDeviceState(kDeviceStateIdle)) {
        if (protocol_ && protocol_->IsAudioChannelOpened()) protocol_->CloseAudioChannel();
        audio_service_.ResetDecoder();
    }
    return false;
}
#endif

void Application::AbortSpeaking(AbortReason reason) {""",
    )
    replace_once(
        app, '                    aborted_ = false;\n                    SetDeviceState(kDeviceStateSpeaking);',
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '                    if (Claw4TimerPreviewIsRinging() || IsChatInterrupted()) return;\n'
        '#endif\n'
        '                    aborted_ = false;\n                    SetDeviceState(kDeviceStateSpeaking);',
    )
    replace_once(
        app, '    SetListeningMode(mode);\n}\n\nvoid Application::HandleStartListeningEvent()',
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '    if (chat_interrupted_.exchange(false)) ESP_LOGI(TAG, "CHAT_BUTTON resumed");\n'
        '#endif\n'
        '    SetListeningMode(mode);\n}\n\nvoid Application::HandleStartListeningEvent()',
    )
    replace_once(
        app, '                display->SetStatus(Lang::Strings::STANDBY);\n'
        '                display->ClearChatMessages();',
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '                display->SetStatus(IsChatInterrupted() ? "对话已暂停" : Lang::Strings::STANDBY);\n'
        '#else\n'
        '                display->SetStatus(Lang::Strings::STANDBY);\n'
        '#endif\n'
        '                display->ClearChatMessages();',
    )
    replace_once(
        app, '            audio_service_.EnableVoiceProcessing(false);\n'
        '            audio_service_.EnableWakeWordDetection(true);\n'
        '            break;\n        case kDeviceStateConnecting:',
        '            audio_service_.EnableVoiceProcessing(false);\n'
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '            audio_service_.EnableWakeWordDetection(!IsChatInterrupted());\n'
        '#else\n'
        '            audio_service_.EnableWakeWordDetection(true);\n'
        '#endif\n'
        '            break;\n        case kDeviceStateConnecting:',
    )
    replace_once(
        app, '    return aec_mode_ == kAecOff ? kListeningModeAutoStop : kListeningModeRealtime;',
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '    // Capture the next turn only after local speaker playback drains.\n'
        '    return kListeningModeAutoStop;\n'
        '#else\n'
        '    return aec_mode_ == kAecOff ? kListeningModeAutoStop : kListeningModeRealtime;\n'
        '#endif',
    )
    replace_once(
        app, '                // Only AFE wake word can be detected in speaking mode\n'
        '                audio_service_.EnableWakeWordDetection(audio_service_.IsAfeWakeWord());',
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '                audio_service_.EnableWakeWordDetection(false);\n'
        '#else\n'
        '                // Only AFE wake word can be detected in speaking mode\n'
        '                audio_service_.EnableWakeWordDetection(audio_service_.IsAfeWakeWord());\n'
        '#endif',
    )
    replace_once(
        app, '        if (bits & MAIN_EVENT_SEND_AUDIO) {\n'
        '            while (auto packet = audio_service_.PopPacketFromSendQueue()) {',
        '        if (bits & MAIN_EVENT_SEND_AUDIO) {\n'
        '            while (auto packet = audio_service_.PopPacketFromSendQueue()) {\n'
        '#if CONFIG_CLAW4_TIMER_PREVIEW\n'
        '                if (GetDeviceState() == kDeviceStateSpeaking || Claw4TimerPreviewIsRinging() ||\n'
        '                    IsChatInterrupted()) continue;\n'
        '#endif',
    )

    ota = destination / 'main/ota.cc'
    replace_once(ota, '#include "ota.h"', """#include "ota.h"
#include "sdkconfig.h"

#if CONFIG_CLAW4_TIMER_PREVIEW
#include <cstdint>
void Claw4TimerPreviewAcceptTime(int64_t epoch_ms);
#endif""")
    replace_once(
        ota,
        '            settimeofday(&tv, NULL);\n            has_server_time_ = true;',
        """            const int clock_update_result = settimeofday(&tv, NULL);
            has_server_time_ = true;
#if CONFIG_CLAW4_TIMER_PREVIEW
            // Use the UTC value from the fixed LAN OTA response, before the
            // legacy display-clock timezone adjustment.
            const double utc_ms = timestamp->valuedouble;
            if (clock_update_result == 0 &&
                utc_ms >= 1735689600000.0 && utc_ms < 4102444800000.0) {
                Claw4TimerPreviewAcceptTime(static_cast<int64_t>(utc_ms));
            }
#endif""",
    )


LEARNING_PREVIEW_CORE = (
    'application/coordinator.cpp', 'application/learning_voice_commands.cpp',
    'application/learning_voice_exchange.cpp',
    'learning_domain/reducer.cpp', 'sync/outbox_core.cpp', 'sync/backend_client.cpp',
    'sync/wire_codec.cpp', 'ui/presenters.cpp',
    'accelerator/accelerator_text.cpp', 'accelerator/accelerator_codec.cpp',
    'accelerator/accelerator_client.cpp', 'accelerator/accelerator_session.cpp',
)
LEARNING_PREVIEW_ADAPTER = (
    'device/core/outbox_codec.cpp', 'device/core/outbox_codec.h',
    'device/ports/nvs_outbox_storage.cpp', 'device/ports/nvs_outbox_storage.h',
    'device/ports/nvs_backend_provisioning.cpp', 'device/ports/nvs_backend_provisioning.h',
)


def stage_learning_preview(destination):
    output = destination / 'main/claw4_learning_core'
    core = ROOT / 'firmware/main'
    inputs = {}
    for source in sorted(core.rglob('*.h')):
        inputs[source.relative_to(core).as_posix()] = source
    for name in LEARNING_PREVIEW_CORE:
        inputs[name] = core / name
    for name in LEARNING_PREVIEW_ADAPTER:
        inputs[f'metalio_claw4/{name}'] = ROOT / 'integration/metalio_claw4' / name
    for name, source in inputs.items():
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    cmake = destination / 'main/CMakeLists.txt'
    sources = '\n'.join(f'    "claw4_learning_core/{name}"' for name in inputs if name.endswith('.cpp'))
    replace_once(cmake, 'list(APPEND SOURCES ${BOARD_SOURCES})',
                 'list(APPEND SOURCES ${BOARD_SOURCES})\n'
                 f'list(APPEND SOURCES\n{sources})\n'
                 'list(APPEND INCLUDE_DIRS "claw4_learning_core")')
    replace_once(cmake, '                    PRIV_REQUIRES\n',
                 '                    PRIV_REQUIRES\n                        esp_http_client\n')
    with cmake.open('a', encoding='utf-8') as stream:
        stream.write('\nif(NOT CMAKE_BUILD_EARLY_EXPANSION)\n'
                     '    target_compile_definitions(${COMPONENT_LIB} PRIVATE CLAW4_LEARNING_PREVIEW=1)\n'
                     'endif()\n')
    replace_once(destination / 'main/application.h', '    void SendMcpMessage(const std::string& payload);',
                 '    void SendMcpMessage(const std::string& payload);\n'
                 '#ifdef CLAW4_LEARNING_PREVIEW\n'
                 '    std::string LearningConnectionId() const;\n'
                 '#endif')
    replace_once(destination / 'main/application.cc', 'void Application::ResetProtocol() {',
                 '#ifdef CLAW4_LEARNING_PREVIEW\n'
                 'std::string Application::LearningConnectionId() const {\n'
                 '    if (!protocol_ || !protocol_->IsAudioChannelOpened()) return {};\n'
                 '    return protocol_->session_id();\n'
                 '}\n'
                 '#endif\n\n'
                 'void Application::ResetProtocol() {')
    return {name: hashlib.sha256(source.read_bytes()).hexdigest() for name, source in inputs.items()}


def stage_learning_lan_ca(destination, ca, origin):
    if not re.fullmatch(r'https://192\.168\.3\.100:[1-9][0-9]{0,4}', origin or '') or int(origin.rsplit(':', 1)[1]) > 65535:
        raise ValueError('Learning LAN origin must be the NAS IPv4 HTTPS origin with an explicit port')
    pem = ca.read_bytes().replace(b'\r\n', b'\n')
    if len(pem) > 4096 or not re.fullmatch(
            rb'-----BEGIN CERTIFICATE-----\n(?:[A-Za-z0-9+/=]+\n)+-----END CERTIFICATE-----\n?', pem):
        raise ValueError('Expected one public CA certificate in PEM format')
    pem = pem.rstrip(b'\n') + b'\n'
    include = destination / 'main/claw4_learning_core/learning_lan_ca.inc'
    include.write_bytes(b'constexpr char kLearningLanCa[] = R"PEM(' + pem + b')PEM";\n'
                        + f'constexpr char kLearningLanOrigin[] = "{origin}";\n'.encode('ascii'))
    cmake = destination / 'main/CMakeLists.txt'
    replace_once(cmake, 'PRIVATE CLAW4_LEARNING_PREVIEW=1)',
                 'PRIVATE CLAW4_LEARNING_PREVIEW=1 CLAW4_LEARNING_LAN_CA=1)')
    return {'origin': origin, 'certificate_sha256': hashlib.sha256(pem).hexdigest(),
            'include_sha256': hashlib.sha256(include.read_bytes()).hexdigest()}


def stage_existing_pairing(destination, digest):
    """Validate previously provisioned records without compiling USB receive/save."""
    if not re.fullmatch(r'[a-f0-9]{64}', digest):
        raise ValueError("Invalid existing pairing digest")
    include = destination / 'main/claw4_learning_core/learning_existing_pairing.inc'
    include.write_bytes(f'constexpr char kLearningPairingSha256[] = "{digest}";\n'.encode('ascii'))
    return {'include_sha256': hashlib.sha256(include.read_bytes()).hexdigest()}


def stage_family_pairing(destination, digest):
    if not re.fullmatch(r'[a-f0-9]{64}', digest):
        raise ValueError("Invalid family pairing digest")
    include = destination / 'main/claw4_learning_core/learning_family.inc'
    include.write_bytes(f'constexpr char kLearningPairingSha256[] = "{digest}";\n'.encode('ascii'))
    return {'include_sha256': hashlib.sha256(include.read_bytes()).hexdigest()}


def stage_learning_usb_pairing(destination, digest):
    include = destination / 'main/claw4_learning_core/learning_usb_pairing.inc'
    include.write_bytes(f'constexpr char kLearningPairingSha256[] = "{digest}";\n'.encode('ascii'))
    cmake = destination / 'main/CMakeLists.txt'
    replace_once(cmake, 'CLAW4_LEARNING_LAN_CA=1)',
                 'CLAW4_LEARNING_LAN_CA=1 CLAW4_LEARNING_USB_PAIRING=1)')
    return {'frame_sha256': digest, 'include_sha256': hashlib.sha256(include.read_bytes()).hexdigest()}


def stage(upstream, destination, variant='m0', m1_input_diagnostics=False, timer_preview=False,
          learning_preview=False, learning_lan_ca=None, learning_lan_origin=None,
          learning_usb_pairing_sha256=None, existing_pairing_sha256=None,
          family_pairing_sha256=None):
    if family_pairing_sha256 is not None and (
            not learning_lan_ca or learning_usb_pairing_sha256 is not None or
            existing_pairing_sha256 is not None or not re.fullmatch(r'[a-f0-9]{64}', family_pairing_sha256)):
        raise ValueError("Family pairing requires dedicated TLS and exclusive pairing")
    if existing_pairing_sha256 is not None and (
            not learning_lan_ca or learning_usb_pairing_sha256 is not None or
            not re.fullmatch(r'[a-f0-9]{64}', existing_pairing_sha256)):
        raise ValueError("Existing pairing requires LAN TLS, a digest and no USB provisioning")
    if variant not in ('m0', 'm1'):
        raise ValueError(f'Unknown build variant: {variant}')
    if m1_input_diagnostics and variant != 'm1':
        raise ValueError('M1 input diagnostics require the M1 variant')
    if timer_preview and variant != 'm1':
        raise ValueError('Timer preview requires the M1 variant')
    if learning_preview and not timer_preview:
        raise ValueError('Learning preview requires the timer preview')
    if bool(learning_lan_ca) != bool(learning_lan_origin) or (learning_lan_ca and not learning_preview):
        raise ValueError('Learning LAN TLS requires the preview, a public CA and an HTTPS origin')
    if learning_usb_pairing_sha256 is not None and (
            not learning_lan_ca or not re.fullmatch(r'[a-f0-9]{64}', learning_usb_pairing_sha256)):
        raise ValueError('Learning USB pairing requires LAN TLS and a lowercase SHA-256 digest')
    lock = json.loads((ROOT / 'integration/v6/baseline.lock.json').read_text())
    pin = lock['sources']['xiaozhi']['sha']
    verify_checkout(upstream, pin)
    if destination.exists():
        raise ValueError('Destination must be new; existing trees are never overwritten')
    destination.mkdir(parents=True)
    with tempfile.TemporaryDirectory() as temporary:
        archive = Path(temporary) / 'source.zip'
        subprocess.run(['git', '-C', str(upstream), 'archive', '--format=zip',
                        f'--output={archive}', pin], check=True)
        with zipfile.ZipFile(archive) as source:
            source.extractall(destination)
    if variant == 'm1':
        replace_once(destination / 'main/main.cc', NVS_ERASE_ANCHOR, NVS_FAIL_CLOSED)
        patch_m1_endpoints(destination)
        if m1_input_diagnostics:
            patch_m1_afe_runtime_diagnostics(destination)
        # Seed the reviewed component versions before IDF can resolve ranges.
        shutil.copy2(ROOT / lock['device_component_lock'], destination / 'dependencies.lock')
    board = ROOT / 'integration/v6/board/claw4-learning-v6'
    shutil.copytree(board, destination / 'main/boards/metalio/claw4-learning-v6')
    partition_name = 'claw4-live-m1.csv' if variant == 'm1' else 'claw4-v6.csv'
    shutil.copy2(ROOT / 'integration/v6/board' / partition_name,
                 destination / 'partitions' / partition_name)
    replace_once(destination / 'main/Kconfig.projbuild',
                 '    config BOARD_TYPE_ESP32_P4_FUNCTION_EV_BOARD',
                 '    config BOARD_TYPE_CLAW4_LEARNING_V6\n'
                 '        bool "Metalio Claw4 Learning V6"\n'
                 '        depends on IDF_TARGET_ESP32P4\n'
                 '    config BOARD_TYPE_ESP32_P4_FUNCTION_EV_BOARD')
    with (destination / 'main/Kconfig.projbuild').open('a', encoding='utf-8') as output:
        output.write('\nconfig CLAW4_M0_DIAGNOSTICS\n'
                     '    bool "Claw4 local hardware harness (no cloud)"\n'
                     '    depends on BOARD_TYPE_CLAW4_LEARNING_V6\n'
                     '    default y\n')
        if variant == 'm1':
            output.write(m1_input_diagnostics_kconfig(m1_input_diagnostics))
    replace_once(destination / 'main/Kconfig.projbuild',
                 'depends on USE_AUDIO_PROCESSOR && (BOARD_TYPE_ESP32_S3_BOX_3',
                 'depends on USE_AUDIO_PROCESSOR && (BOARD_TYPE_CLAW4_LEARNING_V6 || BOARD_TYPE_ESP32_S3_BOX_3')
    cmake = destination / 'main/CMakeLists.txt'
    replace_once(cmake, 'elseif(CONFIG_BOARD_TYPE_ESP32_P4_FUNCTION_EV_BOARD)',
                 'elseif(CONFIG_BOARD_TYPE_CLAW4_LEARNING_V6)\n'
                 '    set(BOARD_DIR "metalio/claw4-learning-v6")\n'
                 'elseif(CONFIG_BOARD_TYPE_ESP32_P4_FUNCTION_EV_BOARD)')
    replace_once(cmake, 'list(APPEND SOURCES ${BOARD_SOURCES})',
                 'list(APPEND SOURCES ${BOARD_SOURCES})\n'
                 'if(CONFIG_CLAW4_M0_DIAGNOSTICS)\n'
                 '    list(REMOVE_ITEM SOURCES "main.cc")\n'
                 'endif()')
    if timer_preview:
        stage_timer_preview(destination)
    learning_inputs = stage_learning_preview(destination) if learning_preview else None
    # CMake identity is recorded separately; do not masquerade as upstream releases.
    replace_once(destination / 'CMakeLists.txt', 'set(PROJECT_VER "2.5.0")',
                 f'set(PROJECT_VER "6.0.0-{variant}.1")')
    entries = {}
    for path in sorted(board.rglob('*')):
        if path.is_file():
            entries[path.relative_to(ROOT).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    manifest = {'upstream_sha': pin, 'overlay_sha256': entries,
                'partition_csv': f'partitions/{partition_name}',
                'learning_linked': learning_preview, 'diagnostics': variant == 'm0',
                'variant': variant,
                'nvs_init_policy': 'fail_closed_no_erase' if variant == 'm1' else 'upstream',
                'endpoint_policy': 'm1_fixed_nas_ota_ws_no_upgrade' if variant == 'm1' else 'upstream',
                'component_lock_sha256': hashlib.sha256((destination / 'dependencies.lock').read_bytes()).hexdigest()
                    if variant == 'm1' else None}
    if variant == 'm1':
        manifest['m1_input_diagnostics'] = m1_input_diagnostics
        manifest['staged_kconfig_sha256'] = hashlib.sha256(
            (destination / 'main/Kconfig.projbuild').read_bytes()).hexdigest()
    if timer_preview:
        manifest['timer_preview'] = True
        manifest['timer_core_sha256'] = {
            relative: hashlib.sha256((destination / 'main/claw4_timer_core' / relative).read_bytes()).hexdigest()
            for relative in TIMER_PREVIEW_CORE
        }
    if learning_inputs is not None:
        manifest['learning_core_sha256'] = learning_inputs
    if learning_lan_ca:
        manifest['learning_lan_tls'] = stage_learning_lan_ca(destination, learning_lan_ca, learning_lan_origin)
    if family_pairing_sha256:
        manifest['family_pairing'] = stage_family_pairing(destination, family_pairing_sha256)
    if existing_pairing_sha256:
        manifest['existing_pairing'] = stage_existing_pairing(destination, existing_pairing_sha256)
    if learning_usb_pairing_sha256:
        manifest['learning_usb_pairing'] = stage_learning_usb_pairing(destination, learning_usb_pairing_sha256)
    (destination / 'v6-stage-manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream', type=Path, required=True)
    parser.add_argument('--destination', type=Path, required=True)
    parser.add_argument('--variant', choices=('m0', 'm1'), default='m0')
    parser.add_argument('--m1-input-diagnostics', action='store_true',
                        help='Enable M1 mic level/read-failure counters in this staged candidate')
    parser.add_argument('--timer-preview', action='store_true',
                        help='Stage the approved local timer/alarm preview for M1')
    parser.add_argument('--learning-preview', action='store_true',
                        help='Include the local learning firmware preview')
    parser.add_argument('--learning-lan-ca', type=Path)
    parser.add_argument('--learning-lan-origin')
    parser.add_argument('--learning-usb-pairing-sha256', help='Enable validation USB pairing for this frame digest')
    parser.add_argument('--existing-pairing-sha256', help='Read-only validation of an existing paired device')
    parser.add_argument('--family-pairing-sha256', help='Pin a family USB frame with independent NVS storage')
    args = parser.parse_args()
    stage(args.upstream.resolve(), args.destination.resolve(), args.variant,
          args.m1_input_diagnostics, args.timer_preview, args.learning_preview,
          args.learning_lan_ca, args.learning_lan_origin, args.learning_usb_pairing_sha256, args.existing_pairing_sha256,
          args.family_pairing_sha256)
