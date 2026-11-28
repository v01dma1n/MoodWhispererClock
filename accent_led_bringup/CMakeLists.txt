# accent_led_bringup: standalone bench test for the SM16714P RGBW board
# (one 4-in-1 RGBW LED, WS2812-style data) that's meant to light the circuits
# from the top of the case.
#
# Separate IDF project so the main app stays untouched. No WiFi, no NVS, just
# led_strip on GPIO 32.
#
# Wiring: GPIO 32 -> DQ, GND -> GND, +5V from the bench supply (not the
# ESP32's 3V3 pin). Share the ground with the ESP32.
#
# Build:
#   cd accent_led_bringup
#   idf.py set-target esp32
#   idf.py -p /dev/ttyUSB0 build flash monitor

cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(accent_led_bringup)
