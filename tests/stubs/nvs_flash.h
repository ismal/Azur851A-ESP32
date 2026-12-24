#pragma once
#include "Preferences.h"
#define ESP_OK 0
inline int nvs_flash_deinit() { return ESP_OK; }
inline int nvs_flash_erase() { flash.data.clear(); return ESP_OK; }
