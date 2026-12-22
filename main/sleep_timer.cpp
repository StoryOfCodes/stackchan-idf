// SPDX-License-Identifier: BSL-1.0

#include "sleep_timer.hpp"

#include <atomic>
#include <string>

#include <M5Unified.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config_service/ota.hpp"
#include "shared_state.hpp"
#include "wifi_sta.hpp"

namespace stackchan::app::sleep_timer {

namespace {

constexpr const char* kTag = "sleep";
constexpr gpio_num_t kWakePin = GPIO_NUM_1; // active low, internal pull-up
constexpr std::int64_t kYieldTimeoutUs = 4'000'000;
constexpr std::uint8_t kLp5562Addr = 0x30; // AtomS3R backlight driver

SharedState* g_state = nullptr;
std::int64_t g_timeout_us = 0; // 0 = disabled
std::atomic<bool> g_http_activity{false};
std::int64_t g_last_activity_us = 0;

void on_http_event(void*, esp_event_base_t, std::int32_t, void*)
{
    g_http_activity.store(true, std::memory_order_relaxed);
}

bool button_down()
{
    return gpio_get_level(kWakePin) == 0;
}

bool ota_busy()
{
    return config::ota::status_json().find("\"state\":\"receiving\"") != std::string::npos;
}

// Anything that must keep the device awake right now.
bool busy()
{
    // In a turn. Reconnects do not count, so a device without Wi-Fi still goes
    // to sleep. UserSpeaking is only a mic loudness gate, so it must not
    // restart the timer (a noisy room would drain the battery); poll() merely
    // avoids falling asleep in that moment.
    const ConvStatus cs = g_state->conv.status.load(std::memory_order_relaxed);
    return cs == ConvStatus::Talking || cs == ConvStatus::Thinking ||
           cs == ConvStatus::ToolRunning || cs == ConvStatus::AgentWaiting ||
           g_state->reminder_pending() ||
           g_state->audio_stream_active.load(std::memory_order_relaxed) ||
           g_state->dance.active.load(std::memory_order_relaxed) ||
           g_state->lt.active.load(std::memory_order_relaxed) ||
           wifi_ap_active() || M5.BtnA.isPressed() || button_down();
}

[[noreturn]] void enter_deep_sleep()
{
    ESP_LOGW(kTag, "inactive -> deep sleep; wake with a button from GPIO%d to GND",
             static_cast<int>(kWakePin));

    // Reuse the BLE-audio handoff: the conversation task ends mic + speaker
    // (codec powered down, amplifier muted) and closes the session. It does
    // not answer while waiting for Wi-Fi or reconnecting; audio is off then.
    g_state->audio_stream_active.store(true, std::memory_order_release);
    const std::int64_t deadline = esp_timer_get_time() + kYieldTimeoutUs;
    while (!g_state->conv.yielded_i2s.load(std::memory_order_acquire) &&
           esp_timer_get_time() < deadline) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    // Park the render and LED tasks before touching the display / I2C bus.
    g_state->i2c_quiesce.store(true, std::memory_order_release);
    vTaskDelay(pdMS_TO_TICKS(300));
    M5.Imu.sleep();
    M5.Display.sleep();
    M5.Display.waitDisplay();
    // The backlight driver is a separate chip that keeps running on its own.
    M5.In_I2C.writeRegister8(kLp5562Addr, 0x00, 0x00, 400000);
    (void)esp_wifi_stop();

    // A button still held here would wake us at once: wait for release.
    while (button_down()) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    // ext0 keeps the RTC peripherals powered, so the internal pull-up works
    // during sleep and no external resistor is needed.
    ESP_ERROR_CHECK(rtc_gpio_init(kWakePin));
    ESP_ERROR_CHECK(rtc_gpio_set_direction(kWakePin, RTC_GPIO_MODE_INPUT_ONLY));
    ESP_ERROR_CHECK(rtc_gpio_pulldown_dis(kWakePin));
    ESP_ERROR_CHECK(rtc_gpio_pullup_en(kWakePin));
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(kWakePin, 0));
    esp_deep_sleep_start();
}

} // namespace

void init(SharedState& state, std::uint16_t minutes)
{
    if (M5.getBoard() != m5::board_t::board_M5AtomS3R) return;
    g_state = &state;

    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        ESP_LOGI(kTag, "woken by button on GPIO%d", static_cast<int>(kWakePin));
    }
    // After an ext0 wake the pad still belongs to the RTC block.
    (void)rtc_gpio_deinit(kWakePin);
    gpio_config_t io{};
    io.pin_bit_mask = 1ULL << kWakePin;
    io.mode = GPIO_MODE_INPUT;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&io));

    // Using the settings page counts as activity.
    (void)esp_event_handler_register(ESP_HTTP_SERVER_EVENT, ESP_EVENT_ANY_ID, &on_http_event,
                                     nullptr);

    g_timeout_us = static_cast<std::int64_t>(minutes) * 60 * 1'000'000;
    g_last_activity_us = esp_timer_get_time();
    if (minutes == 0) {
        ESP_LOGI(kTag, "inactivity sleep disabled");
    } else {
        ESP_LOGI(kTag, "deep sleep after %u min without activity", static_cast<unsigned>(minutes));
    }
}

void poll()
{
    if (g_state == nullptr || g_timeout_us == 0) return;
    const std::int64_t now = esp_timer_get_time();
    if (g_http_activity.exchange(false, std::memory_order_relaxed) || busy()) {
        g_last_activity_us = now;
        return;
    }
    if (now - g_last_activity_us < g_timeout_us) return;
    if (g_state->conv.status.load(std::memory_order_relaxed) == ConvStatus::UserSpeaking) return;
    if (ota_busy()) { // checked last: builds a string
        g_last_activity_us = now;
        return;
    }
    enter_deep_sleep();
}

} // namespace stackchan::app::sleep_timer
