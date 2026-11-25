# MoodWhisperer — agent instructions (Claude, Gemini, Copilot, ...)

## Project
ESP-IDF firmware for an ESP32 NTP clock on a 16-character LGL Studio VFD
(it was a Sony HT-CT550W PT6315 panel until 2026-07-29), with mood-driven
quotes triggered by a presence sensor and two WS2812 "tube glow" LEDs.

Read these before changing code or wiring, in this order:
- `docs/ARCHITECTURE.md` — layers, tasks, FSM, trigger flow, where to change what.
- `docs/HARDWARE.md` — pin map, buses, power, condensed netlist, and the
  list of known discrepancies. It wins over README.md, which is stale
  (still describes the Sony panel and a GPIO 26 LED pin).
- `main/vfd_hardware_map.h` — the pins the firmware actually uses.

Work plan: `FINISH.md` (local-only, git-ignored, may be absent) holds the
next step, the to-do list that defines "done", and parked ideas under
"Later". New feature ideas go under Later unless needed to finish.

Netlist: `schematic/from net-list/MoodWhisperer2.net` (hand-written,
2026-05-01, Sony era, no LGL connector). Use `MoodWhisperer2`, not
`MoodWhisperer.net`. Don't derive wiring from it without checking
HARDWARE.md's discrepancy list first.

## Hardware
- ESP32-WROOM 38-pin dev board. Display: LGL VFD, 3-wire bit-bang on
  GPIO 23 (CS), 5 (CLK), 18 (SDI). I2C on 21/22 (DS1307 0x68, VL53L0X 0x29).
  Mood LEDs on GPIO 4. I2C goes through a 4-channel level shifter
  (LV1 = GPIO21, LV2 = GPIO22) to the 5 V DS1307; the VL53L0X sits on the
  3.3 V side.
- Presence sensor: VL53L0X ToF (I2C 0x29), restored 2026-10-13 after a brief
  PIR experiment. Its patch is outside the repo, see `docs/HARDWARE.md`.
- Serial port on the host: /dev/ttyUSB0 (adjust if different).
- Mechanical parts and the OpenSCAD ToF periscope are in `print3d/`.

## Build / flash / monitor loop

Always run from repo root. IDF is already sourced in the user's shell.

idf.py build
idf.py -p /dev/ttyUSB0 flash
timeout 45 idf.py -p /dev/ttyUSB0 monitor 2>&1 | tee /tmp/vfdw_monitor.log

`idf.py monitor` needs an interactive TTY. From an agent shell use the
capture script instead:

python tools/serial_capture.py /dev/ttyUSB0 45 /tmp/vfdw_monitor.log
python tools/serial_capture.py /dev/ttyUSB0 45 /tmp/vfdw_monitor.log --no-reset

The default form pulses EN (hard reset) and captures the boot. Use
--no-reset to eavesdrop on a boot already in progress — two resets
within 10 s are a double reset and force AP mode, so back-to-back
captures with reset will land you in the portal.

Then read `/tmp/vfdw_monitor.log` and look for:
- Compile errors — fix and rebuild.
- `Guru Meditation Error` — parse the `---` decoded backtrace lines, match
  against source files under `components/` and `main/`.
- `***ERROR*** A stack overflow in task <name>` — bump that task's stack
  where it's created (search the codebase for the task name).
- `abort()` / `assert failed` — look at the source line in the trace.

If the board doesn't boot cleanly or NVS seems corrupt:

idf.py -p /dev/ttyUSB0 erase-flash
idf.py -p /dev/ttyUSB0 flash

This wipes WiFi credentials — the device will come up in AP mode
(`mood-whisperer`, open) and need portal reconfiguration.

## Conventions
- Edit `sdkconfig.defaults`, never `sdkconfig` directly. After editing
  defaults, run `idf.py reconfigure` before the next build.
- The engine is in `components/esp32_ntp_clock/`. Display and RTC drivers
  (LGL adapter, PT6315, DS1307, ...) are in `components/esp32_ntp_clock_drivers/`.
  The raw LGL driver is `components/lgl_vfd_studio/` (plain directory). The
  application is in `main/`.
- `esp32_ntp_clock`, `esp32_ntp_clock_drivers` and `esp32_wifi` are git
  submodules. Edits inside them are committed in their own repos, then
  bumped here in a separate commit.
- Changing a pin means editing `main/vfd_hardware_map.h` and
  `docs/HARDWARE.md` in the same commit.
- Don't wire or lay out anything from the netlist alone. Check the
  discrepancy list in `docs/HARDWARE.md` and ask.
- Base class names (BaseConfig, BaseAccessPointManager, BaseNtpClockApp,
  IBaseClock, IDisplayDriver) are chosen to mirror ESP32NTPClock on
  Arduino. Preserve them when refactoring.
- Comments and logs match the existing casual, specific voice. No emoji,
  no marketing words, no "comprehensive solution" phrasing.

## Known issues / in flight
- README.md still says the mood LEDs are on GPIO 26. They are on GPIO 4.
- The LGL display connector, glass supply and ESP32 power wiring are not in
  the netlist. See `docs/HARDWARE.md`.
- Sony PT6315 only (dormant since the LGL swap): DIG1 top-row annunciator
  bit mapping is placeholder (marked TODO in sony_vfd_pt6315.cpp). Needs
  bench bit-walk if the Sony panel ever comes back.
- NTP timeout with no DS1307 fitted drops the FSM into AP_MODE even when
  WiFi is up (clock_fsm_manager.cpp, NTP_SYNC case). With a valid RTC the
  FSM now goes through NO_WIFI_NOTICE instead, so only bench boards without
  the RTC are hit. Consider RUNNING_NORMAL with unsynced time + background
  NTP retry.
- WiFiConnect() issues esp_wifi_connect() twice per attempt (STA_START
  handler + retry loop in components/esp32_wifi/src/wifi_connector.cpp).
  Harmless in testing but worth deduplicating.
- Home-network context (2026-07-14): the irhome RT-AC3200 refuses 802.11
  auth (status 1, Broadcom IE) to ALL new 2.4 GHz clients — suspected nvram
  exhaustion, masked by its nightly 4 AM reboot. Bench work uses the irlab
  AP (NETGEAR, 2.4 GHz only, AP mode on the main LAN). reason=202 against
  irhome is the router, not this firmware.

## Resolved (kept for crash-signature reference)
- Core 1 idle-task panic (PC=0, InstrFetchProhibited): PS.EXCM=1, A1/A3 in
  IPC task memory, backtrace in idle-task frames (red herring from stale
  Xtensa window-chain saves). Fixed by CONFIG_FREERTOS_IDLE_TASK_STACKSIZE=4096
  and CONFIG_ESP_IPC_TASK_STACK_SIZE=4096. Validated 2026-07-14 across many
  portal-save/STA-connect cycles.
- Portal saves silently persisted loglevel=ERROR and dropped brightness/mood
  inputs: form shuttle buffers were smaller than the MAX_PREF_STRING_LEN
  write that applyFormBody() performs; the overflow zeroed cJSON global_hooks
  and s_logLevelBuffer in .data. All str_pref buffers must be
  MAX_PREF_STRING_LEN bytes.
- Sticky AP mode (one failed boot forced AP forever): the double-reset flag
  now clears after a 10 s window or on entering AP mode, not only on
  RUNNING_NORMAL.

## Do not
- Don't propose speculative "maybe this helps" changes. Make one change
  per build cycle so we can attribute cause.
- Don't touch `.git/` or rewrite history.
- Don't run `idf.py fullclean` unless a build is genuinely broken —
  full rebuilds cost 2+ minutes.
