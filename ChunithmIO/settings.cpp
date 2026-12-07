#include "settings.h"

#include <EEPROM.h>

Settings settings = {DEFAULT_INPUT_MODE, DEFAULT_LED_MODE, DEFAULT_BG_MODE};

void settingsLoad() {
  uint8_t v;

  v = EEPROM.read(EE_ADDR_INPUT_MODE);
  settings.input_mode = (v < INPUT_MODE_COUNT) ? v : DEFAULT_INPUT_MODE;

  v = EEPROM.read(EE_ADDR_LED_MODE);
  settings.led_mode = (v < LED_MODE_COUNT) ? v : DEFAULT_LED_MODE;

  v = EEPROM.read(EE_ADDR_BG_MODE);
  settings.bg_mode = (v < BG_MODE_COUNT) ? v : DEFAULT_BG_MODE;
}

void settingsSave() {
  // EEPROM.update() reads first and writes only on a difference.
  EEPROM.update(EE_ADDR_INPUT_MODE, settings.input_mode);
  EEPROM.update(EE_ADDR_LED_MODE, settings.led_mode);
  EEPROM.update(EE_ADDR_BG_MODE, settings.bg_mode);
}

void settingsResetToDefaults() {
  settings.input_mode = DEFAULT_INPUT_MODE;
  settings.led_mode = DEFAULT_LED_MODE;
  settings.bg_mode = DEFAULT_BG_MODE;
}
