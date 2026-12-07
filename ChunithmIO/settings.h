// Persistent settings in EEPROM.
#pragma once

#include <Arduino.h>

enum InputMode : uint8_t {
  INPUT_IO4 = 0,
  INPUT_F13 = 1,  // keyboard F13-F18
  INPUT_AF = 2,   // keyboard a-f
  INPUT_MODE_COUNT
};

// EEPROM addresses. 1 and 2 are the same as in maryushi3's firmware, so the
// LED preset survives the update.
#define EE_ADDR_BG_MODE 1
#define EE_ADDR_LED_MODE 2
#define EE_ADDR_INPUT_MODE 3

#define LED_MODE_COUNT 8
#define BG_MODE_COUNT 3

#define DEFAULT_INPUT_MODE INPUT_F13
#define DEFAULT_LED_MODE 0
#define DEFAULT_BG_MODE 1

struct Settings {
  uint8_t input_mode;
  uint8_t led_mode;
  uint8_t bg_mode;
};

extern Settings settings;

// Reads EEPROM and replaces out-of-range values (0xFF on a new chip) with the
// defaults. Does not write.
void settingsLoad();
// Writes only the bytes that differ from EEPROM.
void settingsSave();
void settingsResetToDefaults();
