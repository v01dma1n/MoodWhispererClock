# MoodWhisperer hardware reference

Single source of truth for pins, buses and wiring. When this disagrees with
the README, this file wins. When this disagrees with the code, the code
(`main/vfd_hardware_map.h`) is what the firmware actually does, so fix
whichever is wrong and say so in the commit.

Drafted 2026-10-13 from `main/vfd_hardware_map.h`, `main/whisperer_app.cpp`
(HEAD, after the PIR experiment was reverted) and the hand-written KiCad
netlists in `schematic/from net-list/`. Items marked **VERIFY** could not be
confirmed from code or netlist and need a look at the real board.

## Status of the sources

| Source | Date | Trust |
|---|---|---|
| `main/vfd_hardware_map.h` | 2026-07-29 (HEAD) | What the firmware does. |
| `schematic/from net-list/MoodWhisperer2.net` | 2026-05-01, edited 2026-10-13 | Hand-written ("Manual_Netlist"), not exported from a drawn schematic. Predates the LGL glass and the PIR. Has the level shifter. LED net fixed to GPIO 4 and pin names added on 2026-10-13. See `NETLIST_NOTES.md` next to it. |
| `schematic/from net-list/MoodWhisperer.net` | 2026-05-01 | Older than `...2.net` (no level shifter). Ignore. |
| `README.md` hardware tables | 2026-11-28 | Short version of this file, rewritten for the LGL glass. Was Sony-era with WS2812 on GPIO 26 until then. |
| `schematic/from net-list/MoodWhisperer/` | 2026-05-01 | Unfinished KiCad schematic. Parts placed (ESP32, 6-pin VL53L0X breakout, TXB0304 translator, 2 NeoPixels) but only VL53L0X VIN to 3.3 V and GND wired. Agrees with the netlist where it says anything. |

## Known discrepancies

1. ~~WS2812 data pin.~~ Resolved 2026-10-13: the owner confirmed GPIO 4.
   Netlist fixed. README corrected 2026-11-28.
2. **Display connector.** Netlist J1 is `VFD_CN803`, the Sony connector. The
   glass is now the LGL Studio VFD on the same three GPIOs. No netlist exists
   for the LGL connector. **VERIFY** its pinout and power wiring.
3. ~~ToF vs PIR.~~ Resolved 2026-10-13: the app is back on the VL53L0X (HEAD).
   The PIR experiment is saved outside the repo as
   `~/projects_data/MoodWhispererClock/pir-experiment-2026-10-13.patch`.
4. **ESP32 power.** The netlist ties the ESP32's 3V3 pin to the +3V3 rail and
   has no connection to the dev board's 5 V pin (`EXT_5V`, pad J2-19). Either the board is
   powered by its USB connector, or the netlist is missing a wire. **VERIFY**.
5. **WS2812 data level.** Data goes straight from a 3.3 V GPIO to the first
   LED running at 5 V, with no shifter. A WS2812B wants about 3.5 V for a
   high at 5 V supply. It usually works but is out of spec. Only matters if
   the LEDs flicker.

## MCU

ESP32-WROOM dev board, 38-pin (HiLetgo style). Netlist footprint: U1,
`ESP32_DevKitC_38pin`. IDF target `esp32`, 4 MB flash, one 2 MB factory app
partition (`partitions/partitions.csv`).

Strapping pins in use: GPIO 0 (BOOT button), GPIO 2 (onboard LED),
GPIO 5 (LGL clock line). Don't hold these in odd states at reset.

## Pin map (what the firmware does)

| GPIO | Signal | Dir | Used by | Notes |
|---|---|---|---|---|
| 0 | BOOT button | in | `AP_TRIGGER_GPIO` | Active low, external 10 k pull-up plus internal. Hold 3 s for AP/config mode. |
| 2 | Onboard blue LED | out | `LED_GPIO` | 80 ms flash on every WiFi/IP event. |
| 4 | WS2812 data | out | `MOOD_LED_GPIO`, 2 LEDs | Confirmed GPIO 4. Netlist U1 pad J3-13. |
| 5 | LGL VFD CLK | out | `LGL_VFD_GPIO_CLK` | Was Sony FL_CS wire. Bit-banged. |
| 18 | LGL VFD SDI | out | `LGL_VFD_GPIO_SDI` | Was Sony FL_CLK wire. Bit-banged. |
| 21 | I2C SDA | i/o | `SHARED_I2C_SDA` | Level shifter LV1. I2C_NUM_0, 100 kHz. DS1307 and VL53L0X. |
| 22 | I2C SCL | out | `SHARED_I2C_SCL` | Level shifter LV2. Same bus. |
| 23 | LGL VFD CS | out | `LGL_VFD_GPIO_CS` | Was Sony FL_DATA wire. |
| 32 | RGBW accent data | out | `ACCENT_LED_GPIO`, 1 SM16714P | Added 2026-11-28. Own wire to the top light cover, 3.3 V data direct. Not in the netlist. |

Free and untouched by the firmware: everything else, including GPIO 26.

## Display: LGL Studio VFD

- 16-character 5x7 alphanumeric glass with an on-chip ASCII font ROM
  (`LGL_VFD_NUM_DIGITS = 16`). Write-only, no readback.
- 3-wire bit-banged link: CS, CLK, SDI. Bytes go out LSB first, data set up
  with CLK low and latched on the rising edge (SPI mode 0 timing, but no SPI
  peripheral is used).
- Commands: `0xE0 n-1` digit count, `0xE4 v` brightness, `0x20+pos` write,
  `0xE8` latch. Source: `components/lgl_vfd_studio/include/lgl_vfd_studio.h`.
- The three GPIOs are the same physical wires the Sony panel used, so the
  netlist names (`FL_CLK_GPIO18` and so on) are the Sony names. On the LGL
  glass the wire on GPIO 18 is SDI, on GPIO 5 is CLK, on GPIO 23 is CS.
- Glass supply voltage, filament and logic supply: not recorded anywhere in
  the repo. **VERIFY** and write it here.

### Old Sony HT-CT550W panel (kept for rollback)

Connector CN803. Silkscreen on side A is mirrored, so go by electrical order.

| CN803 pin | Signal | ESP32 |
|---|---|---|
| 1 | E3.3V | 3V3 |
| 3 | DGND | GND |
| 4 | FL_CLK | GPIO 18 |
| 5 | FL_CS | GPIO 5 |
| 6 | FL_DATA | GPIO 23 |
| 10 | SW4V | 4 to 5 V supply |
| 11 | DGND_FL | GND |

PT6315 SPI settings: VSPI (SPI3_HOST), 1 MHz, mode 0, LSB-first framing done
in the driver. The driver and font are still in
`components/esp32_ntp_clock_drivers/`, but `WhispererApp` doesn't construct
them anymore.

## I2C bus and level shifter

One bus, `I2C_NUM_0`, SDA 21, SCL 22, 100 kHz (the DS1307 caps it there).
Init order matters: the DS1307 init sets the bus speed, and the VL53L0X init
comes after it. The VL53L0X driver also enables the ESP32's internal
pull-ups on both lines.

```
              3.3 V side                       5 V side
ESP32 GPIO21 --+-- VL53L0X SDA        LV1 <-> HV1 -- DS1307 SDA
ESP32 GPIO22 --+-- VL53L0X SCL        LV2 <-> HV2 -- DS1307 SCL
                      +3V3 -- LV            HV -- +5 V
                      GND  -- GND           GND -- GND
```

Level shifter U4 is a common 12-pin 4-channel module (LV1 LV2 LV GND LV3 LV4
on one edge, HV4 HV3 GND HV HV2 HV1 on the other). Channels 3 and 4 are
unused. Confirmed by the owner: **LV1 = GPIO 21 (SDA), LV2 = GPIO 22 (SCL)**.

| U4 pin | Function | Net |
|---|---|---|
| 1 | LV1 | I2C_SDA_3V3_GPIO21 (ESP32 pad J3-6 = IO21, VL53L0X SDA) |
| 2 | LV2 | I2C_SCL_3V3_GPIO22 (ESP32 pad J3-3 = IO22, VL53L0X SCL) |
| 3 | LV | +3V3 |
| 4, 9 | GND | GND |
| 10 | HV | +5V |
| 11 | HV2 | I2C_SCL_5V (DS1307 SCL) |
| 12 | HV1 | I2C_SDA_5V (DS1307 SDA) |

| Device | Addr | Module | Supply | Side |
|---|---|---|---|---|
| DS1307 RTC | 0x68 | HW-111 | 5 V | 5 V (HV) side, through the shifter. Battery-backed. Seeds the system clock at boot if it has valid time. NTP time is written back once per boot. |
| VL53L0X ToF | 0x29 | 6-pin breakout | 3.3 V | 3.3 V (LV) side, straight on the ESP32 lines. |

I2C pull-ups are not in the netlist. The ESP32 internal ones are enabled by
the VL53L0X driver, and the breakouts probably carry their own. The shifter
module usually has its own as well. **VERIFY** if the bus is flaky with
everything attached.

## Sensors

### ToF wiring (to restore)

The breakout has six pins: VIN, GND, SCL, SDA, GPIO1, XSHUT (all six are
soldered on the real board). As designed, with the sensor cable colours
(watch out, brown is ground and black is SCL):

| Breakout pin | Wire | Goes to | Notes |
|---|---|---|---|
| VIN | red | +3V3 | Powered from 3.3 V, not 5 V. Same rail as the level shifter LV pin. |
| GND | brown | GND | |
| SCL | black | GPIO 22 (and level shifter LV2) | Direct, no series part. |
| SDA | white | GPIO 21 (and level shifter LV1) | Direct, no series part. |
| GPIO1 | | not connected | Interrupt output, unused. |
| XSHUT | none | **+3V3** | Must be tied high. Measured low when left floating on this breakout (no pull-up), which holds the sensor in reset and it never ACKs at 0x29. Confirmed 2026-10-13: tied to 3.3 V, sensor came up. The firmware never toggles it. |

The four-wire cable (red, brown, black, white) will end in a 4-pin male
plug that goes into a 6-pin socket on the board. Pin order is the same as on the
breakout: 1 VIN (red), 2 GND (brown), 3 SCL (black), 4 SDA (white).
Position 5 (GPIO1, unused) is used to key the plug so it only fits one way.

The ESP32 and the shifter's LV side share the sensor's two I2C nets, so the
shifter does nothing for the ToF. It exists for the DS1307.

Evidence: bench test 2026-10-13. With XSHUT floating the bus scan showed only
the DS1307 side (0x50, 0x58, 0x68) and nothing at 0x29. With XSHUT tied to
3.3 V the sensor initialised and ranged. The netlist and the unfinished KiCad
schematic both left XSHUT open, so they are wrong on this point and the
netlist has been fixed. The tie is made out at the sensor end, so XSHUT has
no wire of its own in the cable. **VERIFY** it is soldered, not a jumper.

Firmware:

- Address 0x29. Init order after the DS1307. Continuous ranging, polled about
  10 Hz.
- A distance change of 300 mm (`DISTANCE_CHANGE_THRESHOLD_MM`) from a slow
  baseline triggers a quote, with a 30 s cooldown (`QUOTE_COOLDOWN_MS`).
- Trigger mode `presence` ignores that baseline: anything at 60 to 800 mm for
  three readings lights the LEDs, then after 1.5 s quotes using the distance at
  that point (30 s between quotes). 3 s with nothing there cools the LEDs back
  to slow breathing.
- Glass crosstalk compensation: a portal toggle triggers a 50-sample
  calibration on the next normal boot and stores the rate in NVS (`xtalkRate`,
  Q9.7 MCPS). The sensor sits behind cover glass, hence the compensation.
- `xtalkRate` is a **per-SPAD** rate (3.13 MCPS, the register's own format),
  per ST's `perform_xtalk_calibration`. Before 2026-11-25 the firmware wrote
  the total rate, which overcorrected and broke ranging; rerun the
  calibration rather than reusing an old number. Calibrate with the plate
  mounted and nothing in front. Without it, the plate's own return (about
  1.7 MCPS at 20-35 mm) pulled readings short and they stalled near 430 mm.
  Calibrated with the fix, through the plate: readings ok to about 1 m, out of
  range past that (bench, 2026-11-25).
- Mechanical: sits behind a porcelain keyhole cover plate at the end of a
  printed pipe ("periscope"). The sensor window is not on the line through
  the mounting holes. Measured about 2.3 mm to the side on the real board
  (the STEP model says 1.56 mm). Mount source:
  `print3d/ToF Mount/tof_periscope.scad`.

### SR602 PIR (tried and dropped)

A PIR on GPIO 34 replaced the ToF briefly in October 2026 (digital OUT,
active high, 10 s warm-up, classic trigger only because it gives no
distance). Reverted. The patch is in
`~/projects_data/MoodWhispererClock/pir-experiment-2026-10-13.patch` if it
is ever wanted again. GPIO 34 is free.

## Mood LEDs

Two WS2812B-compatible LEDs in series on one data wire (`LED_DIN`, then
`LED_DOUT` from D1 to D2). Driven through the IDF `led_strip` component.
Software cap `MAX_BRIGHTNESS = 0.5`. Powered from +5 V. Warm amber, imitating
a tube glow.

### Accent light

SM16714P RGBW breakout (35 x 25 mm, one 3 W 4-in-1 LED) on GPIO 32, mounted
LED-down in the top light cover (`print3d/Light Cover/`) to light the ESP32.
WS2812 timing, bytes R, G, B, W, 3.3 V data straight from the GPIO works
(bench test in `accent_led_bringup/`). `MoodLeds` drives it in the tubes'
amber, white die off, but not on their brightness curve: `ACCENT_IDLE` 5 %
of full scale all the time, `ACCENT_BOOST` 100 % from the moment a whisper is
triggered until its scroll ends. It has no heatsink, so 100 % is only meant
for those few seconds. Not in the netlist yet.

## Power

Netlist J2 `5V_Power_In`: pin 1 +5 V, pin 2 GND. The +5 V net feeds:

- J1 pin 10 (Sony `SW4V`, the glass supply in the Sony days)
- DS1307 VCC (U3 pin 1)
- level shifter HV (U4 pin 10)
- both WS2812 VDD pins

The 3V3 rail comes from the ESP32 dev board's regulator (see discrepancy 4)
and feeds the level shifter LV side, the VL53L0X and Sony `E3.3V`.

Grounds are common everywhere.

## Netlist, condensed

From `MoodWhisperer2.net` (2026-05-01, edited 2026-10-13). U1 now uses the
`ESP32-DEVKITC-32D:MODULE_ESP32-DEVKITC-32D` footprint, the same one the KiCad
schematic uses (pad rows about 25 mm apart; the old `DIP-40_W15.24mm` was too
narrow and had the wrong pin count). Its pads are named `J2-1..19` (left
header, top to bottom) and `J3-1..19` (right header, top to bottom), not 1 to
38. The old DIP-style number `n` maps to `J2-n` for n up to 19 and `J3-(39-n)`
above that. Every U1 pin's GPIO name was checked against the symbol, and all
nine matched.

| Net | Nodes |
|---|---|
| +3V3 | U1.J2-1 (3V3), J1.1, U2.1, U2.6 (XSHUT), U4.3 |
| GND | U1.J2-14 (GND), U1.J3-1 (GND), J1.3, J1.11, U2.2, U3.2, U4.4, U4.9, D1.3, D2.3, J2.2 |
| +5V | J1.10, U3.1, U4.10, D1.1, D2.1, J2.1 |
| FL_CLK_GPIO18 | U1.J3-9 (IO18), J1.4 |
| FL_CS_GPIO5 | U1.J3-10 (IO5), J1.5 |
| FL_DATA_GPIO23 | U1.J3-2 (IO23), J1.6 |
| I2C_SDA_3V3_GPIO21 | U1.J3-6 (IO21), U2.4, U4.1 |
| I2C_SCL_3V3_GPIO22 | U1.J3-3 (IO22), U2.3, U4.2 |
| I2C_SDA_5V | U4.12, U3.4 |
| I2C_SCL_5V | U4.11, U3.3 |
| LED_DIN_GPIO4 | U1.J3-13 (IO4), D1.4 |
| LED_DOUT | D1.2, D2.4 |

Parts: U1 ESP32 DevKitC 38-pin, J1 VFD connector (Sony CN803, 11 pins),
U2 VL53L0X breakout (6-pin; XSHUT on +3V3, GPIO1 on no net), U3 DS1307 breakout, U4 4-channel level shifter,
D1/D2 WS2812B, J2 5 V in.

Not in the netlist: the LGL connector, decoupling, I2C pull-ups,
anything for powering the ESP32. The KiCad project in
`schematic/from net-list/MoodWhisperer/` has an autosaved schematic with the
ESP32, VL53L0X, level shifter, two NeoPixels and I2C labels, but no
completed sheet.

## Mechanical parts (print3d/)

| Part | Where |
|---|---|
| Pipe system: mount, bend, raiser, bend, holder | `print3d/*V29*`, `print3d/ToF Mount/tof_periscope.scad` |
| Ø15 pipe, Ø12 socket, Ø11.76 spigot, 10 mm deep, Ø5 wire bore | `tof_periscope.scad` header |
| LGL display mount plate and spacer | `print3d/*LGL*V32*` |
| Top light cover, original (V36, one 5 mm LED) | `print3d/*Top Ligth Cover*` |
| Top light cover for the RGBW board: V36 outside, 4 mm deeper toward the glass, no wire notch (wires go to the back) | `print3d/Light Cover/rgb_light_cover.scad` |
| Keyhole cover plate scan (24 x 41.1 mm, holes 29 mm apart) | `print3d/Keyhole Plates - Scan.*` |
