# MoodWhisperer architecture

How the firmware is put together and why. Pins and wiring live in
[HARDWARE.md](HARDWARE.md). Build and flash steps live in `AGENTS.md`.

Drafted 2026-10-13 from the code at HEAD (ToF sensor; a brief PIR experiment
was reverted the same day).

## What it is

An ESP-IDF clock on an ESP32. It shows time, date, temperature and humidity
on a 16-character VFD, rotating through scenes with animations. When
someone moves in front of it, it plays a mood-matched quote while two LEDs
glow like tube filaments. It is the IDF port of the GustavClock design, so
class names and extension points deliberately mirror the Arduino originals.
Don't rename the base classes.

## Layers

```
main/                       the application (this repo)
  WhispererApp : BaseNtpClockApp, IWeatherClock
  WhispererPreferences, WhispererAccessPointManager
  QuoteManager + MoodProvider, MoodLeds, VL53L0X driver
        |
        v  REQUIRES
components/esp32_ntp_clock            engine (submodule, ESP32NTPClock2)
  BaseNtpClockApp, ClockFsmManager, DisplayManager, SceneManager,
  animations, SNTP + resync, weather, geo-TZ
        |                                  ^
        v  REQUIRES                        | REQUIRES (for IDisplayDriver)
components/esp32_wifi                 components/esp32_ntp_clock_drivers
  WiFi, NVS prefs, captive           (submodule) display + RTC drivers:
  portal (submodule, ESP32WiFi2)     LGL, PT6315, MAX6921, HT16K33,
                                     HCS12SS59T, DS1307
                                              |
                                              v
                                     components/lgl_vfd_studio
                                       raw LGL bit-bang driver, no engine
                                       dependency (plain directory,
                                       not a submodule)
```

Submodules (three): `esp32_ntp_clock`, `esp32_ntp_clock_drivers`,
`esp32_wifi`. A change inside one needs a commit in that repo and then a
"Bump submodules" commit here. `lgl_vfd_studio` is tracked directly in this
repo. `lgl_vfd_bringup/` is a separate minimal IDF project for the bare
glass.

Rule of thumb: apps subclass, they don't modify the engine. Anything the
engine can't do through a virtual method belongs in the engine repo, with the
base-class API kept stable.

## Key interfaces

| Interface | Header | Role |
|---|---|---|
| `IBaseClock` | `esp32_ntp_clock/include/i_base_clock.h` | What an app supplies: SSID, password, timezone, display, display manager, `isOkToRunScenes()`, `hasRtcTime()`, `formatTime()`, `onConnectWindow()`. |
| `IWeatherClock` | `i_weather_clock.h` | Adds OpenWeatherMap key and city, and `activateAccessPoint()`. |
| `IDisplayDriver` | `i_display_driver.h` | One frame buffer word per character cell. `needsContinuousUpdate()` says whether a refresh task is required. |
| `IAnimation` | `i_animation.h` | Per-animation scratch buffer, `update()`, `isDone()`. |
| `BaseConfig` / `BasePreferences` / `BaseAccessPointManager` | `esp32_wifi` | NVS-backed config and the captive-portal form. Subclass and extend, calling the base first. |
| `MoodProvider` | `main/quote_manager.h` | `currentMood()` returns -1.0 to +1.0. `RandomMoodProvider` and `FixedMoodProvider` exist. |

## Boot sequence

`main.cpp`: `app_main()` inits NVS (erasing on a version mismatch), netif and
the default event loop, then starts `AppTask` on core 0 and returns.

`AppTask`:

1. `WhispererApp::setup()` runs `BaseNtpClockApp::setup()`, which calls
   `setupHardware()`, builds the FSM and scene manager, then
   `refreshMoodProvider()`, an initial quote pick, and loads the scene
   playlist.
2. `setupHardware()` order matters:
   AP-trigger GPIO, WiFi activity LED, **DS1307 init**
   (sets the I2C bus speed, and seeds the system clock if the RTC has valid
   time), `MoodLeds.init`, `DisplayManager.begin`, brightness from prefs,
   greeting animation. The VL53L0X is initialised later, in `setup()` after
   the scene manager, including optional crosstalk calibration.
3. Starts `DisplayTask` and `MotionTask` on core 1, and `RefreshTask` only if
   the display driver says it needs one (the LGL driver does not).
4. Loops: `app.loop()` every 10 ms, task watermark dump every 30 s.

## Tasks

| Task | Core | Prio | Stack | Does |
|---|---|---|---|---|
| AppTask | 0 | 5 | 12288 | `setup()`, then `loop()`: FSM, scenes, AP-button check, boot weather fetch, RTC write-back, quote sequencing. Blocks on WiFi/NTP at boot. Hourly resync and weather run on their own task. |
| DisplayTask | 1 | 6 | 4096 | `DisplayManager::update()` and `MoodLeds::update()` at 50 Hz. Keeps the glass and LEDs alive while AppTask blocks. |
| DistanceTask | 1 | 4 | 4096 | `pollDistance()` (VL53L0X, about 10 Hz). |
| RefreshTask | 1 | 10 | 4096 | Only for multiplexed drivers (MAX6921). Not started now. |
| ntp_resync | any | low | 8192 | Engine task. Reconnects hourly, forces SNTP, calls `onConnectWindow()`, disconnects. |

Concurrency: `DisplayManager` owns a mutex. Application code calls
`setAnimation()` and never writes the driver directly. `MoodLeds` has its own
mutex. Quote hand-off between tasks uses `std::atomic` flags
(`_pendingQuote`, `_inQuoteMode`, `_lastQuoteTriggerMs`). A past review
(`code_review.md`) fixed data races here, so keep that discipline: motion
task sets flags, app task acts on them.

All animation and scene timing goes through `app_millis()`. There is no
`millis()`, `delay()` or `Arduino.h` anywhere.

## Clock lifecycle (ClockFsmManager)

```
STARTUP_ANIM -> WIFI_CONNECT -> NTP_SYNC -> RUNNING_NORMAL
                    |               |
                    v               +-> NO_WIFI_NOTICE (3 s) -> RUNNING_NORMAL
                 AP_MODE <----------+   (only if the RTC has valid time)
                                    +-> AP_MODE (NTP timeout, no RTC time)
```

- No stored SSID, or WiFi timeout: `AP_MODE`.
- `AP_MODE` blocks inside `activateAccessPoint()` and only leaves by reboot
  when the portal saves. `requestApMode()` forces it (BOOT button held 3 s).
- On entering `RUNNING_NORMAL`, if `wifiDisconnectIdle` is set (default), WiFi
  is dropped and `ntp_resync` takes over hourly reconnects. Anything else
  that needs the network goes in `IBaseClock::onConnectWindow()`.
- Scenes only run in `RUNNING_NORMAL` and not during a quote
  (`WhispererApp::isOkToRunScenes()`).

## Scenes and display

`SceneManager` walks `s_scenePlaylist` in `whisperer_app.cpp`. Each entry is
name, format string, animation type (`SLIDER`, `SPLIT_FLAP`, `MATRIX`,
`SLOT_MACHINE`, scrolling, static), duration, live-update flag, animation
timing params and a `getDataValue()` callback. `UNSET_VALUE` (-999) means "no
data yet" and renders `---`; that is how weather scenes wait for the first
fetch.

Format strings are 16 characters wide to match the glass. `%-H` (hour
without leading zero) is not supported by newlib's `strftime`, so
`WhispererApp::formatTime()` substitutes it itself.

`dots_with_previous` is false on every scene: it routes a '.' to a decimal
point overlay bit, which the LGL glass does not have.

Quote scene trick: the quote is not a playlist entry. `loop()` starts a
`ScrollingTextAnimation` over a static buffer (`s_quoteBuffer`, 48 chars)
and the playlist is paused while `_inQuoteMode` is set.

Display drivers are written against `IDisplayDriver`. The current glass is
`DispDriverLglVfd` (adapter) over `LglVfdStudio` (raw driver). Swapping the
glass means constructing a different driver in `WhispererApp` and nothing
else. The Sony PT6315 path is intact for rollback.

## Quote and mood system

One `QuoteManager` lives for the whole run (built in
`refreshMoodProvider()`), so its history survives between whispers.
`pickQuote(mood)` picks uniformly from quotes whose `(minMood, maxMood)`
window holds the mood, avoiding the last 10 picks; if a band is too small
for that, it still skips the line shown last. `pickQuote()` with no
argument uses `MoodProvider::currentMood()`. Mood bands: demotivational
below -0.33, neutral to +0.33, motivational above.

Where the mood comes from:
- `presence`: average distance over the 0.8 s settle window, 350 mm or
  closer -1, 700 mm or further +1 (fitted 2026-11-29; past ~650 mm the
  sensor behind the glass doesn't separate distances).
- `classic` / `geiger`: `moodFromDistance` (under 500 mm -1, over 1500 mm
  +1), which mostly reads gloomy given the 800 mm presence range.
- `thermal` and the boot pick: the mood source, a portal setting, `random`
  or `fixed` (slider).

## Trigger flow (classic mode)

1. `DistanceTask` sees a ToF reading at least 300 mm away from a slow
   baseline and calls `onDistanceReading()`.
2. Ignored if a quote is active or the 30 s cooldown has not elapsed.
3. `triggerDistanceQuote()` derives a mood from the distance, picks the quote into `s_quoteBuffer`, starts the LED
   fade-in (2 s) and sets `_pendingQuote`.
4. `AppTask::loop()` waits for `MoodLeds::isFullyLit()`, then starts the
   scroll and sets `_inQuoteMode`.
5. When the scroll ends, it starts the LED fade-out (2 s).
6. When the LEDs are dark, scenes resume and the cooldown clock starts.

Other trigger modes (selected in the portal, stored as `triggerMode`):

- `thermal`: presence inside 1 m for 3 s ramps the LEDs
  to a throb, then vents a quote, kills the LEDs and display for 5 s, and
  waits for the person to back off. States: `WARN`, `OVERLOAD`, `VENTING`,
  `COOLDOWN`.
- `geiger`: LEDs breathe continuously, frequency tracks
  deviation from an adaptive baseline, 0.2 Hz calm to 5 Hz at 400 mm of
  movement. Quote trigger same as classic.
- `presence`: no baseline, in range (60-800 mm) or not. LEDs warm up on
  arrival and stay lit for the whole visit (deliberate, 2026-11-29: it's
  feedback that the clock has seen you), cool to breathing 3 s after
  leaving. One quote per visit, mood from the average distance over the
  first 0.8 s.

`MoodLeds` states: `IDLE`, `FADE_IN`, `LIT`, `FADE_OUT`, `WARN`,
`OVERLOAD_RAMP`, `OVERLOAD_THROB`, `GEIGER_BREATHE`, advanced by `update()` at
50 Hz.

## Preferences and the portal

`WhispererConfig : BaseConfig` adds: `showStartupAnimation`,
`displayBrightness` (1 to 7), `moodSource`, `fixedMoodTimes100`, `owmApiKey`,
`owmCity`, `triggerMode`, `xtalkRate`, `xtalkCalibPending`. Stored in NVS by
`WhispererPreferences`. The portal rows come from
`WhispererAccessPointManager::initializeFormFields()`, which must call the
base first so WiFi/TZ/log-level stay at the top.

Gotcha, already bitten once: every string preference buffer used by the form
must be `MAX_PREF_STRING_LEN` bytes. `applyFormBody()` writes that many, and
smaller buffers corrupted `cJSON` globals and silenced logging after every
save.

Portal: open AP `mood-whisperer` at 192.168.4.1, every DNS query redirected
to the AP so phones pop the captive sheet. Dark monospace page, no external
assets. Meanwhile the glass repeats "SETUP MODE - JOIN WIFI mood-whisperer"
until a phone joins, then "OPEN 192.168.4.1 IN BROWSER" until the save
reboots (`apBannerStart()` in `esp32_ntp_clock`, called from
`activateAccessPoint()`).

## Weather

`WeatherManager::update()` is gated on `isOkToRunScenes()` and a 15-minute
interval (`FETCH_INTERVAL_MS`), and only called while WiFi is associated:
- from `AppTask::loop()` on the first RUNNING_NORMAL pass, before the FSM
  drops WiFi, and on every pass if `wifiDisconnectIdle` is off;
- from `WhispererApp::onConnectWindow()`, on the resync task, once an hour.

Until 2026-11-29 it polled from the loop regardless, so with WiFi down each
15-minute fetch sat ~14 s in DNS (seconds froze on the display) and the
failure blanked the weather scenes until a reset. Uses OpenWeatherMap,
temperature in Fahrenheit.

## Time

Priority: DS1307 seeds the system clock at boot if it has valid time, SNTP
corrects it once WiFi is up, and the corrected time is written back to the
DS1307 once per boot. Timezone is a POSIX string from the portal. If blank,
the FSM logs a geo-IP suggestion but does not persist it.

## Where to change what

| Want to | Edit |
|---|---|
| Add a scene | `s_scenePlaylist` in `main/whisperer_app.cpp` |
| Add quotes | table at the top of `main/quote_manager.cpp` |
| Add a real mood source | subclass `MoodProvider`, hand it over in `refreshMoodProvider()` |
| Add a portal field | `WhispererConfig`, `getPreferences`/`putPreferences`, `initializeFormFields()`, and the buffer size rule above |
| Change a pin | `main/vfd_hardware_map.h`, then update `docs/HARDWARE.md` |
| Swap the display glass | construct a different `IDisplayDriver` in `WhispererApp` |
| New animation | engine repo, `components/esp32_ntp_clock` (implements `IAnimation`) |

## Open design questions

- A PIR experiment was tried and reverted (patch saved outside the repo,
  see HARDWARE.md). A PIR can't drive thermal/geiger, which is why.
- The quote-scene buffer hack could become a first-class custom-text scene
  type in the engine.
- An `IRtcDriver` interface in the engine would move the DS1307 boilerplate
  out of `WhispererApp`.
- `getTimezone` auto-detect is logged but never persisted.
