#pragma once

// ---- WiFi ----
// Your WiFi network is chosen in the web UI and remembered in flash. Until then,
// and whenever that network can't be reached, the ESP32 runs its own access
// point with the UI at http://192.168.4.1
#define AP_SSID             "CA851A"
#define DEFAULT_AP_PASSWORD "cambridge-audio"   // 8-63 characters, can be changed in the web UI.
                                                // Also protects the WiFi settings and factory reset there.

// Optional: secrets.h (ignored by git) sets the password for over-the-air uploads.
// Without one, uploads over WiFi are switched off.
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD    ""
#endif

// Web UI at http://azur851a.local (mDNS) and network name for OTA uploads
#define HOSTNAME        "azur851a"

// ---- RS232 (via a MAX3232 level shifter, never wire RS232 straight to the ESP32) ----
#if CONFIG_IDF_TARGET_ESP32S3
// Waveshare ESP32-S3-Zero: pins "5" and "6" on the left edge.
// Avoid the board's TX/RX pins (GPIO43/44): the chip prints its boot log there.
#define AMP_RX_PIN      5               // ESP32 RX  <- MAX3232 R1OUT
#define AMP_TX_PIN      6               // ESP32 TX  -> MAX3232 T1IN
#else
// Classic ESP32 DevKit (GPIO6 is the flash chip there, so different pins).
#define AMP_RX_PIN      16
#define AMP_TX_PIN      17
#endif

// ---- Factory reset ----
// Holding the BOOT button this long while running does the same as "Factory
// reset" in the web UI, for when you can't get into the web UI any more.
#define RESET_BUTTON_PIN 0
#define RESET_HOLD_MS    10000

// ---- Status LED ----
// Onboard WS2812 RGB LED (GPIO21 on the ESP32-S3-Zero), 0 = off, 255 = max.
// Ignored on boards without an RGB LED.
#define LED_BRIGHTNESS  24

// ---- Safety ----
// Highest volume (0..96) this project may set. If the amp is turned above this
// level (from any source) the ESP32 pulls it back down. 96 = no limit.
// In dB, as shown by the amp and the page, it is this number minus 96: 60 is -36 dB.
// Use 40 until you have done the checklist "First use with your amp" in README.md.
#define VOLUME_LIMIT    60
