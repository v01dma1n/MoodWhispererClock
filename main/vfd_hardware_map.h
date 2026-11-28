// vfd_hardware_map.h — GPIO + host assignments for the Sony VFD wiring.
//
// Pin numbers are taken from the CN803 wiring table in the Sony VFD
// integration README (REMEMBER: Sony silkscreen labels on side A are
// MIRRORED — go by the electrical order).
//
// Change here if porting to a different ESP32 board or wiring choice.

#pragma once

#include "driver/spi_common.h"
#include "driver/i2c.h"

// Sony HT-CT550W CN803 <-> ESP32-WROOM wiring. Kept for reference /
// rollback even though WhispererApp now drives the LGL glass below —
// both displays are write-only 3-wire panels, so swapping the glass on
// the bench just means re-terminating these same three GPIOs.
constexpr int PT6315_GPIO_SCK  = 18;  // FL_CLK  — VSPI SCK
constexpr int PT6315_GPIO_MOSI = 23;  // FL_DATA — VSPI MOSI
constexpr int PT6315_GPIO_CS   =  5;  // FL_CS   — VSPI SS

// VSPI on the classic ESP32 = SPI3_HOST in IDF >= 4.4.
constexpr spi_host_device_t PT6315_SPI_HOST = SPI3_HOST;

// LGL Studio VFD (bit-banged, no SPI peripheral) — same three physical
// wires as the Sony panel above, re-mapped to the driver's CS/CLK/SDI
// naming rather than SPI's CS/SCK/MOSI naming.
constexpr int LGL_VFD_GPIO_CS       = 23;  // was PT6315 MOSI wire
constexpr int LGL_VFD_GPIO_CLK      =  5;  // was PT6315 CS wire
constexpr int LGL_VFD_GPIO_SDI      = 18;  // was PT6315 SCK wire
constexpr int LGL_VFD_NUM_DIGITS    = 16;

// Hold this GPIO low for 3 s to force AP mode at any time. -1 disables.
// GPIO 0 = the BOOT button on the ESP32-WROOM dev board (active-low,
// external 10 k pull-up). We add an internal pull-up as belt-and-suspenders.
constexpr int AP_TRIGGER_GPIO = 0;

// Built-in blue LED on the ESP32-WROOM dev board. Toggled on every WiFi /
// IP event so it flashes during connect, DHCP, and NTP activity. -1 disables.
constexpr int LED_GPIO = 2;

// I2C bus shared by VL53L0X and DS1307 (both on I2C_NUM_0 at 100 kHz).
constexpr int        SHARED_I2C_SDA  = 21;
constexpr int        SHARED_I2C_SCL  = 22;
constexpr i2c_port_t SHARED_I2C_PORT = I2C_NUM_0;

// VL53L0X Time-of-Flight sensor — aliases to the shared bus.
constexpr int        TOF_I2C_SDA  = SHARED_I2C_SDA;
constexpr int        TOF_I2C_SCL  = SHARED_I2C_SCL;
constexpr i2c_port_t TOF_I2C_PORT = SHARED_I2C_PORT;

// DS1307 RTC (HW-111 module) — same bus, address 0x68.
constexpr int        RTC_I2C_SDA  = SHARED_I2C_SDA;
constexpr int        RTC_I2C_SCL  = SHARED_I2C_SCL;
constexpr i2c_port_t RTC_I2C_PORT = SHARED_I2C_PORT;
constexpr uint8_t    RTC_I2C_ADDR = 0x68;

// Mood LEDs — two WS2812-compatible addressable LEDs on a single data wire.
constexpr int MOOD_LED_GPIO  = 4;
constexpr int MOOD_LED_COUNT = 2;

// Accent light — SM16714P RGBW board (one 3 W 4-in-1 LED) in the top light
// cover, shining down on the ESP32. Own data wire, WS2812 timing, bytes R,G,B,W.
// Follows the mood LEDs. Bench-tested on a spare ESP32 2026-11-27.
constexpr int ACCENT_LED_GPIO = 32;

// Distance change threshold (mm) that triggers a quote.
constexpr int DISTANCE_CHANGE_THRESHOLD_MM = 300;

// Minimum time (ms) between consecutive quote triggers.
constexpr int64_t QUOTE_COOLDOWN_MS = 30'000;
