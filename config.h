#pragma once

// ---- WiFi ----
// WiFi name and passwords live in secrets.h, which git ignores.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and enter your WiFi details."
#endif

// If the ESP32 can't join your WiFi within 20 s it starts its own access
// point (AP_SSID / AP_PASSWORD) and the UI is at http://192.168.4.1
#define AP_SSID         "Azur851A-Setup"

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

// ---- Status LED ----
// Onboard WS2812 RGB LED (GPIO21 on the ESP32-S3-Zero), 0 = off, 255 = max.
// Ignored on boards without an RGB LED.
#define LED_BRIGHTNESS  24

// ---- Safety ----
// Highest volume (0..96) the web UI may set. If the amp is turned above this
// level (from any source) the ESP32 pulls it back down. 96 = no limit.
#define VOLUME_LIMIT    96
