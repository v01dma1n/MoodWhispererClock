// Bench test for the SM16714P RGBW board on GPIO 32.
//
// Result 2026-11-27, spare ESP32 on the bench: WS2812 timing works, bytes are
// R, G, B, W in that order, with 3.3 V data straight from the GPIO. So the
// main app can use the model and format below as they are.
//
// Boots into tube amber at 50 % and waits for commands on the serial console
// (idf.py monitor, 115200), one per line:
//   <0-100>     tube amber at that percent of full scale, e.g. 30
//   w <0-100>   white die only at that percent
//   test        run the old test once (amber warm-up, channel map, fades,
//               hue turn), then go back to the last setting
//   off         same as 0
// Level changes fade over about 0.5 s so you can see the step, not a jump.
//
// It's a 3 W LED on a small board. Over 50 % gets warm fast without a
// heatsink, keep it short.

#include <cmath>
#include <cstdint>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

static const char *TAG = "accent";

constexpr int     ACCENT_GPIO  = 32;
constexpr auto    ACCENT_MODEL = LED_MODEL_WS2812;     // try LED_MODEL_SK6812 if dead
#define           ACCENT_FORMAT  LED_STRIP_COLOR_COMPONENT_FMT_RGBW  // bytes go out as R,G,B,W

// Levels for the built-in test. Commands can go up to 100 %.
constexpr uint8_t TEST_LEVEL = 40;
constexpr uint8_t MAX_LEVEL  = 128;

static led_strip_handle_t s_strip = nullptr;

static void show(uint8_t r, uint8_t g, uint8_t b, uint8_t w)
{
    ESP_ERROR_CHECK(led_strip_set_pixel_rgbw(s_strip, 0, r, g, b, w));
    ESP_ERROR_CHECK(led_strip_refresh(s_strip));
}

static void hold(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

// Same warm amber as GLOW_R/G/B in main/mood_leds.cpp, scaled by the same
// 0.5 cap, so the two can be compared side by side. White channel off.
static void tube_amber()
{
    constexpr float R = 255, G = 80, B = 5, CAP = 0.5f;
    ESP_LOGI(TAG, "tube amber, warming up");
    for (int i = 0; i <= 75; i++) {            // ~1.5 s, like the mood LEDs' warm-up
        float k = CAP * i / 75.0f;
        show((uint8_t)(R * k), (uint8_t)(G * k), (uint8_t)(B * k), 0);
        hold(20);
    }
    ESP_LOGI(TAG, "tube amber, holding 3 s");
    hold(3000);
    ESP_LOGI(TAG, "tube amber, cooling");
    for (int i = 75; i >= 0; i--) {
        float k = CAP * i / 75.0f;
        show((uint8_t)(R * k), (uint8_t)(G * k), (uint8_t)(B * k), 0);
        hold(20);
    }
}

static void channel_map()
{
    static const char *names[4] = {"byte 0 (sent as R)", "byte 1 (sent as G)",
                                   "byte 2 (sent as B)", "byte 3 (sent as W)"};
    for (int ch = 0; ch < 4; ch++) {
        uint8_t v[4] = {0, 0, 0, 0};
        v[ch] = TEST_LEVEL;
        ESP_LOGI(TAG, "%s at %u, what colour is it?", names[ch], TEST_LEVEL);
        show(v[0], v[1], v[2], v[3]);
        hold(2000);
    }
    ESP_LOGI(TAG, "all four at %u", TEST_LEVEL);
    show(TEST_LEVEL, TEST_LEVEL, TEST_LEVEL, TEST_LEVEL);
    hold(2000);
}

static void fades()
{
    for (int ch = 0; ch < 4; ch++) {
        ESP_LOGI(TAG, "fade byte %d up to %u and back", ch, MAX_LEVEL);
        // Steps of 2 every 20 ms, about 2.6 s per channel. Tick is 10 ms, so
        // anything under that rounds down to no delay at all.
        for (int step = 0; step <= 2 * MAX_LEVEL; step += 2) {
            int lvl = step <= MAX_LEVEL ? step : 2 * MAX_LEVEL - step;
            uint8_t v[4] = {0, 0, 0, 0};
            v[ch] = (uint8_t)lvl;
            show(v[0], v[1], v[2], v[3]);
            hold(20);
        }
    }
}

static void hue_turn()
{
    ESP_LOGI(TAG, "hue turn, RGB only");
    const int steps = 360;
    for (int i = 0; i < steps; i++) {
        float h = i * 6.0f / steps;             // 0..6 sectors
        float x = 1.0f - fabsf(fmodf(h, 2.0f) - 1.0f);
        float r = 0, g = 0, b = 0;
        switch ((int)h) {
            case 0: r = 1; g = x; break;
            case 1: r = x; g = 1; break;
            case 2: g = 1; b = x; break;
            case 3: g = x; b = 1; break;
            case 4: r = x; b = 1; break;
            default: r = 1; b = x; break;
        }
        show((uint8_t)(r * MAX_LEVEL), (uint8_t)(g * MAX_LEVEL), (uint8_t)(b * MAX_LEVEL), 0);
        hold(20);
    }
}

// What's on the LED now, as 0..255 per channel. fade_to() walks it to a new
// value so a level change shows as a short ramp.
static float s_cur[4] = {0, 0, 0, 0};

static void fade_to(float r, float g, float b, float w)
{
    const float target[4] = {r, g, b, w};
    float start[4];
    memcpy(start, s_cur, sizeof start);
    for (int i = 1; i <= 25; i++) {            // 25 x 20 ms = 0.5 s
        float t = i / 25.0f;
        for (int c = 0; c < 4; c++) s_cur[c] = start[c] + (target[c] - start[c]) * t;
        show((uint8_t)s_cur[0], (uint8_t)s_cur[1], (uint8_t)s_cur[2], (uint8_t)s_cur[3]);
        hold(20);
    }
}

enum class Mode { AMBER, WHITE };
static Mode s_mode = Mode::AMBER;
static int  s_pct  = 50;

static void apply()
{
    float k = s_pct / 100.0f;
    if (s_mode == Mode::AMBER) {
        ESP_LOGI(TAG, "amber %d %% -> R %d G %d B %d", s_pct,
                 (int)(255 * k), (int)(80 * k), (int)(5 * k));
        fade_to(255 * k, 80 * k, 5 * k, 0);
    } else {
        ESP_LOGI(TAG, "white %d %% -> W %d", s_pct, (int)(255 * k));
        fade_to(0, 0, 0, 255 * k);
    }
    if (s_pct > 50) ESP_LOGW(TAG, "over 50 %%, mind the heat");
}

static bool parse_pct(const char *p, int *out)
{
    char *end;
    long v = strtol(p, &end, 10);
    while (*end == ' ') end++;
    if (end == p || *end || v < 0 || v > 100) return false;
    *out = (int)v;
    return true;
}

static void run_test()
{
    tube_amber();
    channel_map();
    fades();
    hue_turn();
    for (int c = 0; c < 4; c++) s_cur[c] = 0;   // the test leaves it at the hue end, start the fade from dark
    show(0, 0, 0, 0);
    ESP_LOGI(TAG, "test done, back to the last setting");
    apply();
}

static void handle(char *line)
{
    while (*line == ' ') line++;
    int pct;
    if (!*line) return;
    if (!strcmp(line, "test"))                        run_test();
    else if (!strcmp(line, "off"))                    { s_pct = 0; apply(); }
    else if (line[0] == 'w' && parse_pct(line + 1, &pct)) { s_mode = Mode::WHITE; s_pct = pct; apply(); }
    else if (parse_pct(line, &pct))                   { s_mode = Mode::AMBER; s_pct = pct; apply(); }
    else ESP_LOGW(TAG, "didn't get '%s'. Try 30, w 20, test or off", line);
}

extern "C" void app_main(void)
{
    led_strip_config_t cfg = {};
    cfg.strip_gpio_num         = ACCENT_GPIO;
    cfg.max_leds               = 1;
    cfg.led_model              = ACCENT_MODEL;
    cfg.color_component_format = ACCENT_FORMAT;

    led_strip_rmt_config_t rmt = {};
    rmt.resolution_hz = 10 * 1000 * 1000;  // 10 MHz, same as the mood LEDs

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&cfg, &rmt, &s_strip));
    show(0, 0, 0, 0);

    // Console UART, so we can read what's typed. Logging keeps working on it.
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0));

    ESP_LOGI(TAG, "SM16714P on GPIO %d. Type 0-100, w <0-100>, test or off", ACCENT_GPIO);
    apply();

    char line[32];
    int  len = 0;
    while (true) {
        uint8_t ch;
        if (uart_read_bytes(UART_NUM_0, &ch, 1, portMAX_DELAY) != 1) continue;
        if (ch == '\r' || ch == '\n') {
            if (len) {
                printf("\n");
                line[len] = 0;
                len = 0;
                handle(line);
            }
        } else if ((ch == 8 || ch == 127) && len) {      // backspace
            len--;
            printf("\b \b");
        } else if (ch >= ' ' && len < (int)sizeof line - 1) {
            line[len++] = (char)ch;
            putchar(ch);                                  // echo, monitor doesn't
        }
        fflush(stdout);
    }
}
