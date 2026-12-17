#!/usr/bin/env python3
"""Apply Bap's Waveshare 3.49 V2 board adaptations to the pinned XiaoZhi checkout.

The script is deliberately idempotent and fails on unknown upstream source instead of
silently applying a partial hardware port.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()
board_dir = root / "main/boards/waveshare/esp32-s3-touch-lcd-3.49-v2"
board_file = board_dir / "waveshare-s3-touch-lcd-3.49-v2.cc"
display_file = board_dir / "custom_lcd_display.cc"
display_header = board_dir / "custom_lcd_display.h"
lcd_file = root / "main/display/lcd_display.cc"
kconfig_file = root / "main/Kconfig.projbuild"


def patch_text(path: Path, replacements: list[tuple[str, str]]) -> None:
    text = path.read_text(encoding="utf-8")
    original = text
    for old, new in replacements:
        # Test the replacement first: many anchors (class members and function names)
        # remain as substrings inside their patched replacement.
        if new and new in text:
            continue
        count = text.count(old)
        if count == 0:
            if not new:  # an intentionally deleted local declaration
                continue
            raise SystemExit(f"{path}: patch anchor not found:\n{old[:160]}")
        if count != 1:
            raise SystemExit(f"{path}: expected one anchor, found {count}:\n{old[:160]}")
        text = text.replace(old, new)
    if text != original:
        path.write_text(text, encoding="utf-8")


if not board_file.is_file():
    raise SystemExit(f"Waveshare board source not found: {board_file}")

patch_text(board_file, [
    (
        '#include "config.h"\n',
        '''#include "config.h"
#include <mutex>
#include <driver/usb_serial_jtag.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>
#if CONFIG_USE_GEMINI_LIVE
#include "assistant/assistant.h"
#include "assistant/assistant_config.h"
#include "assistant/assistant_keyboard.h"
#include "assistant/assistant_menu.h"
#include "assistant/axs15231b_touch.h"
#include "display/display.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#endif
'''
    ),
    (
        '#define TAG "waveshare_lcd_3_49_v2"\n',
        '''#define TAG "waveshare_lcd_3_49_v2"

#if CONFIG_USE_GEMINI_LIVE
struct BapTouchMessage {
    assistant::TouchEvent event;
    int x;
    int y;
};
static QueueHandle_t bap_touch_queue = nullptr;

static void BapTouchTask(void*) {
    BapTouchMessage message{};
    for (;;) {
        if (xQueueReceive(bap_touch_queue, &message, portMAX_DELAY) == pdTRUE) {
            assistant::OnTouch(message.event, message.x, message.y);
        }
    }
}
#endif

// Gates the TCA9554 backlight boost enable (EXIO1) alongside the inverted GPIO42 PWM
// so screen-off shuts down the boost converter instead of leaving faint backlight glow.
class WavesharePwmBacklight : public PwmBacklight {
public:
    WavesharePwmBacklight(gpio_num_t pin, bool output_invert,
                          std::function<void(bool)> boost_enable)
        : PwmBacklight(pin, output_invert), boost_enable_(std::move(boost_enable)) {}

    void SetBrightnessImpl(uint8_t brightness) override {
        PwmBacklight::SetBrightnessImpl(brightness);
        const bool want_on = brightness > 0;
        if (boost_enable_ && (!boost_initialized_ || boost_on_ != want_on)) {
            boost_enable_(want_on);
            boost_on_ = want_on;
            boost_initialized_ = true;
        }
    }

private:
    std::function<void(bool)> boost_enable_;
    bool boost_initialized_ = false;
    bool boost_on_ = false;
};
'''
    ),
    (
        '    LcdDisplay* display_;\n',
        '''    LcdDisplay* display_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    std::mutex io_expander_mutex_;
    adc_oneshot_unit_handle_t batt_adc_ = nullptr;
    adc_cali_handle_t batt_cali_ = nullptr;
    esp_timer_handle_t alarm_dim_timer_ = nullptr;
'''
    ),
    (
        '        esp_lcd_panel_handle_t panel = nullptr;\n',
        ''
    ),
    (
        'esp_lcd_new_panel_axs15231b(panel_io, &panel_config, &panel);',
        'ESP_ERROR_CHECK(esp_lcd_new_panel_axs15231b(panel_io, &panel_config, &panel_));'
    ),
    (
        '        esp_lcd_panel_init(panel);',
        '        ESP_ERROR_CHECK(esp_lcd_panel_init(panel_));'
    ),
    (
        'display_ = new CustomLcdDisplay(panel_io, panel,',
        'display_ = new CustomLcdDisplay(panel_io, panel_,'
    ),
    (
        '''    void InitializeButtons() {
''',
        '''    esp_err_t SetExpanderLevel(uint32_t pin_mask, uint32_t level) {
        std::lock_guard<std::mutex> lock(io_expander_mutex_);
        if (io_expander == nullptr) return ESP_ERR_INVALID_STATE;
        return esp_io_expander_set_level(io_expander, pin_mask, level);
    }

    void InitializeBatteryAdc() {
        // VBAT divider (200k / 100k = 1/3) on GPIO4 (ADC1_CH3).
        const adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = ADC_UNIT_1};
        if (adc_oneshot_new_unit(&unit_cfg, &batt_adc_) != ESP_OK) {
            batt_adc_ = nullptr;
            return;
        }
        const adc_oneshot_chan_cfg_t ch_cfg = {
            .atten = ADC_ATTEN_DB_12,
            .bitwidth = ADC_BITWIDTH_12,
        };
        if (adc_oneshot_config_channel(batt_adc_, ADC_CHANNEL_3, &ch_cfg) != ESP_OK) {
            return;
        }
        const adc_cali_curve_fitting_config_t cali_cfg = {
            .unit_id = ADC_UNIT_1,
            .chan = ADC_CHANNEL_3,
            .atten = ADC_ATTEN_DB_12,
            .bitwidth = ADC_BITWIDTH_12,
        };
        if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &batt_cali_) != ESP_OK) {
            batt_cali_ = nullptr;
            ESP_LOGW(TAG, "Battery ADC calibration unavailable");
        }
    }

    void ReinitPanel() {
        if (panel_ == nullptr || display_ == nullptr || io_expander == nullptr) return;
        DisplayLockGuard lock(display_);
        // The AXS15231B reset line is connected through TCA9554 EXIO5, not a GPIO.
        // Do NOT call esp_lcd_panel_disp_on_off(panel_, true): upstream esp_lcd_axs15231b
        // has an inverted boolean bug that sends 0x28 (DISPOFF) for true, blanking the glass
        // and stopping in-cell touch scanning. esp_lcd_panel_init() ends with 0x29 (DISPON).
        esp_err_t err = SetExpanderLevel(IO_EXPANDER_PIN_NUM_5, 1);
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(30));
            err = SetExpanderLevel(IO_EXPANDER_PIN_NUM_5, 0);
        }
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(250));
            err = SetExpanderLevel(IO_EXPANDER_PIN_NUM_5, 1);
        }
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(30));
            err = esp_lcd_panel_init(panel_);
        }
        if (err != ESP_OK) ESP_LOGW(TAG, "Panel recovery failed: %s", esp_err_to_name(err));
        lv_obj_invalidate(lv_screen_active());
    }

    void InitializeButtons() {
'''
    ),
    (
        '''        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
''',
        '''        boot_button_.OnClick([this]() {
#if CONFIG_USE_GEMINI_LIVE
            if (assistant::ScreenIsOff()) {
                assistant::NoteActivity();
            }
            // Single press (< 1 s) while in the menu or keyboard returns straight to the home screen.
            if (assistant::MenuIsOpen() || assistant::KeyboardIsOpen()) {
                Application::GetInstance().Schedule([]() { assistant::MenuClose(); });
                return;
            }
#endif
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
'''
    ),
    (
        '        boot_button_(BOOT_BUTTON_GPIO),\n',
        '        boot_button_(BOOT_BUTTON_GPIO, false, 1000),  // single press max 1 s\n'
    ),
    (
        '''        pwr_button_.OnLongPress([this]() {
            if(is_PwrControlEn) {
                is_PwrControlEn = false;
                esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_6, 0);
            }
        });
''',
        '''        pwr_button_.OnLongPress([this]() {
#if CONFIG_USE_GEMINI_LIVE
            // Schedule on the main app task so power-off checks never block the button timer task.
            Application::GetInstance().Schedule([]() { assistant::PowerOffNow(); });
#else
            if (is_PwrControlEn) {
                is_PwrControlEn = false;
                SetExpanderLevel(IO_EXPANDER_PIN_NUM_6, 0);
            }
#endif
        });
'''
    ),
    (
        '''        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = I2C_Touch_ADDRESS,
            .scl_speed_hz = 300000,
        };
''',
        '''        // AXS15231B stretches SCL while preparing its touch packet.
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = I2C_Touch_ADDRESS,
            .scl_speed_hz = 300000,
            .scl_wait_us = 200000,
        };
'''
    ),
    (
        '''        touch_indev = lv_indev_create();
        lv_indev_set_type(touch_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(touch_indev, TouchInputReadCallback);
        lv_indev_set_user_data(touch_indev, disp_touch_dev_handle);
''',
        '''        touch_indev = lv_indev_create();
        lv_indev_set_type(touch_indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(touch_indev, TouchInputReadCallback);
        lv_indev_set_user_data(touch_indev, disp_touch_dev_handle);
#if CONFIG_USE_GEMINI_LIVE
        bap_touch_queue = xQueueCreate(8, sizeof(BapTouchMessage));
        if (bap_touch_queue == nullptr ||
            xTaskCreate(BapTouchTask, "bap_touch", 4096, nullptr, 3, nullptr) != pdPASS) {
            ESP_LOGE(TAG, "Failed to start Bap touch event task");
            if (bap_touch_queue != nullptr) {
                vQueueDelete(bap_touch_queue);
                bap_touch_queue = nullptr;
            }
        }
#endif
'''
    ),
    (
        '''        InitializeTouch();
        GetPwrCurrentState();
        GetBacklight()->RestoreBrightness();
''',
        '''        InitializeTouch();
        InitializeBatteryAdc();
#if CONFIG_USE_GEMINI_LIVE
        assistant::StartCrashLog();
        assistant::MenuInitWifiScan();
        const esp_timer_create_args_t dim_args = {
            .callback = [](void* arg) {
                auto* self = static_cast<CustomBoard*>(arg);
                Application::GetInstance().Schedule([self]() {
                    if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle &&
                        assistant::HasPendingAlarms()) {
                        assistant::SetScreenOff(true);
                        if (auto* backlight = self->GetBacklight()) {
                            backlight->SetBrightness(0);
                        }
                    }
                });
            },
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "alarm_dim",
            .skip_unhandled_events = true,
        };
        esp_timer_create(&dim_args, &alarm_dim_timer_);
        assistant::SetPowerOffHandler([this]() {
            if (io_expander == nullptr) return false;
            if (assistant::HasPendingAlarms()) {
                if (auto* disp = GetDisplay()) {
                    disp->ShowNotification(
                        assistant::Localize(
                            "Đang có hẹn giờ hoặc báo thức; thiết bị sẽ tiếp tục hoạt động")
                            .c_str(),
                        2500);
                }
                if (alarm_dim_timer_ != nullptr) {
                    esp_timer_stop(alarm_dim_timer_);
                    esp_timer_start_once(alarm_dim_timer_, 2500 * 1000);
                }
                return true;  // keep the MCU alive so scheduled alarms can still fire
            }
            if (auto* backlight = GetBacklight()) {
                backlight->SetBrightness(0);
            }
            SetExpanderLevel(IO_EXPANDER_PIN_NUM_7, 0);  // mute speaker amp
            is_PwrControlEn = false;
            if (SetExpanderLevel(IO_EXPANDER_PIN_NUM_6, 0) != ESP_OK) {
                SetExpanderLevel(IO_EXPANDER_PIN_NUM_7, 1);
                is_PwrControlEn = true;
                if (auto* backlight = GetBacklight()) backlight->RestoreBrightness();
                return false;
            }
            // Wait for PWR release (battery power cuts immediately once PWR is released).
            for (int i = 0; i < 75 && gpio_get_level(PWR_BUTTON_GPIO) == 0; ++i) {
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            vTaskDelay(pdMS_TO_TICKS(300));
            // Still alive past EXIO6=0 after PWR release: USB is powering the board.
            SetExpanderLevel(IO_EXPANDER_PIN_NUM_6, 1);
            SetExpanderLevel(IO_EXPANDER_PIN_NUM_7, 1);
            is_PwrControlEn = true;
            if (auto* backlight = GetBacklight()) {
                backlight->RestoreBrightness();
            }
            return false;
        });
        assistant::SetWakeHandler([]() {
            if (auto* backlight = Board::GetInstance().GetBacklight())
                backlight->RestoreBrightness();
        });
        assistant::SetPanelRecovery([]() {
            auto& board = static_cast<CustomBoard&>(Board::GetInstance());
            board.ReinitPanel();
        });
#endif
        GetPwrCurrentState();
        GetBacklight()->RestoreBrightness();
'''
    ),
    (
        '''    virtual Backlight* GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        return &backlight;
    }
''',
        '''    virtual bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        if (batt_adc_ == nullptr || batt_cali_ == nullptr) {
            return false;
        }
        int sum = 0;
        for (int i = 0; i < 8; ++i) {
            int raw = 0;
            if (adc_oneshot_read(batt_adc_, ADC_CHANNEL_3, &raw) != ESP_OK) {
                return false;
            }
            sum += raw;
        }
        int mv = 0;
        if (adc_cali_raw_to_voltage(batt_cali_, sum / 8, &mv) != ESP_OK) {
            return false;
        }
        const int v = mv * 3;  // 200k / 100k voltage divider
        if (v < 2500) {
            return false;  // no battery connected
        }
        int pct = (-v * v + 9016 * v - 19189000) / 10000;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        level = pct;
        charging = usb_serial_jtag_is_connected();
        discharging = !charging;
        return true;
    }

    virtual Backlight* GetBacklight() override {
        static WavesharePwmBacklight backlight(
            DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT,
            [this](bool on) { SetExpanderLevel(IO_EXPANDER_PIN_NUM_1, on ? 1 : 0); });
        return &backlight;
    }
'''
    ),
])

# Replace the callback as a whole: handle AXS15231B 0xD3 idle frames, lift events, and axis rotation.
text = board_file.read_text(encoding="utf-8")
start = text.find('    static void TouchInputReadCallback(')
end = text.find('    void GetPwrCurrentState()', start)
if start < 0 or end < 0:
    raise SystemExit("TouchInputReadCallback/GetPwrCurrentState anchors not found")
old_callback = text[start:end]
new_callback = '''    static void TouchInputReadCallback(lv_indev_t* indev, lv_indev_data_t* indevData) {
        i2c_master_dev_handle_t i2c_dev =
            static_cast<i2c_master_dev_handle_t>(lv_indev_get_user_data(indev));
        static constexpr uint8_t read_touchpad_cmd[11] = {
            0xb5, 0xab, 0xa5, 0x5a, 0x0, 0x0, 0x0, 0x0e, 0x0, 0x0, 0x0
        };
        uint8_t buff[32] = {0};
        const esp_err_t read_err =
            i2c_master_transmit_receive(i2c_dev, read_touchpad_cmd, sizeof(read_touchpad_cmd),
                                        buff, sizeof(buff), 20);
#if CONFIG_USE_GEMINI_LIVE
        static assistant::Axs15231bTouchTracker tracker(DISPLAY_WIDTH, DISPLAY_HEIGHT);
        const auto sample = tracker.Update(read_err == ESP_OK, buff, esp_timer_get_time());
        indevData->state = sample.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        indevData->point.x = sample.x;
        indevData->point.y = sample.y;
        using T = assistant::Axs15231bSample::Transition;
        if (bap_touch_queue != nullptr && sample.transition != T::kNone) {
            assistant::TouchEvent ev = assistant::TouchEvent::kMove;
            if (sample.transition == T::kDown) ev = assistant::TouchEvent::kDown;
            else if (sample.transition == T::kUp) ev = assistant::TouchEvent::kUp;
            BapTouchMessage message{ev, sample.x, sample.y};
            xQueueSend(bap_touch_queue, &message, 0);
        }
        if (sample.transition == T::kDown && !assistant::KeyboardIsOpen()) {
            ESP_LOGI(TAG, "Touch: (%d,%d)", sample.x, sample.y);  // never log Wi-Fi password keys
        }
#else
        static bool down = false;
        static int last_x = 0, last_y = 0;
        static int64_t last_us = 0;
        bool fresh = false;
        for (int i = 0; read_err == ESP_OK && i < 14; ++i) {
            fresh = fresh || buff[i] != 0xD3;
        }
        const int64_t now = esp_timer_get_time();
        if (fresh) {
            down = buff[1] > 0 && buff[1] < 5 && ((buff[2] >> 6) & 0x03) != 1;
            if (down) {
                int raw_x = ((static_cast<int>(buff[2]) & 0x0F) << 8) | static_cast<int>(buff[3]);
                int raw_y = ((static_cast<int>(buff[4]) & 0x0F) << 8) | static_cast<int>(buff[5]);
                if (raw_x >= DISPLAY_HEIGHT) raw_x = DISPLAY_HEIGHT - 1;
                if (raw_y >= DISPLAY_WIDTH) raw_y = DISPLAY_WIDTH - 1;
                last_x = raw_y;
                last_y = DISPLAY_HEIGHT - 1 - raw_x;
            }
            last_us = now;
        } else if (down && now - last_us > 80000) {
            down = false;
        }
        indevData->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        indevData->point.x = last_x;
        indevData->point.y = last_y;
#endif
    }

'''
if old_callback != new_callback:
    text = text[:start] + new_callback + text[end:]
    board_file.write_text(text, encoding="utf-8")

# Stack and refresh period belong to this board's custom display class, not SpiLcdDisplay.
patch_text(display_file, [
    (
        '''    port_cfg.task_priority = 2;
    port_cfg.timer_period_ms = 50;
''',
        '''    port_cfg.task_priority = 2;
    port_cfg.task_stack = 12 * 1024;  // native animated faces need more than the default stack
    port_cfg.timer_period_ms = 5;     // smoother LVGL face and mouth animation
'''
    )
])

# Move the face anchor upward on portrait panels to leave room for conversation subtitles.
patch_text(lcd_file, [
    (
        '    lv_obj_align(emoji_box_, LV_ALIGN_CENTER, 0, 0);',
        '''    lv_obj_align(emoji_box_, LV_ALIGN_CENTER, 0,
                 LV_VER_RES > LV_HOR_RES * 2 ? -LV_VER_RES / 6 : 0);'''
    )
])

# Add a selectable default language while preserving Vietnamese as the upstream default.
kconfig = kconfig_file.read_text(encoding="utf-8")
if "config BAP_DEFAULT_LANGUAGE" not in kconfig:
    anchor = '''config GEMINI_GOOGLE_SEARCH
    bool "Enable Google Search grounding tool"
    default y
    depends on USE_GEMINI_LIVE
'''
    if kconfig.count(anchor) != 1:
        raise SystemExit("Kconfig: Gemini language option anchor not found")
    kconfig = kconfig.replace(anchor, anchor + '''config BAP_DEFAULT_LANGUAGE
    string "Default Bap UI language"
    default "vi"
    depends on USE_GEMINI_LIVE
''')
    kconfig_file.write_text(kconfig, encoding="utf-8")


# Board-local portrait UI: keep status above the face and wrapped subtitles below it,
# preserving transparent bottom_bar_ and -10 px margin across SetChatMessage()/SetTheme().
patch_text(display_header, [
    (
        """                  bool mirror_x, bool mirror_y, bool swap_xy);
private:""",
        """                  bool mirror_x, bool mirror_y, bool swap_xy);
    void SetupUI() override;
    void SetChatMessage(const char* role, const char* content) override;
    void SetTheme(Theme* theme) override;
private:"""
    )
])

patch_text(display_file, [
    (
        """#include "config.h"
""",
        """#include "config.h"
#if CONFIG_USE_GEMINI_LIVE
#include "display/display.h"
LV_FONT_DECLARE(font_chat_24);
#endif
"""
    ),
    (
        """CustomLcdDisplay::CustomLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
""",
        """void CustomLcdDisplay::SetupUI() {
    LcdDisplay::SetupUI();
#if CONFIG_USE_GEMINI_LIVE
    DisplayLockGuard lock(this);
    const int width = LV_HOR_RES;
    const int line = font_chat_24.line_height;
    const int status_height = LV_MAX(line, 32);

    if (top_bar_ != nullptr) {
        lv_obj_set_size(top_bar_, width, status_height);
        lv_obj_set_style_pad_top(top_bar_, 4, 0);
        lv_obj_set_style_pad_bottom(top_bar_, 1, 0);
        lv_obj_set_style_pad_left(top_bar_, 5, 0);
        lv_obj_set_style_pad_right(top_bar_, 5, 0);
    }

    if (status_bar_ != nullptr) {
        lv_obj_set_size(status_bar_, width, line + 4);
        lv_obj_set_style_layout(status_bar_, LV_LAYOUT_NONE, 0);
        lv_obj_set_style_pad_all(status_bar_, 0, 0);
        lv_obj_set_y(status_bar_, status_height);
    }
    if (status_label_ != nullptr) {
        lv_obj_set_style_text_font(status_label_, &font_chat_24, 0);
        lv_obj_set_width(status_label_, width - 12);
        lv_obj_set_style_text_align(status_label_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(status_label_, LV_ALIGN_CENTER, 0, 0);
    }
    if (notification_label_ != nullptr) {
        lv_obj_set_style_text_font(notification_label_, &font_chat_24, 0);
        lv_obj_set_width(notification_label_, width - 12);
        lv_obj_set_style_text_align(notification_label_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(notification_label_, LV_ALIGN_CENTER, 0, 0);
    }

    // Six wrapped subtitle lines (+ line spacing) at the bottom of the 172x640 portrait panel.
    const int subtitle_h = line * 6 + 10;
    if (bottom_bar_ != nullptr) {
        lv_obj_set_style_bg_opa(bottom_bar_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(bottom_bar_, 0, 0);
        lv_obj_set_style_pad_all(bottom_bar_, 0, 0);
        lv_obj_set_size(bottom_bar_, width - 8, subtitle_h + 4);
        lv_obj_align(bottom_bar_, LV_ALIGN_BOTTOM_MID, 0, -10);
    }
    if (chat_message_label_ != nullptr) {
        lv_obj_set_style_text_font(chat_message_label_, &font_chat_24, 0);
        lv_obj_set_width(chat_message_label_, width - 14);
        lv_obj_set_height(chat_message_label_, subtitle_h);
        lv_label_set_long_mode(chat_message_label_, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(chat_message_label_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_line_space(chat_message_label_, 1, 0);
        lv_obj_align(chat_message_label_, LV_ALIGN_CENTER, 0, 0);
    }
#endif
}

void CustomLcdDisplay::SetChatMessage(const char* role, const char* content) {
    LcdDisplay::SetChatMessage(role, content);
#if CONFIG_USE_GEMINI_LIVE
    DisplayLockGuard lock(this);
    if (bottom_bar_ != nullptr) {
        // LcdDisplay::SetChatMessage resets bottom_bar_ y-offset to 0 on every update.
        lv_obj_align(bottom_bar_, LV_ALIGN_BOTTOM_MID, 0, -10);
    }
#endif
}

void CustomLcdDisplay::SetTheme(Theme* theme) {
    LcdDisplay::SetTheme(theme);
#if CONFIG_USE_GEMINI_LIVE
    DisplayLockGuard lock(this);
    if (bottom_bar_ != nullptr) {
        // LcdDisplay::SetTheme resets bottom_bar_ opacity to 50%; keep subtitles floating.
        lv_obj_set_style_bg_opa(bottom_bar_, LV_OPA_TRANSP, 0);
    }
#endif
}

CustomLcdDisplay::CustomLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
"""
    )
])

print("Applied Bap Waveshare 3.49 V2 board adaptations.")
