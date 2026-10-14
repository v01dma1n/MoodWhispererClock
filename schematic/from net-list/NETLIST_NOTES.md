# Netlist notes

`MoodWhisperer2.net` is a hand-written KiCad netlist, not exported from a
drawn schematic. It is the best wiring record the project has. Use it and
`docs/HARDWARE.md`, ignore `MoodWhisperer.net` (older, no level shifter).

Changes on 2026-10-13 (original kept as `MoodWhisperer2.net.2026-05-01.orig`):

- Mood LED net renamed `LED_DIN_GPIO26` -> `LED_DIN_GPIO4` and moved from U1
  pin 10 to pad J3-13. Confirmed by the owner: the LEDs are on GPIO 4.
- U2 (VL53L0X) footprint changed to a 1x06 header, matching the real
  breakout (VIN, GND, SCL, SDA, GPIO1, XSHUT). GPIO1 is on no net.
- Added `pinfunction` names to U2, U3 and U4 nodes.
- Level shifter U4 is a common 12-pin 4-channel module. Confirmed by the
  owner: LV1 = GPIO21 (SDA), LV2 = GPIO22 (SCL). HV1/HV2 go to the DS1307.

Not in this netlist: LGL display connector (the glass replaced the Sony
panel; J1 here is still the Sony CN803), PIR, I2C pull-ups, ESP32 power
input (the ESP32 `EXT_5V` pad, J2-19, is on no net).

Second round, 2026-10-13:

- U1 footprint changed from `Package_DIP:DIP-40_W15.24mm` to
  `ESP32-DEVKITC-32D:MODULE_ESP32-DEVKITC-32D` (the owner measured about
  25 mm between the pin rows; DIP-40 W15.24 was wrong in width and pin
  count). That footprint comes from a project library that is not in this
  folder (the schematic references it).
- U1 pins renamed from 1..38 to the library's `J2-n` / `J3-n` pad names and
  given `pinfunction` names. Mapping: old `n` -> `J2-n` for n <= 19, else
  `J3-(39-n)`. All nine U1 nodes matched the symbol's GPIO names.
- `MoodWhisperer.kicad_pcb` in this folder still holds the old DIP-40
  U1 footprint and the old pin numbers. It is stale; update the PCB from the
  netlist before using it.

Third round, 2026-10-13: XSHUT (U2 pin 6) added to the +3V3 net. It floats
low on this breakout and holds the sensor in reset; tying it to 3.3 V made
the sensor answer at 0x29. The firmware never drives XSHUT.
