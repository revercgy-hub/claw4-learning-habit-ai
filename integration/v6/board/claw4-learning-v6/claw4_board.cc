#include "wifi_board.h"
#include <wifi_manager.h>
#include "config.h"
#include "sdkconfig.h"
#ifdef CONFIG_CAMERA_OV2710
#include "photo_capture.h"
#endif
#include "claw4_audio.h"
#include "board_algorithms.h"
#include "learning_preview.h"
#ifdef CONFIG_CLAW4_TIMER_PREVIEW
#include "application.h"
#include "preview_pages.h"
#include "timer_preview.h"
#include "ui_fonts.h"
#include <material_symbols.h>
bool Claw4TimerPreviewIsRinging();
#endif
#include "display/lcd_display.h"
#include "esp_lcd_nv3051f.h"
#include <driver/i2c_master.h>
#include <driver/sdmmc_host.h>
#include <driver/uart.h>
#include <esp_cam_sensor_xclk.h>
#include <esp_lcd_mipi_dsi.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_touch_gt911.h>
#include <esp_idf_version.h>
#include <esp_ldo_regulator.h>
#include <esp_lvgl_port.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_video_device.h>
#include <esp_video_ioctl.h>
#include <esp_video_init.h>
#include <esp_vfs_fat.h>
#include <fcntl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <linux/videodev2.h>
#include <sd_pwr_ctrl_by_on_chip_ldo.h>
#include <sdmmc_cmd.h>
#include <cstring>
#include <mutex>
#include <atomic>

static std::atomic<int> battery_percent{-1};
#include <sys/errno.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <unistd.h>

// Keep the upstream UI, but give this panel its native RGB888 frame buffers.
// The generic MipiLcdDisplay defaults to RGB565 partial transfers.
class Claw4Display final : public LcdDisplay {
#ifdef CONFIG_CLAW4_TIMER_PREVIEW
    lv_obj_t* percent_label_ = nullptr;
    bool preview_setup_ = false;
    lv_obj_t* speaker_label_ = nullptr;
    lv_obj_t* chat_button_ = nullptr;
    lv_obj_t* chat_button_label_ = nullptr;
    lv_obj_t* chat_button_icon_ = nullptr;
    enum class ChatButtonMode { Hidden, Start, Interrupt, Continue };
    ChatButtonMode chat_button_mode_ = ChatButtonMode::Hidden;

    static ChatButtonMode CurrentChatButtonMode() {
        if (Claw4TimerPreviewIsRinging()) return ChatButtonMode::Hidden;
        auto& app = Application::GetInstance();
        const auto state = app.GetDeviceState();
        if (state == kDeviceStateListening || state == kDeviceStateSpeaking)
            return ChatButtonMode::Interrupt;
        if (state == kDeviceStateIdle)
            return app.IsChatInterrupted() ? ChatButtonMode::Continue : ChatButtonMode::Start;
        return ChatButtonMode::Hidden;
    }
    void UpdateChatButton() {
        if (!chat_button_ || !lvgl_port_lock(100)) return;
        const auto mode = CurrentChatButtonMode();
        if (chat_button_mode_ != mode) {
            chat_button_mode_ = mode;
            if (mode == ChatButtonMode::Hidden) {
                lv_obj_add_state(chat_button_, LV_STATE_DISABLED);
            } else {
                const bool interrupt = mode == ChatButtonMode::Interrupt;
                const char* label = mode == ChatButtonMode::Start ? "小智对话" :
                                    interrupt ? "打断对话" : "继续听我说";
                lv_label_set_text(chat_button_label_, label);
                lv_obj_set_state(chat_button_icon_, LV_STATE_CHECKED, interrupt);
                ChatColor(chat_button_, interrupt ? 0x75485E : 0x096D65);
                lv_obj_remove_state(chat_button_, LV_STATE_DISABLED);
            }
        }
        lvgl_port_unlock();
    }

    static void ChatColor(lv_obj_t* obj, uint32_t color) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(color), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    }
    lv_obj_t *controls_ = nullptr, *sliders_[2]{}, *values_[2]{}, *delay_[3]{};
    lv_obj_t *network_ = nullptr, *wifi_info_ = nullptr, *wifi_confirm_ = nullptr;
    int dim_minutes_ = 0, restore_level_ = 65;
    bool dimmed_ = false;

    study_art::IdleClock idle_clock_;
    uint32_t last_busy_ = 0;
    void UpdateIdleClock() {
        const bool visible = !lv_obj_has_flag(idle_clock_.root, LV_OBJ_FLAG_HIDDEN);
        const bool idle = Application::GetInstance().GetDeviceState() == kDeviceStateIdle &&
            lv_obj_has_flag(controls_, LV_OBJ_FLAG_HIDDEN) &&
            lv_obj_has_flag(Claw4PreviewPanelHost(), LV_OBJ_FLAG_HIDDEN);
        int64_t epoch_ms = 0;
        if (!idle || !Claw4IdleClockTime(epoch_ms)) {
            last_busy_ = lv_tick_get();
            if (visible) lv_obj_add_flag(idle_clock_.root, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        if (!visible && (lv_tick_elaps(last_busy_) < 120000 ||
                         lv_display_get_inactive_time(display_) < 120000)) return;
        const time_t china = static_cast<time_t>(epoch_ms / 1000 + 8 * 3600);
        std::tm local{};
        if (!gmtime_r(&china, &local)) return;
        idle_clock_.update(local, battery_percent.load());
        if (!visible) lv_obj_remove_flag(idle_clock_.root, LV_OBJ_FLAG_HIDDEN);
    }

    void UpdateDim() {
        const bool dim = dim_minutes_ && !Claw4TimerPreviewIsRinging() &&
            lv_display_get_inactive_time(display_) >= static_cast<uint32_t>(dim_minutes_ * 60000);
        if (dim == dimmed_) return;
        auto* light = Board::GetInstance().GetBacklight();
        if (!light) return;
        if (dim) restore_level_ = light->brightness();
        light->SetBrightness(dim ? 10 : restore_level_, false);
        dimmed_ = dim;
    }

    void ShowControls() {
        auto* light = Board::GetInstance().GetBacklight();
        auto* audio = static_cast<Claw4Audio*>(Board::GetInstance().GetAudioCodec());
        if (!light || !audio || !controls_) return;
        UpdateDim();
        for (int i : {0, 1}) {
            int value = i ? audio->PreviewVolume() : light->brightness();
            lv_slider_set_value(sliders_[i], value, LV_ANIM_OFF);
            lv_label_set_text_fmt(values_[i], "%d%%", value);
        }
        lv_obj_remove_flag(controls_, LV_OBJ_FLAG_HIDDEN);
    }

    void BuildControls() {
        controls_ = lv_obj_create(lv_display_get_layer_top(display_));
        lv_obj_set_size(controls_, 684, 664);
        lv_obj_center(controls_);
        lv_obj_set_style_pad_all(controls_, 30, 0);
        lv_obj_set_style_radius(controls_, 32, 0);
        lv_obj_remove_flag(controls_, LV_OBJ_FLAG_SCROLLABLE);
        ChatColor(controls_, 0xF8FAFF);
        auto text = [&](const char* str, int x, int y) {
            auto* obj = lv_label_create(controls_);
            Claw4UiSetTextSize(obj, 384);
            lv_obj_set_style_text_color(obj, lv_color_hex(0x183D4C), 0);
            lv_label_set_text(obj, str);
            lv_obj_set_pos(obj, x, y);
            return obj;
        };
        auto button = [&](const char* str, int x, int y) {
            auto* obj = lv_button_create(controls_);
            lv_obj_set_size(obj, 180, 70);
            lv_obj_set_pos(obj, x, y);
            ChatColor(obj, 0x365979);
            auto* label = lv_label_create(obj);
            Claw4UiSetTextSize(label, 384);
            lv_label_set_text(label, str);
            lv_obj_center(label);
            return obj;
        };
        text("设备设置", 4, 10);
        lv_obj_add_event_cb(button("返回首页", 434, 0), [](lv_event_t* e) {
            lv_obj_add_flag(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), LV_OBJ_FLAG_HIDDEN);
        }, LV_EVENT_CLICKED, controls_);
        for (int i : {0, 1}) {
            const int y = 95 + 136 * i;
            text(i ? "扬声器音量" : "屏幕亮度", 6, y);
            values_[i] = text("", 510, y);
            auto* slider = sliders_[i] = lv_slider_create(controls_);
            lv_obj_set_size(slider, 550, 30);
            lv_obj_set_pos(slider, 30, y + 66);
            lv_obj_set_ext_click_area(slider, 16);
            lv_slider_set_range(slider, i ? 0 : 10, 100);
            lv_obj_add_event_cb(slider, [](lv_event_t* e) {
                auto* self = static_cast<Claw4Display*>(lv_event_get_user_data(e));
                auto* target = lv_event_get_target_obj(e);
                const int value = lv_slider_get_value(target);
                const bool sound = target == self->sliders_[1];
                lv_label_set_text_fmt(self->values_[sound], "%d%%", value);
                auto& board = Board::GetInstance();
                if (sound) static_cast<Claw4Audio*>(board.GetAudioCodec())->PreviewVolume(value);
                else board.GetBacklight()->SetBrightness(value, false);
            }, LV_EVENT_VALUE_CHANGED, this);
        }
        text("无操作后调暗", 6, 372);
        for (int i : {0, 1, 2}) {
            delay_[i] = button(i == 0 ? "关闭" : i == 1 ? "1 分钟" : "5 分钟", 6 + 210 * i, 440);
            if (!i) ChatColor(delay_[i], 0x157460);
            lv_obj_add_event_cb(delay_[i], [](lv_event_t* e) {
                auto* self = static_cast<Claw4Display*>(lv_event_get_user_data(e));
                for (int j : {0, 1, 2}) {
                    bool hit = lv_event_get_target_obj(e) == self->delay_[j];
                    ChatColor(self->delay_[j], hit ? 0x157460 : 0x365979);
                    if (hit) self->dim_minutes_ = j == 2 ? 5 : j;
                }
            }, LV_EVENT_CLICKED, this);
        }
        text("本次开机有效", 6, 544);
        auto* network_button = button("网络设置", 434, 530);
        network_ = lv_obj_create(controls_);
        lv_obj_set_size(network_, 618, 596);
        lv_obj_set_pos(network_, 0, 0);
        lv_obj_set_style_pad_all(network_, 0, 0);
        lv_obj_remove_flag(network_, LV_OBJ_FLAG_SCROLLABLE);
        ChatColor(network_, 0xF8FAFF);
        auto inside = [&](lv_obj_t* child) { lv_obj_set_parent(child, network_); };
        inside(text("网络设置", 20, 28));
        auto* back = button("返回设置", 410, 14);
        inside(back);
        lv_obj_add_event_cb(back, [](lv_event_t* e) {
            lv_obj_add_flag(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), LV_OBJ_FLAG_HIDDEN);
        }, LV_EVENT_CLICKED, network_);
        wifi_info_ = text("", 20, 108);
        inside(wifi_info_);
        auto* configure = button("重新配网", 20, 174);
        inside(configure);
        wifi_confirm_ = button("确认断开", 230, 174);
        inside(wifi_confirm_);
        inside(text("配网会断开当前连接和对话", 20, 265));
        inside(text("4G  ·  当前固件未接入", 20, 360));
        inside(text("学习和对话需要家庭局域网", 20, 422));
        lv_obj_add_event_cb(network_button, [](lv_event_t* e) {
            auto* self = static_cast<Claw4Display*>(lv_event_get_user_data(e));
            auto& wifi = WifiManager::GetInstance();
            if (wifi.IsConnected())
                lv_label_set_text_fmt(self->wifi_info_, "Wi-Fi  已连接    %d dBm", wifi.GetRssi());
            else lv_label_set_text(self->wifi_info_, "Wi-Fi  未连接");
            lv_obj_add_flag(self->wifi_confirm_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(self->network_, LV_OBJ_FLAG_HIDDEN);
        }, LV_EVENT_CLICKED, this);
        lv_obj_add_event_cb(configure, [](lv_event_t* e) {
            lv_obj_remove_flag(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), LV_OBJ_FLAG_HIDDEN);
        }, LV_EVENT_CLICKED, wifi_confirm_);
        lv_obj_add_event_cb(wifi_confirm_, [](lv_event_t* e) {
            auto* self = static_cast<Claw4Display*>(lv_event_get_user_data(e));
            if (Claw4TimerPreviewIsRinging()) return;
            lv_obj_add_flag(self->network_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(self->controls_, LV_OBJ_FLAG_HIDDEN);
            Application::GetInstance().Schedule([] {
                if (!Claw4TimerPreviewIsRinging())
                    static_cast<WifiBoard&>(Board::GetInstance()).EnterWifiConfigMode();
            });
        }, LV_EVENT_CLICKED, this);
        lv_obj_add_flag(network_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(controls_, LV_OBJ_FLAG_HIDDEN);
        idle_clock_.build(lv_display_get_layer_top(display_), Claw4UiSetTextSize);
        last_busy_ = lv_tick_get();
        // Keep alarm and learning overlays above the clock at all times.
        lv_obj_move_foreground(Claw4PreviewPanelHost());
        lv_timer_create([](lv_timer_t* timer) {
            auto* self = static_cast<Claw4Display*>(lv_timer_get_user_data(timer));
            self->UpdateIdleClock();
            self->UpdateDim();
        }, 500, this);
    }

    void StyleChat() {
        if (!bottom_bar_ || !chat_message_label_ || !emoji_box_ || !lvgl_port_lock(1000)) return;
        ChatColor(container_, 0xF6FAF9);
        lv_obj_set_style_bg_grad_color(container_, lv_color_hex(0xEAF5F2), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(container_, LV_GRAD_DIR_VER, LV_PART_MAIN);
        lv_obj_set_style_bg_image_src(container_, nullptr, LV_PART_MAIN);

        ChatColor(top_bar_, 0xE2F3EE);
        lv_obj_set_height(top_bar_, 78);
        lv_obj_set_style_pad_hor(top_bar_, 24, LV_PART_MAIN);
        for (auto* icon : {network_label_, battery_label_, mute_label_}) {
            lv_obj_set_style_text_color(icon, lv_color_hex(0x234355), LV_PART_MAIN);
            lv_obj_set_style_text_font(icon, Claw4UiIconFont(), LV_PART_MAIN);
        }
        if (!percent_label_) {
            percent_label_ = lv_label_create(lv_obj_get_parent(battery_label_));
            lv_label_set_text(percent_label_, "--%");
        }
        Claw4UiSetTextSize(percent_label_, 256);
        lv_obj_set_style_text_color(percent_label_, lv_color_hex(0x075F57), 0);
        ChatColor(status_bar_, 0xFFFDF8);
        lv_obj_set_size(status_bar_, 380, 54);
        lv_obj_set_style_radius(status_bar_, 30, LV_PART_MAIN);
        lv_obj_align(status_bar_, LV_ALIGN_TOP_MID, 0, 12);
        for (auto* label : {status_label_, notification_label_}) {
            lv_obj_set_width(label, 320);
            lv_obj_set_style_text_color(label, lv_color_hex(0x203D4D), LV_PART_MAIN);
            Claw4UiSetTextSize(label, 314);
        }

        // Keep the upstream animation owner alive, without a floating home overlay.
        lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(emoji_box_, LV_OBJ_FLAG_CLICKABLE);

        ChatColor(bottom_bar_, 0xFFFFFF);
        lv_obj_set_size(bottom_bar_, 668, 140);
        lv_obj_set_style_pad_all(bottom_bar_, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(bottom_bar_, 32, LV_PART_MAIN);
        lv_obj_align(bottom_bar_, LV_ALIGN_BOTTOM_MID, 0, -22);
        lv_obj_set_width(chat_message_label_, 550);
        lv_obj_align(chat_message_label_, LV_ALIGN_CENTER, 0, 22);
        lv_obj_set_style_text_color(chat_message_label_, lv_color_hex(0x203831), LV_PART_MAIN);
        Claw4UiSetTextSize(chat_message_label_, 284);
        if (!speaker_label_) {
            speaker_label_ = lv_label_create(bottom_bar_);
            lv_label_set_text(speaker_label_, "小智");
            Claw4UiSetTextSize(speaker_label_);
            lv_obj_set_style_radius(speaker_label_, 14, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(speaker_label_, 12, LV_PART_MAIN);
            ChatColor(speaker_label_, 0xF9FEF9);
            lv_obj_align(speaker_label_, LV_ALIGN_TOP_LEFT, 24, 13);
            lv_obj_set_style_text_color(speaker_label_, lv_color_hex(0x32544B), LV_PART_MAIN);
        }
        if (!chat_button_) {
            auto* home = lv_display_get_layer_top(display_);
            auto* settings = Claw4UiShortcut(home, 370, "设置", study_art::Icon::Settings);
            lv_obj_set_y(settings, 324);
            lv_obj_add_event_cb(settings, [](lv_event_t* e) {
                static_cast<Claw4Display*>(lv_event_get_user_data(e))->ShowControls();
            }, LV_EVENT_CLICKED, this);
            chat_button_ = Claw4UiShortcut(home, 26, "小智对话", study_art::Icon::Voice, &chat_button_label_);
            lv_obj_set_y(chat_button_, 324);
            chat_button_icon_ = lv_obj_get_child(chat_button_, 0);
            lv_obj_set_style_text_color(chat_button_label_, lv_color_white(), LV_PART_MAIN);
            lv_obj_add_event_cb(chat_button_, [](lv_event_t* event) {
                const auto* display = static_cast<Claw4Display*>(lv_event_get_user_data(event));
                if (display->chat_button_mode_ != ChatButtonMode::Hidden)
                    Application::GetInstance().RequestChatButton(
                        display->chat_button_mode_ != ChatButtonMode::Interrupt);
            }, LV_EVENT_CLICKED, this);
            lv_obj_add_state(chat_button_, LV_STATE_DISABLED);
        }
        lvgl_port_unlock();
    }
#endif
public:
    void SetupUI() override {
        LcdDisplay::SetupUI();
#ifdef CONFIG_CLAW4_TIMER_PREVIEW
        if (!preview_setup_) {
            StyleChat();
            if (!lvgl_port_lock(1000)) return;
            Claw4PreviewPagesSetup(lv_display_get_layer_top(display_));
            lvgl_port_unlock();
            Claw4TimerPreviewSetupUI(lv_display_get_layer_top(display_));
            Claw4TimerPreviewStart();
#ifdef CLAW4_LEARNING_PREVIEW
            Claw4LearningPreviewSetup(lv_display_get_layer_top(display_));
#endif
            if (lvgl_port_lock(1000)) {
                BuildControls();
                lvgl_port_unlock();
            }
            preview_setup_ = true;
        }
#endif
    }
#ifdef CONFIG_CLAW4_TIMER_PREVIEW
    void SetStatus(const char* status) override {
        LcdDisplay::SetStatus(status);
        UpdateChatButton();
    }
    void UpdateStatusBar(bool update_all = false) override {
        LcdDisplay::UpdateStatusBar(update_all);
        if (percent_label_ && lvgl_port_lock(50)) {
            const int pct = battery_percent.load();
            char text[12] = "--%";
            if (pct >= 0) snprintf(text, sizeof(text), "%d%%", pct);
            if (strcmp(text, lv_label_get_text(percent_label_))) lv_label_set_text(percent_label_, text);
            if (pct < 0) lv_obj_add_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_remove_flag(battery_label_, LV_OBJ_FLAG_HIDDEN);
            lvgl_port_unlock();
        }
        UpdateChatButton();
    }
    void SetTheme(Theme* theme) override {
        LcdDisplay::SetTheme(theme);
        if (preview_setup_) StyleChat();
    }
    void SetChatMessage(const char* role, const char* content) override {
        LcdDisplay::SetChatMessage(role, content);
        if (!speaker_label_ || !content || !*content || !lvgl_port_lock(100)) return;
        const bool user = std::strcmp(role, "user") == 0;
        const bool assistant = std::strcmp(role, "assistant") == 0;
        ChatColor(bottom_bar_, user ? 0xF0E6F9 : assistant ? 0xFFFFFF : 0xEDF6FC);
        lv_label_set_text(speaker_label_, user ? "你" : assistant ? "小智" : "设备提示");
        lvgl_port_unlock();
    }
#endif
    Claw4Display(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel)
        : LcdDisplay(io, panel, 720, 720) {
        lv_init();
        lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
#ifdef CLAW4_LEARNING_PREVIEW
        // The default 7168 B overflowed inside lv_draw_sw_transform on P4.
        port.task_stack = 16 * 1024;
#endif
        ESP_ERROR_CHECK(lvgl_port_init(&port));
        lvgl_port_display_cfg_t config{};
        config.io_handle = io;
        config.panel_handle = panel;
        config.buffer_size = 720 * 720;
        config.double_buffer = true;
        config.hres = 720;
        config.vres = 720;
        config.color_format = LV_COLOR_FORMAT_RGB888;
        config.flags.buff_spiram = true;
        config.flags.full_refresh = true;
        lvgl_port_display_dsi_cfg_t dsi{};
        dsi.flags.avoid_tearing = true;
        display_ = lvgl_port_add_disp_dsi(&config, &dsi);
        ESP_ERROR_CHECK(display_ ? ESP_OK : ESP_FAIL);
        ESP_ERROR_CHECK(lvgl_port_lock(1000) ? ESP_OK : ESP_ERR_TIMEOUT);
        lv_display_add_event_cb(display_, [](lv_event_t*) {
            static bool reported = false;
            if (!reported) {
                reported = true;
                ESP_LOGI("Claw4V6", "LVGL first refresh completed (physical image still requires confirmation)");
            }
        }, LV_EVENT_REFR_READY, nullptr);
        lvgl_port_unlock();
        ESP_LOGI("Claw4V6", "Native RGB888 display, panel double buffers, full refresh");
    }
};

// M0 scope: boot, display, touch, Wi-Fi, electrical audio, SD mount and one-frame camera diagnostics.
// OV2710 builds start only from the photo page and power down after capture.
// The original expansion latch is read before writing; unrelated rails are preserved.
class Claw4Board final : public WifiBoard {
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t expander_ = nullptr;
    std::mutex expander_mutex_;
    std::mutex gauge_mutex_;
    i2c_master_dev_handle_t gauge_ = nullptr;
    int64_t next_sample_ = 0;
    int current_ma_ = 0;
    Display* display_ = nullptr;
    Claw4Audio* audio_ = nullptr;
    esp_ldo_channel_handle_t dsi_power_ = nullptr;
    sd_pwr_ctrl_handle_t sd_power_control_ = nullptr;
    sdmmc_card_t* sd_card_ = nullptr;

    [[noreturn]] void HaltHardware(const char* operation, esp_err_t error) {
        // Do not proceed with unknown rail state or turn a missing device into
        // an endless reboot loop. Sleep keeps the console and idle task alive.
        for (;;) {
            ESP_LOGE("Claw4V6", "BOOT_BLOCKED component=TCA9555 operation=%s error=%s", operation, esp_err_to_name(error));
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
    template<typename Operation>
    void ExpanderTransaction(const char* name, Operation operation) {
        const auto error = claw4::RetryThree([&](unsigned attempt) {
            const auto error = operation();
            if (error == ESP_OK) {
                if (attempt > 1) ESP_LOGI("Claw4V6", "I2C_RECOVERED operation=%s attempt=%u", name, attempt);
            } else {
                ESP_LOGW("Claw4V6", "I2C_RETRY operation=%s attempt=%u error=%s", name, attempt, esp_err_to_name(error));
            }
            return error;
        }, [&] {
            const auto reset = i2c_master_bus_reset(bus_);
            ESP_LOGI("Claw4V6", "I2C_BUS_RESET result=%s", esp_err_to_name(reset));
        }, [](unsigned delay_ms) { vTaskDelay(pdMS_TO_TICKS(delay_ms)); });
        if (error != ESP_OK) HaltHardware(name, error);
    }

    uint16_t ReadExpander(uint8_t reg) {
        uint8_t data[2]{};
        ExpanderTransaction("read", [&] { return i2c_master_transmit_receive(expander_, &reg, 1, data, 2, 100); });
        return uint16_t(data[0]) | (uint16_t(data[1]) << 8);
    }
    void WriteExpander(uint8_t reg, uint16_t value) {
        uint8_t data[] = {reg, uint8_t(value), uint8_t(value >> 8)};
        ExpanderTransaction("write", [&] { return i2c_master_transmit(expander_, data, sizeof(data), 100); });
    }
    void SetOutput(uint8_t pin, bool high) {
        std::lock_guard<std::mutex> lock(expander_mutex_);
        uint16_t output = ReadExpander(2);
        output = high ? output | (1U << pin) : output & ~(1U << pin);
        WriteExpander(2, output); // Configure latch before changing direction.
        WriteExpander(6, ReadExpander(6) & ~(1U << pin));
    }
    void SetInput(uint8_t pin) {
        std::lock_guard<std::mutex> lock(expander_mutex_);
        WriteExpander(6, ReadExpander(6) | (1U << pin));
    }
    esp_err_t ReadInputLevels(uint16_t* levels) {
        std::lock_guard<std::mutex> lock(expander_mutex_);
        uint8_t reg = 0; // TCA9555 input port 0/1 registers.
        uint8_t data[2]{};
        const esp_err_t error = i2c_master_transmit_receive(
            expander_, &reg, 1, data, sizeof(data), 100);
        if (error == ESP_OK) {
            *levels = uint16_t(data[0]) | (uint16_t(data[1]) << 8);
        }
        return error;
    }
    void MonitorPowerKey() {
        constexpr uint16_t kPowerKeyInput = 1U << 5; // TCA9555 P0_5, active low.
        constexpr uint32_t kPollMs = 20;
        uint16_t input_levels = 0;
        esp_err_t read_error = ReadInputLevels(&input_levels);
        if (read_error != ESP_OK) {
            ESP_LOGW("Claw4V6", "POWER_KEY_DIAGNOSTIC unavailable at start error=%s",
                     esp_err_to_name(read_error));
            return;
        }
        const bool pressed = (input_levels & kPowerKeyInput) == 0;
        claw4::ActiveLowButtonDebouncer debounce(50, 1500);
        debounce.Begin(pressed, uint64_t(esp_timer_get_time() / 1000));
        ESP_LOGI("Claw4V6", "POWER_KEY_DIAGNOSTIC armed_after_boot_release=%d",
                 pressed ? 0 : 1);
        unsigned consecutive_read_errors = 0;
        for (;;) {
            read_error = ReadInputLevels(&input_levels);
            if (read_error != ESP_OK) {
                if (consecutive_read_errors++ % 50 == 0) {
                    ESP_LOGW("Claw4V6", "POWER_KEY_DIAGNOSTIC read error=%s",
                             esp_err_to_name(read_error));
                }
                vTaskDelay(pdMS_TO_TICKS(kPollMs));
                continue;
            }
            consecutive_read_errors = 0;
            const bool current_pressed = (input_levels & kPowerKeyInput) == 0;
            const auto event = debounce.Sample(
                current_pressed, uint64_t(esp_timer_get_time() / 1000));
            if (event == claw4::ButtonEvent::ShortPress) {
#if defined(CONFIG_CLAW4_TIMER_PREVIEW) && !CONFIG_CLAW4_M0_DIAGNOSTICS
                auto& app = Application::GetInstance();
                const auto state = app.GetDeviceState();
                if (!Claw4TimerPreviewIsRinging() &&
                    (state == kDeviceStateIdle || state == kDeviceStateListening || state == kDeviceStateSpeaking)) {
                    ESP_LOGI("Claw4V6", "POWER_KEY_CHAT listen=%d", state == kDeviceStateIdle);
                    app.RequestChatButton(state == kDeviceStateIdle);
                }
#else
                ESP_LOGI("Claw4V6", "POWER_KEY_SHORT detected; diagnostic has no power side effects");
#endif
            } else if (event == claw4::ButtonEvent::LongPress) {
                ESP_LOGI("Claw4V6", "POWER_KEY_LONG detected; diagnostic has no power side effects");
            }
            vTaskDelay(pdMS_TO_TICKS(kPollMs));
        }
    }
    static void PowerKeyTask(void* context) {
        static_cast<Claw4Board*>(context)->MonitorPowerKey();
        vTaskDelete(nullptr);
    }
    void StartPowerKeyDiagnostic() {
        constexpr uint32_t kStackSize = 5120;
        constexpr UBaseType_t kPriority = 2;
        const BaseType_t result = xTaskCreate(PowerKeyTask, "v6_power_key",
                                              kStackSize, this, kPriority, nullptr);
        if (result != pdPASS) {
            ESP_LOGE("Claw4V6", "POWER_KEY_DIAGNOSTIC task creation failed");
        }
    }
    void InitializeBus() {
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_1;
        config.sda_io_num = I2C_SDA_PIN;
        config.scl_io_num = I2C_SCL_PIN;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus_));
        i2c_device_config_t device{};
        device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        device.device_address = 0x20;
        device.scl_speed_hz = 100000;
        ExpanderTransaction("probe", [&] { return i2c_master_probe(bus_, 0x20, 100); });
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_, &device, &expander_));
        SetOutput(8, false); // PA muted until official AudioService enables output.
        SetOutput(1, true);  // Local Wi-Fi audio route.
        SetOutput(6, true);  // Board audio module supplies I2S clocks.
        SetOutput(2, true);  // Camera remains powered down until explicit capture.
        SetOutput(3, true);  // SD card power is active-low; leave it off until probe.
        SetInput(5);         // User power-key input, active low.
        ESP_LOGI("Claw4V6", "I2C/TCA9555 initialized");
    }
    static esp_err_t SharedHostedSdmmcInit() { return ESP_OK; }
    static esp_err_t SharedHostedSdmmcDeinit() { return ESP_OK; }
    void MountSdCardDiagnostic() {
        // The board reference places the SD card on Slot 0 and ESP-Hosted C5
        // on Slot 1. Start only after NetworkEvent::Scanning proves Hosted
        // initialization has reached the Wi-Fi path.
        SetOutput(3, false); // TCA9555 SD rail is active-low.
        sd_pwr_ctrl_ldo_config_t ldo_config{};
        ldo_config.ldo_chan_id = SDMMC_LDO_CHAN_ID;
        esp_err_t error = sd_pwr_ctrl_new_on_chip_ldo(&ldo_config,
                                                      &sd_power_control_);
        if (error != ESP_OK) {
            ESP_LOGW("Claw4V6", "SD_DIAGNOSTIC unavailable power_control=%s",
                     esp_err_to_name(error));
            return;
        }

        sdmmc_host_t host = SDMMC_HOST_DEFAULT();
        host.slot = SDMMC_HOST_SLOT_0;
        host.max_freq_khz = 20000; // Conservative 20 MHz M0 probe.
        host.flags &= ~SDMMC_HOST_FLAG_DDR;
#if CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE && \
    (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0))
        host.init = SharedHostedSdmmcInit;
        host.deinit = SharedHostedSdmmcDeinit;
#endif
        host.pwr_ctrl_handle = sd_power_control_;

        sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
#ifdef SOC_SDMMC_USE_GPIO_MATRIX
        slot.clk = SDMMC_CLK_PIN;
        slot.cmd = SDMMC_CMD_PIN;
        slot.d0 = SDMMC_D0_PIN;
        slot.d1 = SDMMC_D1_PIN;
        slot.d2 = SDMMC_D2_PIN;
        slot.d3 = SDMMC_D3_PIN;
#endif
        slot.width = 4;
        slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
        const esp_vfs_fat_sdmmc_mount_config_t mount_config = {
            .format_if_mount_failed = false,
            .max_files = 1,
            .allocation_unit_size = 16 * 1024,
        };
        error = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot,
                                        &mount_config, &sd_card_);
        if (error != ESP_OK) {
            sd_card_ = nullptr;
            ESP_LOGW("Claw4V6", "SD_DIAGNOSTIC not_mounted error=%s; no format or file access",
                     esp_err_to_name(error));
            return;
        }

        const uint64_t capacity_bytes =
            uint64_t(sd_card_->csd.capacity) * sd_card_->csd.sector_size;
        ESP_LOGI("Claw4V6", "SD_DIAGNOSTIC mounted blocks=%lu sector_bytes=%u capacity_bytes=%llu",
                 static_cast<unsigned long>(sd_card_->csd.capacity),
                 unsigned(sd_card_->csd.sector_size),
                 static_cast<unsigned long long>(capacity_bytes));
    }
    static void SdCardTask(void* context) {
        auto* board = static_cast<Claw4Board*>(context);
        board->MountSdCardDiagnostic();
#ifndef CONFIG_CAMERA_OV2710
        board->LaunchCameraDiagnostic();
#endif
        vTaskDelete(nullptr);
    }
    void LaunchSdCardDiagnostic() {
        constexpr uint32_t kStackSize = 6144;
        constexpr UBaseType_t kPriority = 1;
        const BaseType_t result = xTaskCreate(SdCardTask, "v6_sd_probe",
                                              kStackSize, this, kPriority, nullptr);
        if (result != pdPASS) {
            ESP_LOGW("Claw4V6", "SD_DIAGNOSTIC task creation failed");
        }
    }

    bool CaptureSingleCameraFrame() {
        constexpr uint32_t kBufferCount = 2;
#ifdef CONFIG_CAMERA_OV2710
        constexpr uint32_t kMaxFrameBytes = 1920 * 1080 * 2;
#else
        constexpr uint32_t kMaxFrameBytes = 2 * 1024 * 1024;
#endif
        constexpr v4l2_buf_type kType = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        struct MappedBuffer {
            void* address = nullptr;
            size_t length = 0;
        } buffers[kBufferCount];

        bool captured = false;
        bool buffers_requested = false;
        bool streaming = false;
        uint32_t mapped_count = 0;
        uint32_t frame_width = 0;
        uint32_t frame_height = 0;
        uint32_t frame_format = 0;
        uint32_t frame_bytes = 0;
        int cleanup_error = 0;
        const char* failed_stage = "open";
        int capture_error = 0;
#ifdef CONFIG_CAMERA_OV2710
        photo::failure="相机打开失败，请重试";
#endif
        int fd = open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME, O_RDONLY);
        if (fd >= 0) {
            do {
                v4l2_capability capability{};
                failed_stage = "query_capability";
                if (ioctl(fd, VIDIOC_QUERYCAP, &capability) != 0) {
                    capture_error = errno;
                    break;
                }
                const uint32_t capabilities =
                    (capability.capabilities & V4L2_CAP_DEVICE_CAPS)
                        ? capability.device_caps : capability.capabilities;
                if ((capabilities & V4L2_CAP_VIDEO_CAPTURE) == 0 ||
                    (capabilities & V4L2_CAP_STREAMING) == 0) {
                    capture_error = ENOTSUP;
                    break;
                }

#ifdef CONFIG_CAMERA_OV2710
                v4l2_format format{};
                format.type=kType;
                photo::failure="相机画面格式不支持";
                failed_stage="preview_format";
                if(ioctl(fd,VIDIOC_G_FMT,&format)!=0){capture_error=errno;break;}
                auto& pix=format.fmt.pix;
                pix.pixelformat=V4L2_PIX_FMT_RGB565;
                if(ioctl(fd,VIDIOC_S_FMT,&format)!=0 || pix.pixelformat!=V4L2_PIX_FMT_RGB565 ||
                   pix.width!=1920 || pix.height!=1080 || (pix.bytesperline && pix.bytesperline!=pix.width*2)){
                    capture_error=ENOTSUP; break;
                }
#else
                bool raw8_supported = false;
                for (uint32_t index = 0; index < 32; ++index) {
                    v4l2_fmtdesc description{};
                    description.index = index;
                    description.type = kType;
                    if (ioctl(fd, VIDIOC_ENUM_FMT, &description) != 0) break;
                    if (description.pixelformat == V4L2_PIX_FMT_SBGGR8) {
                        raw8_supported = true;
                        break;
                    }
                }
                failed_stage = "enumerate_raw8";
                if (!raw8_supported) {
                    capture_error = ENOTSUP;
                    break;
                }

                uint32_t selected_width = 0;
                uint32_t selected_height = 0;
                uint64_t selected_area = UINT64_MAX;
                for (uint32_t index = 0; index < 32; ++index) {
                    v4l2_frmsizeenum size{};
                    size.index = index;
                    size.pixel_format = V4L2_PIX_FMT_SBGGR8;
                    if (ioctl(fd, VIDIOC_ENUM_FRAMESIZES, &size) != 0) break;
                    uint32_t width = 0;
                    uint32_t height = 0;
                    if (size.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                        width = size.discrete.width;
                        height = size.discrete.height;
                    } else if (size.type == V4L2_FRMSIZE_TYPE_STEPWISE ||
                               size.type == V4L2_FRMSIZE_TYPE_CONTINUOUS) {
                        width = size.stepwise.min_width;
                        height = size.stepwise.min_height;
                    }
                    if (width == 0 || height == 0) continue;
                    const uint64_t area = uint64_t(width) * height;
                    if (area < selected_area) {
                        selected_area = area;
                        selected_width = width;
                        selected_height = height;
                    }
                }
                failed_stage = "enumerate_frame_size";
                if (selected_width == 0 || selected_height == 0) {
                    capture_error = ENOTSUP;
                    break;
                }

                v4l2_format format{};
                format.type = kType;
                format.fmt.pix.width = selected_width;
                format.fmt.pix.height = selected_height;
                format.fmt.pix.pixelformat = V4L2_PIX_FMT_SBGGR8;
                failed_stage = "set_frame_format";
                if (ioctl(fd, VIDIOC_S_FMT, &format) != 0) {
                    capture_error = errno;
                    break;
                }
                if (format.fmt.pix.pixelformat != V4L2_PIX_FMT_SBGGR8 ||
                    format.fmt.pix.width == 0 || format.fmt.pix.height == 0 ||
                    format.fmt.pix.sizeimage == 0 ||
                    format.fmt.pix.sizeimage > kMaxFrameBytes) {
                    capture_error = EOVERFLOW;
                    break;
                }

#endif
#ifdef CONFIG_CAMERA_OV2710
                photo::failure="相机缓冲区准备失败";
#endif
                v4l2_requestbuffers request{};
                request.count = kBufferCount;
                request.type = kType;
                request.memory = V4L2_MEMORY_MMAP;
                failed_stage = "request_buffers";
                // The driver may have allocated some buffers before reporting
                // failure. Always request release after attempting allocation.
                buffers_requested = true;
                if (ioctl(fd, VIDIOC_REQBUFS, &request) != 0) {
                    capture_error = errno;
                    break;
                }
                if (request.count == 0 || request.count > kBufferCount) {
                    capture_error = ENOMEM;
                    break;
                }

                for (uint32_t index = 0; index < request.count; ++index) {
                    v4l2_buffer buffer{};
                    buffer.type = kType;
                    buffer.memory = V4L2_MEMORY_MMAP;
                    buffer.index = index;
                    failed_stage = "query_buffer";
                    if (ioctl(fd, VIDIOC_QUERYBUF, &buffer) != 0) {
                        capture_error = errno;
                        break;
                    }
                    if (buffer.length == 0 || buffer.length > kMaxFrameBytes) {
                        capture_error = EOVERFLOW;
                        break;
                    }
                    buffers[index].length = buffer.length;
                    buffers[index].address = mmap(nullptr, buffer.length,
                                                  PROT_READ | PROT_WRITE, MAP_SHARED,
                                                  fd, buffer.m.offset);
                    // esp_video_mman returns nullptr on failure; also accept
                    // MAP_FAILED for conventional mmap implementations.
                    if (buffers[index].address == nullptr ||
                        buffers[index].address == MAP_FAILED) {
                        buffers[index].address = nullptr;
                        capture_error = errno;
                        break;
                    }
                    ++mapped_count;
                    failed_stage = "queue_buffer";
                    if (ioctl(fd, VIDIOC_QBUF, &buffer) != 0) {
                        capture_error = errno;
                        break;
                    }
                }
                if (capture_error != 0) break;

                timeval dequeue_timeout{};
                dequeue_timeout.tv_sec = 3;
                failed_stage = "set_dequeue_timeout";
                if (ioctl(fd, VIDIOC_S_DQBUF_TIMEOUT, &dequeue_timeout) != 0) {
                    capture_error = errno;
                    break;
                }

#ifdef CONFIG_CAMERA_OV2710
                photo::failure="视频流启动失败，请重试";
#endif
                int type = kType;
                failed_stage = "stream_on";
                if (ioctl(fd, VIDIOC_STREAMON, &type) != 0) {
                    capture_error = errno;
                    break;
                }
                streaming = true;

#ifdef CONFIG_CAMERA_OV2710
                photo::failure="没有收到画面，请重试";
                failed_stage="preview";
                auto end=esp_timer_get_time()+90000000LL;
                // OV2710 defaults to 48. Raise the sensor exposure target for paper.
                v4l2_ext_control ae{};
                ae.id=V4L2_CID_CAMERA_AE_LEVEL;
                ae.value=120;
                v4l2_ext_controls settings{};
                settings.ctrl_class=V4L2_CID_USER_CLASS;
                settings.count=1;
                settings.controls=&ae;
                const int ae_result=ioctl(fd,VIDIOC_S_EXT_CTRLS,&settings);
                ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC exposure=%d",ae_result==0?int(ae.value):0);
                photo::PaperTone tone;
                photo::Capture capture;
                unsigned frame_no=0;
                int warmup=8;
                int dropped=0;
                while(!photo::stop && esp_timer_get_time()<end){
                    v4l2_buffer frame{};
                    frame.type=kType;
                    frame.memory=V4L2_MEMORY_MMAP;
                    if(ioctl(fd,VIDIOC_DQBUF,&frame)!=0){
                        capture_error=errno;
                        photo::failure="画面接收中断，请重试";
                        failed_stage="dequeue";
                        break;
                    }
                    if(frame.index>=mapped_count || frame.bytesused>buffers[frame.index].length){
                        capture_error=EOVERFLOW;
                        failed_stage="frame_bounds";
                        break;
                    }
                    // CSI can return empty buffers while the sensor settles.
                    // Never present a partial frame or let repeated drops hang the UI.
                    if((frame.flags & V4L2_BUF_FLAG_ERROR) || frame.bytesused<kMaxFrameBytes){
                        if(++dropped>=8){
                            ESP_LOGW("Claw4V6","CAMERA_DIAGNOSTIC invalid frame bytes=%u flags=%u",
                                     unsigned(frame.bytesused),unsigned(frame.flags));
                            capture_error=EIO;
                            failed_stage="short_frame";
                            photo::failure="画面不完整，请重试";
                            break;
                        }
                    } else if(warmup>0) --warmup;
                    else {
                        dropped=0;
                        if(photo::phase==photo::Phase::Starting)
                            ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC preview_ready=1");
                        bool snap=photo::phase==photo::Phase::Snap;
                        void* source=buffers[frame.index].address;
                        if(snap && !capture.select(source,kMaxFrameBytes,pix.width,pix.height)){
                            if(ioctl(fd,VIDIOC_QBUF,&frame)!=0){capture_error=errno;failed_stage="requeue";break;}
                            continue;
                        }
                        if(snap || frame_no++%12==0){
                            tone.meter(static_cast<const uint16_t*>(source),
                                       pix.width,pix.height,snap);
                            const int next=tone.exposure(ae.value);
                            if(!snap && ae_result==0 && next!=ae.value){
                                const int previous=ae.value;
                                ae.value=next;
                                if(ioctl(fd,VIDIOC_S_EXT_CTRLS,&settings)!=0) ae.value=previous;
                            }
                            ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC paper_level=%d target=%d",
                                     tone.light,int(ae.value));
                        }
                        if(snap){
                            // Keep the MMAP allocation until encoding finishes. STREAMOFF
                            // stops CSI DMA and resets the queues without unmapping pixels.
                            if(ioctl(fd,VIDIOC_STREAMOFF,&type)!=0){
                                capture_error=errno;
                                failed_stage="freeze";
                                photo::failure="画面冻结失败，请重试";
                                break;
                            }
                            streaming=false;
                        }
                        captured=photo::consume(capture,source,frame.bytesused,
                                                pix.width,pix.height,snap,tone);
                        if(captured || snap){
                            if(!captured){
                                failed_stage="jpeg";
                                photo::failure="照片编码失败，请重拍";
                                break;
                            }
                            // CSI is stopped. Keep the descriptor, MMAP slots, XCLK and
                            // sensor alive while reviewing, without collecting images.
                            if(capture.best) heap_caps_free(capture.best);
                            capture.best=nullptr;
                            photo::phase=photo::Phase::Frozen;
                            while(!photo::stop && photo::phase!=photo::Phase::Starting)
                                vTaskDelay(pdMS_TO_TICKS(25));
                            if(photo::stop) break;
                            captured=false;
                            capture.grid.valid=false;
                            capture.burst={};
                            capture.last=0;
                            failed_stage="resume";
                            photo::failure="恢复取景失败，请重试";
                            // esp_video_stop_capture resets both V4L2 queues.
                            for(uint32_t i=0;i<mapped_count;++i){
                                v4l2_buffer slot{};
                                slot.type=kType;
                                slot.memory=V4L2_MEMORY_MMAP;
                                slot.index=i;
                                if(ioctl(fd,VIDIOC_QBUF,&slot)!=0){capture_error=errno;break;}
                            }
                            if(capture_error || photo::stop) break;
                            if(ioctl(fd,VIDIOC_STREAMON,&type)!=0){capture_error=errno;break;}
                            streaming=true;
                            warmup=3;
                            frame_no=0;
                            end=esp_timer_get_time()+90000000LL;
                            ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC resume_stream=1");
                            continue;
                        }
                        photo::failure="取景已超时，请重试";
                    }
                    if(ioctl(fd,VIDIOC_QBUF,&frame)!=0){capture_error=errno;failed_stage="requeue";break;}
                    // DQBUF paces capture at the sensor rate.
                    taskYIELD();
                }
                frame_width=pix.width; frame_height=pix.height;
                frame_format=pix.pixelformat; frame_bytes=kMaxFrameBytes;
#else
                failed_stage = "dequeue_frame";
                v4l2_buffer frame{};
                frame.type = kType;
                frame.memory = V4L2_MEMORY_MMAP;
                if (ioctl(fd, VIDIOC_DQBUF, &frame) != 0) {
                    capture_error = errno;
                } else if (frame.index >= mapped_count ||
                           (frame.flags & V4L2_BUF_FLAG_DONE) == 0 ||
                           (frame.flags & V4L2_BUF_FLAG_ERROR) != 0 ||
                           frame.bytesused == 0 ||
                           frame.bytesused > buffers[frame.index].length) {
                    capture_error = EIO;
                } else {
                    captured = true;
                    frame_width = format.fmt.pix.width;
                    frame_height = format.fmt.pix.height;
                    frame_format = format.fmt.pix.pixelformat;
                    frame_bytes = frame.bytesused;
                }
#endif
            } while (false);
        } else {
            capture_error = errno;
        }

        if (streaming) {
            int type = kType;
            if (ioctl(fd, VIDIOC_STREAMOFF, &type) != 0) cleanup_error = errno;
        }
        for (uint32_t index = 0; index < mapped_count; ++index) {
            if (munmap(buffers[index].address, buffers[index].length) != 0 &&
                cleanup_error == 0) {
                cleanup_error = errno;
            }
        }
        if (buffers_requested) {
            v4l2_requestbuffers release{};
            release.count = 0;
            release.type = kType;
            release.memory = V4L2_MEMORY_MMAP;
            if (ioctl(fd, VIDIOC_REQBUFS, &release) != 0 && cleanup_error == 0) {
                cleanup_error = errno;
            }
        }
        if (fd >= 0 && close(fd) != 0 && cleanup_error == 0) cleanup_error = errno;

        if (captured) {
            ESP_LOGI("Claw4V6", "CAMERA_DIAGNOSTIC frame_capture=1 width=%u height=%u format=0x%08lx bytes=%u saved=0 uploaded=0 cleanup_error=%d",
                     unsigned(frame_width), unsigned(frame_height),
                     static_cast<unsigned long>(frame_format), unsigned(frame_bytes),
                     cleanup_error);
        } else {
            ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC frame_capture=0 stage=%s error=%d cleanup_error=%d",
                     failed_stage, capture_error, cleanup_error);
        }
        return captured && cleanup_error == 0;
    }

    void ProbeCameraSensor() {
        // Diagnostic RAW8 or on-demand RGB565. Always shut down the sensor after use.
        SetOutput(2, false); // CAM_PWDN is active-low.
        vTaskDelay(pdMS_TO_TICKS(200));

        esp_cam_sensor_xclk_handle_t xclk = nullptr;
        bool xclk_started = false;
        bool video_initialized = false;
        esp_err_t error = esp_cam_sensor_xclk_allocate(
            ESP_CAM_SENSOR_XCLK_ESP_CLOCK_ROUTER, &xclk);
        if (error == ESP_OK) {
            esp_cam_sensor_xclk_config_t xclk_config{};
            xclk_config.esp_clock_router_cfg.xclk_pin = CAMERA_XCLK_PIN;
            xclk_config.esp_clock_router_cfg.xclk_freq_hz = CAMERA_XCLK_FREQ_HZ;
            error = esp_cam_sensor_xclk_start(xclk, &xclk_config);
            xclk_started = error == ESP_OK;
        }
        if (error == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(50));
            esp_video_init_csi_config_t csi_config{};
            csi_config.reset_pin = static_cast<gpio_num_t>(-1);
            csi_config.pwdn_pin = static_cast<gpio_num_t>(-1);
            csi_config.sccb_config.init_sccb = false;
            csi_config.sccb_config.i2c_handle = bus_;
            csi_config.sccb_config.freq = 100000;
            esp_video_init_config_t video_config{};
            video_config.csi = &csi_config;
            error = esp_video_init(&video_config);
            video_initialized = error == ESP_OK;
        }
        if (video_initialized) {
            ESP_LOGI("Claw4V6", "CAMERA_DIAGNOSTIC sensor_stack_initialized=1");
#ifdef CONFIG_CAMERA_OV2710
            vTaskDelay(pdMS_TO_TICKS(120));
            photo::failure="屏幕恢复失败，请重试";
            ESP_LOGI("Claw4V6", "CAMERA_DIAGNOSTIC stream_core=%d display_core=%d",
                     int(xPortGetCoreID()), int(camera_dma_core_));
            if (!photo::stop && camera_panel_io_ &&
                esp_lcd_nv3051f_replay_vendor_init(camera_panel_io_)==ESP_OK &&
                !CaptureSingleCameraFrame() && !photo::stop) photo::jpeg.clear();
#else
            CaptureSingleCameraFrame();
#endif
            const esp_err_t deinit_error = esp_video_deinit();
            if (deinit_error != ESP_OK) {
                ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC deinit=%s",
                         esp_err_to_name(deinit_error));
            }
        } else {
#ifdef CONFIG_CAMERA_OV2710
            photo::failure="相机初始化失败，请重试";
#endif
            ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC sensor_stack_initialized=0 error=%s frame_capture=0",
                     esp_err_to_name(error));
        }
        if (xclk_started) {
            const esp_err_t stop_error = esp_cam_sensor_xclk_stop(xclk);
            if (stop_error != ESP_OK) {
                ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC xclk_stop=%s",
                         esp_err_to_name(stop_error));
            }
        }
        if (xclk != nullptr) {
            const esp_err_t free_error = esp_cam_sensor_xclk_free(xclk);
            if (free_error != ESP_OK) {
                ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC xclk_free=%s",
                         esp_err_to_name(free_error));
            }
        }
        SetOutput(2, true); // Return the camera to its powered-down state.
    }
    static void CameraDiagnosticTask(void* context) {
        static_cast<Claw4Board*>(context)->ProbeCameraSensor();
#ifdef CONFIG_CAMERA_OV2710
        // A paused stream may expire during an upload. Its network task owns
        // the result and JPEG until it leaves Sending.
        if(!photo::stop) photo::phase=photo::Phase::Failed;
        photo::running=false;
#endif
        vTaskDelete(nullptr);
    }
#ifdef CONFIG_CAMERA_OV2710
    esp_lcd_panel_io_handle_t camera_panel_io_=nullptr;
    BaseType_t camera_dma_core_=0;
#endif
    void LaunchCameraDiagnostic() {
        constexpr uint32_t kStackSize = 4096;
        constexpr UBaseType_t kPriority = 1;
        const BaseType_t result = xTaskCreate(CameraDiagnosticTask, "v6_camera_probe",
                                              kStackSize, this, kPriority, nullptr);
        if (result != pdPASS) {
            ESP_LOGW("Claw4V6", "CAMERA_DIAGNOSTIC task creation failed");
        }
    }
    void InitializeAudioModule() {
        uart_config_t config{};
        config.baud_rate = 115200;
        config.data_bits = UART_DATA_8_BITS;
        config.parity = UART_PARITY_DISABLE;
        config.stop_bits = UART_STOP_BITS_1;
        config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
        config.source_clk = UART_SCLK_DEFAULT;
        ESP_ERROR_CHECK(uart_param_config(UART_NUM_2, &config));
        ESP_ERROR_CHECK(uart_set_pin(UART_NUM_2, 26, 27, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        ESP_ERROR_CHECK(uart_driver_install(UART_NUM_2, 1024, 0, 0, nullptr, 0));
        vTaskDelay(pdMS_TO_TICKS(300));
        uart_write_bytes(UART_NUM_2, "AT+RX=2\r\n", 9);
        vTaskDelay(pdMS_TO_TICKS(700));
        uart_write_bytes(UART_NUM_2, "AT+MODE=1\r\n", 11);
        // A bounded read prevents a missing module from hanging board startup.
        uint8_t reply[128]{};
        const int bytes = uart_read_bytes(UART_NUM_2, reply, sizeof(reply), pdMS_TO_TICKS(2200));
        ESP_LOGI("Claw4V6", "Audio module local-mode response bytes=%d (clock test still required)", bytes);
    }
    void InitializeDisplay() {
        esp_ldo_channel_config_t power{};
        power.chan_id = 3;
        power.voltage_mv = 2500;
        ESP_ERROR_CHECK(esp_ldo_acquire_channel(&power, &dsi_power_));
        esp_lcd_dsi_bus_handle_t dsi = nullptr;
        esp_lcd_dsi_bus_config_t bus{};
        bus.bus_id = 0;
        bus.num_data_lanes = 2;
        bus.phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT;
        bus.lane_bit_rate_mbps = 1000;
        ESP_ERROR_CHECK(esp_lcd_new_dsi_bus(&bus, &dsi));
        esp_lcd_panel_io_handle_t io = nullptr;
        esp_lcd_dbi_io_config_t dbi = NV3051F_PANEL_IO_DBI_CONFIG();
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_dbi(dsi, &dbi, &io));
        esp_lcd_dpi_panel_config_t dpi{};
        dpi.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
        dpi.dpi_clock_freq_mhz = 36;
        dpi.num_fbs = 2;
        dpi.in_color_format = LCD_COLOR_FMT_RGB888;
        dpi.out_color_format = LCD_COLOR_FMT_RGB888;
        dpi.video_timing.h_size = 720;
        dpi.video_timing.v_size = 720;
        dpi.video_timing.hsync_back_porch = 44;
        dpi.video_timing.hsync_pulse_width = 2;
        dpi.video_timing.hsync_front_porch = 46;
        dpi.video_timing.vsync_back_porch = 14;
        dpi.video_timing.vsync_pulse_width = 2;
        dpi.video_timing.vsync_front_porch = 16;
        nv3051f_vendor_config_t vendor{};
        vendor.mipi_config.dsi_bus = dsi;
        vendor.mipi_config.dpi_config = &dpi;
        esp_lcd_panel_dev_config_t panel_config{};
        panel_config.reset_gpio_num = DISPLAY_RESET_PIN;
        panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
        panel_config.bits_per_pixel = 24;
        panel_config.vendor_config = &vendor;
        esp_lcd_panel_handle_t panel = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_nv3051f(io, &panel_config, &panel));
        ESP_ERROR_CHECK(esp_lcd_dpi_panel_enable_dma2d(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
        display_ = new Claw4Display(io, panel);
#ifdef CONFIG_CAMERA_OV2710
        // LCD DPI and CSI share the dw_gdma0 private interrupt group.
        // Request and release both channels from the same CPU.
        camera_dma_core_=xPortGetCoreID();
        camera_panel_io_=io;
        photo::start=[]{
            auto* board=static_cast<Claw4Board*>(&Board::GetInstance());
            if(xTaskCreatePinnedToCore(CameraDiagnosticTask, "photo_capture", 16384, board,
                                       tskIDLE_PRIORITY + 4, nullptr, board->camera_dma_core_)!=pdPASS){
                photo::phase=photo::Phase::Failed;
                photo::running=false;
            }
        };
#endif
        GetBacklight()->SetBrightness(65);
        ESP_LOGI("Claw4V6", "NV3051F display initialized, native RGB888");
    }
    void InitializeTouch() {
        esp_lcd_panel_io_i2c_config_t config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
        config.scl_speed_hz = 100000;
        if (i2c_master_probe(bus_, config.dev_addr, 100) != ESP_OK) config.dev_addr = 0x14;
        esp_lcd_panel_io_handle_t io = nullptr;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(bus_, &config, &io));
        esp_lcd_touch_config_t touch_config{};
        touch_config.x_max = 720;
        touch_config.y_max = 720;
        touch_config.rst_gpio_num = GPIO_NUM_NC;
        touch_config.int_gpio_num = GPIO_NUM_NC;
        esp_lcd_touch_handle_t touch = nullptr;
        ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(io, &touch_config, &touch));
        const lvgl_port_touch_cfg_t lv_touch = {.disp = lv_display_get_default(), .handle = touch};
        ESP_ERROR_CHECK(lvgl_port_add_touch(&lv_touch) ? ESP_OK : ESP_FAIL);
        ESP_LOGI("Claw4V6", "GT911 touch initialized");
    }
public:
    Claw4Board() {
        InitializeBus();
        i2c_device_config_t gauge_config{};
        gauge_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        gauge_config.device_address = 0x55;
        gauge_config.scl_speed_hz = 100000;
        if (i2c_master_bus_add_device(bus_, &gauge_config, &gauge_) != ESP_OK)
            ESP_LOGW("Claw4V6", "Battery gauge unavailable");
        InitializeAudioModule();
        InitializeDisplay();
        InitializeTouch();
        audio_ = new Claw4Audio([this](bool enable) { SetOutput(8, enable); });
#if CONFIG_CLAW4_M0_DIAGNOSTICS || CONFIG_CLAW4_TIMER_PREVIEW
        StartPowerKeyDiagnostic();
#endif
    }
    void RequestSdCardDiagnostic() { LaunchSdCardDiagnostic(); }
    // Metalio BQ27220 voltage estimate (3.3–4.2 V). No gauge writes or shutdown.
    bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        std::lock_guard<std::mutex> guard(gauge_mutex_);
        if (!gauge_) return false;
        const auto now = esp_timer_get_time();
        if (now >= next_sample_) {
            next_sample_ = now + 10000000;
            auto read = [&](uint8_t reg, uint16_t& value) {
                uint8_t bytes[2]{};
                if (i2c_master_transmit_receive(gauge_, &reg, 1, bytes, 2, 30) != ESP_OK) return false;
                value = bytes[0] | (bytes[1] << 8);
                return true;
            };
            uint16_t mv = 0, ma = 0;
            if (!read(0x08, mv) || mv < 2400 || mv > 4600) {
                battery_percent.store(-1);
                return false;
            }
            current_ma_ = read(0x0c, ma) ? static_cast<int16_t>(ma) : 0;
            const int raw = mv <= 3300 ? 0 : mv >= 4200 ? 100 : (mv - 3300 + 4) / 9;
            const int old = battery_percent.load();
            battery_percent.store(old < 0 || raw == 0 || raw == 100 ? raw : (old + raw + 1) / 2);
        }
        level = battery_percent.load();
        charging = current_ma_ > 5;
        discharging = current_ma_ < -5;
        return level >= 0;
    }
    Display* GetDisplay() override { return display_; }
    AudioCodec* GetAudioCodec() override { return audio_; }
    Backlight* GetBacklight() override {
        static PwmBacklight light(DISPLAY_BACKLIGHT_PIN, false);
        return &light;
    }
};
DECLARE_BOARD(Claw4Board);

void Claw4StartSdCardDiagnostic() {
    static_cast<Claw4Board&>(Board::GetInstance()).RequestSdCardDiagnostic();
}
