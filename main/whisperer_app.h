// whisperer_app.h — the MoodWhisperer application.
//
// Mirrors GustavClock's GustavClockApp in structure: one class that
// inherits BaseNtpClockApp, owns a DispDriverLglVfd and a DisplayManager,
// and supplies the IBaseClock implementations the engine wants.
//
// Additions over GustavClock:
//   * QuoteManager + MoodProvider — picks a mood-appropriate quote.
//   * VL53L0X distance sensor — triggers quotes on movement; maps
//     distance to mood (<1 m gloomy, >1 m upbeat).
//   * MoodLeds — two WS2812 LEDs that glow amber when a quote plays, plus
//     the RGBW accent board in the top light cover: 5 % amber, 100 % while
//     a whisper is coming up or scrolling.
//
// Display: was the Sony HT-CT550W PT6315 panel, now an LGL Studio VFD
// (brighter glass) wired to the same three GPIOs — see vfd_hardware_map.h.

#pragma once

#include "ESP32NTPClock.h"
#include "quote_manager.h"

#include "disp_driver_lgl_vfd.h"
#include "whisperer_preferences.h"
#include "whisperer_access_point_manager.h"
#include "vl53l0x_driver.h"
#include "ds1307_driver.h"
#include "mood_leds.h"

#include <atomic>
#include <memory>

class WhispererApp : public BaseNtpClockApp, public virtual IWeatherClock {
public:
    static WhispererApp& getInstance();

    ~WhispererApp() override;

    void setup() override;
    void loop()  override;
    void setupHardware() override;

    WhispererPreferences& getPrefs()      { return _appPrefs; }
    QuoteManager&         getQuoteManager() { return *_quotes; }
    MoodLeds&             getMoodLeds()   { return _moodLeds; }
    WeatherManager&       getWeather()    { return _weatherManager; }

    // --- IBaseClock --------------------------------------------------------
    const char* getAppName()  const override { return APP_HOST_NAME; }
    const char* getSsid()     const override { return _appPrefs.config.ssid; }
    const char* getPassword() const override { return _appPrefs.config.password; }
    const char* getTimezone() const override { return _appPrefs.config.time_zone; }

    IDisplayDriver& getDisplay() override { return _display; }
    DisplayManager& getClock()   override { return *_displayManager; }

    bool isOkToRunScenes() const override;
    bool hasRtcTime()     const override { return _rtcAvailable; }
    // Hourly, on the NTP resync task while WiFi is briefly up: the weather
    // fetch lives here (see loop() for why it can't poll on its own).
    void onConnectWindow() override;

    // --- IWeatherClock -----------------------------------------------------
    const char* getOwmApiKey() const override { return _appPrefs.config.owmApiKey; }
    const char* getOwmCity()   const override { return _appPrefs.config.owmCity; }
    void activateAccessPoint() override;
    void formatTime(char* txt, unsigned txt_size,
                    const char* format, time_t now) override;

    // Called from the distance-sensor task: reads sensor + processes result.
    void pollDistance();

private:
    WhispererApp();

    static constexpr const char* APP_HOST_NAME = "mood-whisperer";

    DispDriverLglVfd                 _display;
    std::unique_ptr<DisplayManager>  _displayManager;

    WhispererPreferences             _appPrefs;
    WhispererAccessPointManager      _apManagerConcrete;
    WeatherManager                   _weatherManager;

    std::unique_ptr<MoodProvider>    _moodProvider;
    std::unique_ptr<QuoteManager>    _quotes;

    Vl53l0xDriver                    _tof;
    Ds1307Driver                     _rtc;
    MoodLeds                         _moodLeds;
    bool                             _tofAvailable = false;
    bool                             _rtcPresent   = false;  // chip responded on I2C
    bool                             _rtcAvailable = false;  // chip had valid time at boot
    bool                             _rtcSynced    = false;  // NTP time written back to RTC

    // Classic quote trigger state.
    std::atomic<bool>    _inQuoteMode{false};
    std::atomic<bool>    _pendingQuote{false};
    bool                 _fadingOut            = false;
    int                  _lastStableDistanceMm = -1;
    std::atomic<int64_t> _lastQuoteTriggerMs{0};

    // Thermal Overload state.
    enum class ThermalPhase { NONE, WARN, OVERLOAD, VENTING, COOLDOWN };
    ThermalPhase _thermalPhase      = ThermalPhase::NONE;
    int64_t      _thermalPresenceMs = 0;
    int64_t      _thermalCooldownMs = 0;
    std::atomic<int> _thermalLastMm{2000};

    // Geiger Proximity Pulse state.
    bool  _geigerRunning    = false;  // true once breathing has started
    float _geigerFreqHz     = 0.2f;   // last frequency handed to MoodLeds

    // Presence state. Breathing start is shared with Geiger (_geigerRunning).
    bool    _presenceHere       = false;
    int     _presenceHits       = 0;    // consecutive in-range readings
    int64_t _presenceLastSeenMs = 0;
    int64_t _presenceArrivedMs  = 0;
    bool    _presenceQuoteDue   = false; // waiting for them to settle
    // In-range readings since arrival, averaged for the quote's mood. One
    // reading swings by a few hundred mm on a person sitting still.
    int     _presenceSumMm      = 0;
    int     _presenceSamples    = 0;
    int     _presenceMinMm      = 0;
    int     _presenceMaxMm      = 0;

    void refreshMoodProvider();
    void onDistanceReading(int mm);
    void onDistanceReadingThermal(int mm);
    void onDistanceReadingGeiger(int mm);
    void onGeigerNoTarget();
    void onDistanceReadingPresence(int mm);
    void triggerDistanceQuote(int distanceMm);
    static float moodFromDistance(int mm);

    int64_t _apTriggerHeldSinceUs = 0;
    bool    _bootWeatherDone      = false;   // first fetch, before WiFi drops
};
