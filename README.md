# MoodWhisperer

ESP-IDF firmware for an NTP clock on a 16-character LGL Studio VFD, with
a twist: when someone walks up, it whispers a mood-driven motivational or
demotivational quote between the time/date scenes. A VL53L0X distance
sensor does the noticing, two WS2812 LEDs give the glass a vacuum-tube
glow, and an RGBW light lights the circuits from above.

It started on a Sony HT-CT550W front panel (PT6315 controller) and moved
to the LGL glass on 2026-07-29. The Sony driver is still in the drivers
submodule but nothing uses it.

This is the IDF port of the architecture used by
[GustavClock](https://github.com/v01dma1n/GustavClock) (Arduino / MAX6921)
built on top of
[ESP32NTPClock2](https://github.com/v01dma1n/ESP32NTPClock2) and
[ESP32NTPClockDrivers2](https://github.com/v01dma1n/ESP32NTPClockDrivers2).
Class names, extension points, and file layout mirror the originals, so
switching between the Arduino and IDF variants should feel familiar.

---

## Hardware

`docs/HARDWARE.md` has the full pin map, the I2C/level-shifter wiring,
power, and the known gaps in the netlist. Short version:

| Part                 | Role                                                  |
|----------------------|-------------------------------------------------------|
| ESP32-WROOM          | MCU (38-pin dev board)                                |
| LGL Studio VFD       | 16-character 5x7 glass with an on-chip ASCII font     |
| VL53L0X              | Time-of-flight distance sensor (I2C 0x29, 3.3 V)      |
| DS1307 (HW-111)      | Battery-backed RTC (I2C 0x68, 5 V, via level shifter) |
| 2x WS2812 clone      | Tube-glow LEDs ("MoodLeds")                           |
| SM16714P RGBW board  | Accent light, one 3 W LED, in the top light cover     |
| 4-channel shifter    | I2C 3.3 V <-> 5 V for the DS1307                      |

| GPIO | Role                                                                |
|------|---------------------------------------------------------------------|
| 0    | BOOT button: hold 3 s to enter AP / config mode                     |
| 2    | Built-in blue LED: brief flash on every WiFi/IP event               |
| 4    | WS2812 data (2 LEDs, warm amber)                                    |
| 5    | LGL VFD CLK                                                         |
| 18   | LGL VFD SDI                                                         |
| 21   | I2C SDA (VL53L0X + DS1307, level shifter LV1)                       |
| 22   | I2C SCL (100 kHz, level shifter LV2)                                |
| 23   | LGL VFD CS                                                          |
| 32   | RGBW accent data (WS2812 timing, bytes R,G,B,W)                     |

The VFD link is bit-banged, no SPI peripheral: bytes go out LSB first,
data set up with CLK low and latched on the rising edge. The three VFD
wires are the ones the Sony panel used, so the netlist still calls them
`FL_CLK` and so on.

---

## Project layout

```
MoodWhispererClock/
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions/
│   └── partitions.csv
├── components/
│   ├── esp32_ntp_clock/            # git submodule → ESP32NTPClock2 (the "engine")
│   ├── esp32_ntp_clock_drivers/    # git submodule → ESP32NTPClockDrivers2 (DispDriverLglVfd, DS1307, ...)
│   ├── esp32_wifi/                 # git submodule → ESP32WiFi2
│   └── lgl_vfd_studio/             # raw LGL VFD driver (plain directory)
├── main/                           # the MoodWhisperer application
│   ├── main.cpp
│   ├── whisperer_app.{h,cpp}       # app class, scene playlist, trigger modes
│   ├── whisperer_preferences.{h,cpp}
│   ├── whisperer_access_point_manager.{h,cpp}
│   ├── mood_leds.{h,cpp}           # tube LEDs + RGBW accent
│   ├── quote_manager.{h,cpp}
│   ├── vl53l0x_driver.{h,cpp}
│   ├── vfd_hardware_map.h          # every pin the firmware uses
│   └── version.h
├── accent_led_bringup/             # standalone bench test for the RGBW board
├── docs/                           # ARCHITECTURE.md, HARDWARE.md
└── tools/serial_capture.py         # serial log capture without a TTY
```

---

## Architecture

### 1. Engine (`components/esp32_ntp_clock`)

Port of ESP32NTPClock2. Same class names, different backends:

| Arduino original             | IDF port                                            |
|------------------------------|-----------------------------------------------------|
| `Preferences`                | `nvs_flash` / `nvs_handle_t`                        |
| `ESPAsyncWebServer`          | `esp_http_server` + hand-rolled DNS hijack          |
| `SimpleFSM`                  | 5-state switch inside `ClockFsmManager`             |
| Arduino `SPI` + Arduino SPI  | `driver/spi_master`                                 |
| `HTTPClient`                 | `esp_http_client`                                   |
| `RTClib` (DS1307)            | `Ds1307Driver` in the drivers submodule             |
| `Serial.printf`              | `esp_log` macros behind a runtime level gate        |

Key interfaces, unchanged in shape from the Arduino project:

- `IBaseClock` — the contract an app fulfils (SSID, timezone, display, etc.)
- `IDisplayDriver` — one-frame-at-a-time hardware abstraction
- `IAnimation` — per-animation scratch buffer + `update()` / `isDone()`
- `BaseConfig` — generic credentials struct, designed to be subclassed
- `BasePreferences` — NVS-backed loader/saver; subclass to add fields
- `BaseAccessPointManager` — soft-AP + captive portal + form renderer;
  subclass and override `initializeFormFields()` to add rows
- `BaseNtpClockApp` — the "engine" an app inherits from

Everything else (animations, scene manager, FSM, boot manager, SNTP,
WiFi) is internal to the engine and used through those interfaces.

### 2. Drivers (`components/esp32_ntp_clock_drivers`)

MoodWhisperer uses two drivers from here:

- `DispDriverLglVfd` puts the raw `components/lgl_vfd_studio/` driver
  behind `IDisplayDriver`. The glass has an ASCII font ROM, so each cell's
  frame word is just the character; segment and dot calls degrade to that.
  The chip multiplexes on its own, so there's no multiplexing task on
  core 1, and `writeDisplay()` is a single RAM push.
- `Ds1307Driver` for the RTC. It seeds the system clock at boot when it
  holds a valid time, and NTP time is written back once per boot.

The PT6315 / Sony driver and its 16-segment font are still in the
submodule for other clocks and a possible rollback, but `WhispererApp`
doesn't build them.

### 3. Application (`main/`)

`WhispererApp` is a straight descendant of `BaseNtpClockApp`, one class
per concern just like GustavClock:

- `WhispererPreferences : BasePreferences` — adds display brightness,
  startup-anim toggle, and mood settings on top of `BaseConfig`.
- `WhispererAccessPointManager : BaseAccessPointManager` — adds the
  matching rows to the captive portal.
- `WhispererApp : BaseNtpClockApp` — owns the display driver, the
  display manager, the mood provider, the quote manager, the scene
  playlist, the VL53L0X distance sensor, the DS1307 RTC, and the
  MoodLeds instance. Houses the four quote-trigger mode state
  machines (Classic / Thermal / Geiger / Presence).
- `MoodLeds` — the two WS2812 tube LEDs, with states for fade-in/out
  (Classic), the thermal overload ramp and throb, sine-wave breathing
  (Geiger, Presence), and the tube-like warm-up and cool-down (Presence).
  It also drives the RGBW accent light, which ignores all of that: 5 %
  amber at rest, 100 % from the moment a quote is triggered until its
  scroll ends.

---

## Mood system

The user spec was "-1 = very bad, +1 = very good". That is implemented
as-written:

```cpp
class MoodProvider {
public:
    virtual ~MoodProvider() = default;
    virtual float currentMood() = 0;   // always in [-1.0, +1.0]
};
```

Two concrete sources ship in the engine:

- `RandomMoodProvider` — fresh random value on every call. Default for
  bringup when no real mood source exists yet.
- `FixedMoodProvider` — returns a user-chosen constant. Useful for
  demos, and as a manual override the captive portal exposes.

To wire a real mood source later (barometric pressure? cal entries?
button count? LLM call?), subclass `MoodProvider`, write `currentMood()`,
and hand it to `QuoteManager` in `WhispererApp::refreshMoodProvider()`.

`QuoteManager` keeps a table of `Quote{text, minMood, maxMood}` entries,
picks uniformly at random from those whose mood window overlaps the
current mood, and avoids repeating the last few picks. The default table
lives at the top of `quote_manager.cpp` — drop in your own quotes there,
or pass a custom table to the constructor from `WhispererApp`.

---

## Scene playlist

Defined in `whisperer_app.cpp::s_scenePlaylist`. Each entry:

| Field              | Meaning                                                    |
|--------------------|------------------------------------------------------------|
| `scene_name`       | label for logs                                             |
| `format_string`    | strftime() if it looks like one, else snprintf() template  |
| `animation_type`   | `STATIC_TEXT` / `SLOT_MACHINE` / `MATRIX` / `SCROLLING` / `SLIDER` / `SPLIT_FLAP` |
| `duration_ms`      | how long the scene stays up, reveal animation included     |
| `isLiveUpdate`     | re-render once per second (seconds ticker)                 |
| `anim_param_1/2`   | animation-specific timing in ms                            |
| `getDataValue()`   | returns a float that fills `%f` tokens                     |

The time is the point of the clock, so the playlist alternates a 10 s
time scene with one 4 s scene of something else (three date formats,
temperature, humidity). About 70 % of a lap shows the time, and you never
wait more than 4 s for it.

Quotes aren't in the playlist. The trigger modes below put a scrolling
animation straight on the display and pause the playlist until it ends.

---

## Quote trigger modes

The distance sensor and mood LEDs cooperate to trigger and frame quotes.
The active mode is selected in the captive portal ("Quote Trigger Mode")
and persisted to NVS. Classic is the default; Presence is what the clock
in its case runs.

---

### Classic

The original behaviour.

- Idle: LEDs are off.
- Trigger: any distance reading that deviates from the slow-drifting
  ambient baseline by ≥ `DISTANCE_CHANGE_THRESHOLD_MM` (default 300 mm)
  fires a quote.
- LED sequence: **fade in** (2 s) → quote scrolls once the LED is fully
  lit → **fade out** (2 s) → scenes resume once the LED is dark.
- 30-second cooldown between triggers (`QUOTE_COOLDOWN_MS`).

---

### Thermal Overload

Presence-based: sustained proximity builds up "heat" until the clock
vents.

**Phase A — Warning** (person enters < 1 m zone)
: LEDs snap to 30% and hold. No quote yet.

**Phase B — Overload** (3 s continuous presence inside 1 m)
: LEDs ramp from 30% up to a 60%–100% sine throb (~1.5 Hz).

**Phase C — Vent** (triggered automatically once throb starts)
: Quote scrolls (LEDs continue throbbing throughout). When the
scroll ends, LEDs cut off instantly, display brightness drops to 0,
and a 5-second cooldown begins. Cooldown ends only after **both**
the 5 s have elapsed **and** the person has backed beyond 1 m.

If the person backs away during Phase A or B, the mode resets to
idle without venting.

---

### Geiger Proximity Pulse

Proximity-reactive ambient lighting with continuous breathing.

**Always on while in `RUNNING_NORMAL`:**  
LEDs breathe with a sine-wave cycle. The frequency is driven by
deviation from an adaptive ambient baseline:

| Deviation from ambient | LED pulse rate |
|------------------------|----------------|
| 0 mm (no movement)     | ~0.2 Hz (5 s cycle — calm) |
| ~200 mm                | ~2.5 Hz (nervous) |
| ≥ 400 mm               | 5 Hz (rapid Geiger-counter tick) |

The ambient baseline is a slow exponential moving average
(`0.98 × old + 0.02 × new` at 10 Hz) that tracks environmental
background — desk ceiling, wall, chair — so the mode works
correctly in confined spaces without manual calibration.

**Quote trigger:**  
Same ≥ 300 mm delta / 30-second cooldown as Classic.

**LED during quote:**  
LEDs snap to 100% and hold for the full scroll duration, then
`startGeiger()` resumes breathing at the current distance-derived
frequency.

---

### Presence

For a view that's normally empty. No baseline: something is either in
range or it isn't.

- Idle: slow breathing (0.2 Hz) while nothing is within 60–800 mm.
  Under 60 mm is the cover in front of the sensor and doesn't count.
- Arrival: three readings in range (about 0.3 s) and the LEDs warm up
  to full over about 1.5 s.
- Quote: 0.8 s after arrival, so the person has stopped walking. The
  mood comes from the average distance over those 0.8 s (a single
  reading jumps a few hundred mm): 350 mm or closer is the gloomiest,
  700 mm or further the most upbeat. Measured at the desk, leaning in
  reads about 400 mm and the usual spot about 650 mm; beyond that the
  sensor behind the glass doesn't separate distances well. One quote per visit, at least 30 s apart;
  inside the 30 s an arrival only lights the LEDs.
- Leaving: 3 s with nothing in range and the LEDs cool like a filament,
  a quick drop with a long dim tail, going redder as they fade, then
  breathe again. If a quote is still scrolling they wait for it.
- The LEDs stay lit for the whole visit, not only during the quote. This
  is deliberate (decided 2026-11-29): it's the clock's way of saying it
  has seen you.

---

## Weather

MoodWhisperer can pull current temperature (°F) and relative
humidity from [OpenWeatherMap](https://openweathermap.org/) and
display them as scenes in the rotation.

Configure in the portal:

- **OpenWeatherMap API Key** — free account at openweathermap.org,
  "Current Weather Data" tier is sufficient.
- **OWM City** — city name as the OWM API expects it, e.g. `New York,US`
  or `Warsaw,PL`. Spaces are fine; the firmware URL-encodes them.

Once both fields are set, the firmware fetches weather once on the first
RUNNING\_NORMAL loop tick, while WiFi is still up, then once an hour in
the NTP resync window (WiFi is dropped in between). With the idle drop
turned off in the portal it polls every 15 minutes instead. Until the
first successful fetch the temperature and humidity scenes show `---`.

Scenes added to the playlist:

| Scene | Format   | Example   |
|-------|----------|-----------|
| Temp  | `%.1f F` | `72.3 F`  |
| Hum   | `%.0f PCT` | `65 PCT` |

The boot fetch runs on AppTask, which also redraws the seconds, but WiFi
is up then so it takes well under a second. The hourly fetch runs on the
NTP resync task and doesn't touch the display at all. Nothing is fetched
while WiFi is down: that used to sit ~14 s in DNS every 15 minutes, which
froze the seconds and blanked the weather until a reset (fixed 2026-11-29).
A failed fetch hides the weather scenes until the next good one, on
purpose: no data beats an old reading.

---

## Captive portal and timezone handling

**Answer to "can we calculate time zone automatically, or must it be in
setup?":** yes, but not purely — automatic detection needs working WiFi,
and we need the captive portal *before* WiFi. The split:

1. First boot / no credentials stored → AP mode → user enters SSID/password,
   optionally picks a timezone from the dropdown. Defaults to UTC.
2. After WiFi connects successfully, `ClockFsmManager` calls
   `geoFetchPosixTz()` if the stored timezone is blank.
   `ip-api.com/json/?fields=timezone` returns an IANA name ("America/New_York"),
   which gets mapped to one of the POSIX strings in `tz_data.cpp`.
3. The suggestion is logged but not silently persisted — the user is
   expected to confirm it in the portal before save.

Bottom line: **auto-detection is a nice-to-have fill-in, not a substitute
for the setup step.** The portal always has the final say.

The portal is open (no password), rendered in a dark monospace theme
from a single HTTP response (no CDN, no external JS/CSS) at
`http://192.168.4.1/`. Every DNS query on the AP network gets
redirected to the AP's own IP so iOS / Android / macOS / Windows all
pop the captive portal sheet automatically.

Trigger AP mode at any time by holding the BOOT button (GPIO 0) for
3 seconds. The GPIO and hold duration are set in `vfd_hardware_map.h`
(`AP_TRIGGER_GPIO`) and `ClockFsmManager::requestApMode()`.

---

## Build

Requirements: ESP-IDF ≥ 5.1.

The `components/esp32_ntp_clock`, `components/esp32_ntp_clock_drivers` and `components/esp32_wifi`
directories are git submodules. Initialise them after cloning:

```bash
git clone --recurse-submodules https://github.com/v01dma1n/MoodWhispererClock.git
# or, inside an existing clone:
git submodule update --init
```

Then build and flash:

```bash
. $IDF_PATH/export.sh
cd MoodWhispererClock
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

First boot: the board comes up in AP mode (no credentials stored).
Connect your phone to the open `mood-whisperer` network, the captive
portal opens, fill in WiFi + timezone, tap save.

---

## Outstanding work

- Mount the ToF sensor in the case and check triggering there: it should
  answer a person and stay quiet in an empty room.
- Thermal mode ignores out-of-range readings, so someone who leaves past
  the sensor's range isn't noticed as leaving.
- Glass supply voltage and the LGL connector aren't documented yet (see
  `docs/HARDWARE.md`).

Other nice-to-haves:

- A real `MoodProvider` wired to a live signal — barometric pressure
  trend from a BME280 is a natural fit; the interface is one method.
- An `IRtcDriver` interface in `BaseNtpClockApp` so the DS1307 init /
  NTP write-back boilerplate moves out of the app class.

---

## License

MIT (matches the upstream Arduino projects).
