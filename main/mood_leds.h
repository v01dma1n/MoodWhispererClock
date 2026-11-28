#pragma once
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <cstdint>

// Two WS2812 LEDs that simulate vacuum-tube warm glow.
// Fades in when a quote is triggered and fades out when it ends.
// Call update() at a steady rate (50 Hz from DisplayTask is fine).

class MoodLeds {
public:
    bool init(int gpio, int count);
    // Optional SM16714P RGBW accent board on its own pin. Doesn't follow the
    // tubes: sits at ACCENT_IDLE and goes to ACCENT_BOOST while a whisper is
    // coming or showing. Call after init(). False if it didn't come up; the
    // mood LEDs keep working either way.
    bool initAccent(int gpio);
    void setAccentBoost(bool on);   // cheap to call every loop, eases there in update()

    // Classic mode
    void triggerGlow();       // start fade-in
    void startFadeOut();      // start fade-out
    bool isIdle() const;      // true once fade-out reaches zero
    bool isFullyLit() const;  // true once fade-in completes

    // Thermal Overload mode
    void setWarn();           // immediate 30% warning glow (Phase A)
    void startOverload();     // begin ramp → throb sequence (Phase B)
    void clearImmediate();    // immediately off (cooldown / Geiger pop)
    bool isOverloading() const;  // true once throb is running

    // Geiger Proximity Pulse mode
    void startGeiger(float freqHz = 0.5f); // begin breathing at given frequency
    void setGeigerFrequency(float freqHz); // update frequency mid-breathe
    void setFull();                        // instant 100% (far-range quote)
    bool isGeigerBreathing() const;

    // Presence mode
    void warmUp();                      // ramp from wherever we are to full
    void coolToBreathing(float freqHz); // fade out like a cooling tube, then breathe

    void update();            // advance by one step — call at 50 Hz

private:
    led_strip_handle_t    _strip = nullptr;
    led_strip_handle_t    _accent = nullptr;
    float    _accentLevel  = 0.0f;
    float    _accentTarget = 0.0f;
    mutable SemaphoreHandle_t _mutex = nullptr;
    int      _count        = 0;
    float    _brightness   = 0.0f;
    uint32_t _throbTick    = 0;
    float    _geigerFreqHz = 0.5f;
    float    _geigerPhase  = 0.0f;  // radians
    float    _coolFrom     = 1.0f;  // brightness when cooling began

    enum class State {
        IDLE, FADE_IN, LIT, FADE_OUT,
        WARN, OVERLOAD_RAMP, OVERLOAD_THROB,
        GEIGER_BREATHE, COOLING, WARMING
    } _state = State::IDLE;

    static constexpr float FADE_IN_STEP      = 1.0f / 100.0f;  // 2 s at 50 Hz
    static constexpr float FADE_OUT_STEP     = 1.0f / 100.0f;  // 2 s at 50 Hz
    static constexpr float MAX_BRIGHTNESS    = 0.5f;
    static constexpr float WARN_BRIGHTNESS   = 0.3f;
    static constexpr float OVERLOAD_RAMP_STEP = 0.02f;         // ~1 s to THROB_MIN
    static constexpr float THROB_MIN         = 0.6f;
    static constexpr float THROB_MAX         = 1.0f;
    static constexpr float UPDATE_RATE_HZ    = 50.0f;
    static constexpr float COOL_DECAY        = 0.97f;          // per tick, ~3 s to dark
    static constexpr float COOL_DONE         = 0.01f;
    static constexpr float WARM_RATE         = 0.05f;          // per tick, ~1.5 s to full
    // Accent levels as a fraction of full scale. It's a 3 W LED with no
    // heatsink, so 100 % only for the length of a whisper.
    static constexpr float ACCENT_IDLE       = 0.05f;
    static constexpr float ACCENT_BOOST      = 1.0f;
    static constexpr float ACCENT_UP_STEP    = 1.0f / 50.0f;   // idle -> full in ~0.75 s
    static constexpr float ACCENT_DOWN_STEP  = 1.0f / 100.0f;  // full -> idle in ~1.5 s

    void applyBrightness();
    void applyAccent();
};
