// Main logic: input modes, menus, LED source selection.
#include "app.h"

#include <avr/pgmspace.h>
#include <avr/wdt.h>

#include "config.h"
#include "game_leds.h"
#include "inputs.h"
#include "leds.h"
#include "settings.h"
#include "usb_devices.h"

namespace {

// USB strings (PROGMEM, served by UsbIdentity)
const char kIo4Manufacturer[] PROGMEM = IO4_MANUFACTURER;
const char kIo4Product[] PROGMEM = IO4_PRODUCT;
const char kIo4Serial[] PROGMEM = IO4_SERIAL;
const char kKbManufacturer[] PROGMEM = KB_MANUFACTURER;
const char kKbProduct[] PROGMEM = KB_PRODUCT;
const char kKbSerial[] PROGMEM = KB_SERIAL;

// The input mode the USB device was built with at power-on. A change needs a
// reset, so this never changes while running.
uint8_t activeInputMode = DEFAULT_INPUT_MODE;

// ---------------------------------------------------------------------------
// Keys and IO4 bits
// ---------------------------------------------------------------------------

// HID usages per beam index 0..5
const uint8_t kF13Keys[BEAM_COUNT] = {0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D};  // F13-F18
const uint8_t kAfKeys[BEAM_COUNT] = {0x04, 0x05, 0x06, 0x07, 0x08, 0x09};   // a-f
const uint8_t kKeyTest = 0x3A;     // F1  (segatools [io3] test=0x70)
const uint8_t kKeyService = 0x3B;  // F2  (service=0x71)
const uint8_t kKeyCoin = 0x3C;     // F3  (coin=0x72)

// IO4 bits per beam index (segatools chusanhook, chuniio API >= 0x0101).
// A set bit means the beam is CLEAR.
struct Io4BeamBit {
  uint8_t word;  // buttons[0] = left tower, buttons[1] = right tower
  uint16_t mask;
};
const Io4BeamBit kIo4Beams[BEAM_COUNT] = {
    {0, 1 << 13}, {1, 1 << 13}, {0, 1 << 12}, {1, 1 << 12}, {0, 1 << 11}, {1, 1 << 11},
};
const uint16_t kIo4Test = 1 << 9;
const uint16_t kIo4Service = 1 << 6;

uint8_t coinCount = 0;

// Hand effect on top of game LEDs (runtime setting, see config.h).
bool gameHandOverlay = GAME_HAND_OVERLAY_DEFAULT;

void sendGameInput(const Inputs &in, uint8_t beams) {
  if (activeInputMode == INPUT_IO4) {
    io4Hid.poll();
    if (io4Hid.takeCoinClear()) coinCount = 0;
    if (!io4Hid.ready()) return;
    Io4InputReport r;
    memset(&r, 0, sizeof(r));
    r.report_id = 0x01;
    for (uint8_t i = 0; i < BEAM_COUNT; i++) {
      if (!(beams & (1 << i))) r.buttons[kIo4Beams[i].word] |= kIo4Beams[i].mask;
    }
    if (in.test) r.buttons[0] |= kIo4Test;
    if (in.service) r.buttons[0] |= kIo4Service;
    r.chutes[0] = (uint16_t)coinCount << 8;  // low byte: condition 0 = normal
    io4Hid.sendReport(r);
  } else {
    const uint8_t *map = (activeInputMode == INPUT_AF) ? kAfKeys : kF13Keys;
    uint8_t keys[BEAM_COUNT + 3];
    uint8_t n = 0;
    for (uint8_t i = 0; i < BEAM_COUNT; i++)
      if (beams & (1 << i)) keys[n++] = map[i];
    if (in.test) keys[n++] = kKeyTest;
    if (in.service) keys[n++] = kKeyService;
    if (in.coin) keys[n++] = kKeyCoin;
    nkroKeyboard.setKeys(keys, n);
  }
}

// ---------------------------------------------------------------------------
// Reset
// ---------------------------------------------------------------------------

// Restarts the board through the watchdog so the PC enumerates the new USB
// device. The bootloader starts the sketch at once after a watchdog reset
// when its boot key is not set, so the key locations are cleared first.
void rebootDevice() {
  UDCON |= _BV(DETACH);  // the host sees the disconnect at once
  delay(100);
  cli();
  *(volatile uint16_t *)MAGIC_KEY_POS = 0;
  *(volatile uint16_t *)(RAMEND - 1) = 0;
  wdt_enable(WDTO_15MS);
  for (;;) {
  }
}

// ---------------------------------------------------------------------------
// Boot menu (input mode)
// ---------------------------------------------------------------------------

enum AppState : uint8_t { APP_RUN, APP_BOOT_MENU };
AppState appState = APP_RUN;

struct BootMenu {
  uint8_t selection;
  bool moving;
  uint8_t moveMax;  // highest beam index blocked during this movement
  bool allBlocked;
  uint32_t allSince;
  uint32_t blinkStart;
} boot;

const CRGB kModeColors[INPUT_MODE_COUNT] = {CRGB::Magenta, CRGB::Cyan, CRGB::Yellow};
const uint16_t kBlinkOnMs = 250;
const uint16_t kBlinkOffMs = 250;
const uint16_t kBlinkPauseMs = 1000;

uint8_t highestBeam(uint8_t beams) {
  for (int8_t i = BEAM_COUNT - 1; i >= 0; i--)
    if (beams & (1 << i)) return (uint8_t)i;
  return 0;
}

void bootMenuEnter(uint32_t now) {
  appState = APP_BOOT_MENU;
  boot.selection = activeInputMode;
  boot.moving = false;
  boot.allBlocked = false;
  boot.blinkStart = now;
}

void bootMenuUpdate(const Inputs &in, uint32_t now) {
  if (!in.config) {
    if (boot.selection != settings.input_mode) {
      settings.input_mode = boot.selection;
      settingsSave();
      ledsFlashBlocking(CRGB::Green, 3);
      rebootDevice();
    }
    appState = APP_RUN;
    return;
  }

  // Factory reset: all 6 beams blocked for 3 s.
  if (in.beams == BEAMS_ALL) {
    if (!boot.allBlocked) {
      boot.allBlocked = true;
      boot.allSince = now;
    } else if ((uint32_t)(now - boot.allSince) >= FACTORY_RESET_HOLD_MS) {
      settingsResetToDefaults();
      settingsSave();
      ledsFlashBlocking(CRGB::White, 3);
      rebootDevice();
    }
  } else {
    boot.allBlocked = false;
  }

  // A movement starts when a beam gets blocked and ends when all are clear.
  // The highest beam of the movement selects: 0-1 IO4, 2-3 F13-F18, 4-5 a-f.
  if (in.beams) {
    const uint8_t hi = highestBeam(in.beams);
    if (!boot.moving || hi > boot.moveMax) boot.moveMax = hi;
    boot.moving = true;
    const uint8_t sel = boot.moveMax / 2;
    if (sel != boot.selection) {
      boot.selection = sel;
      boot.blinkStart = now;
    }
  } else {
    boot.moving = false;
  }
}

void bootMenuRender(uint32_t now) {
  if (boot.allBlocked) {
    // Factory reset in progress: white, getting brighter.
    uint32_t t = now - boot.allSince;
    uint8_t level = (t >= FACTORY_RESET_HOLD_MS) ? 255 : (uint8_t)(t * 255UL / FACTORY_RESET_HOLD_MS);
    CRGB c = CRGB::White;
    c.nscale8_video(level);
    ledsShowSolid(c);
    return;
  }
  const uint8_t blinks = boot.selection + 1;
  const uint32_t burst = (uint32_t)blinks * (kBlinkOnMs + kBlinkOffMs);
  const uint32_t t = (now - boot.blinkStart) % (burst + kBlinkPauseMs);
  const bool on = t < burst && (t % (kBlinkOnMs + kBlinkOffMs)) < kBlinkOnMs;
  ledsShowSolid(on ? kModeColors[boot.selection] : CRGB(CRGB::Black));
}

// ---------------------------------------------------------------------------
// Preset menu (runtime, config button long press)
// ---------------------------------------------------------------------------

enum PresetState : uint8_t { PM_IDLE, PM_ARMED, PM_OPEN };

struct PresetMenu {
  PresetState state;
  uint32_t pressedAt;
  uint32_t openedAt;
  uint8_t oldLed, oldBg;
  uint8_t led, bg;
  bool colorTouched;  // a color beam (0-2) was blocked during this hold
  bool anyTouched;    // any beam was blocked during this hold
  uint8_t rawPattern;
  uint32_t rawSince;
  uint8_t stablePattern;  // last pattern stable for PRESET_STABLE_MS
} pm;

const uint16_t kPulseOffMs = 150;
const uint16_t kPulseOnMs = 250;

void presetMenuApplyPattern(uint8_t p) {
  if (p) pm.anyTouched = true;
  if (p & 0x07) pm.colorTouched = true;
  if (pm.colorTouched) {
    // pin 8 (beam 0) = bit 0, pin 14 (beam 1) = bit 1, pin 9 (beam 2) = bit 2
    pm.led = p & 0x07;
  }
  const bool b4 = p & (1 << 4);  // pin 10
  const bool b5 = p & (1 << 5);  // pin 16
  if (b4 && !b5) pm.bg = 0;
  else if (!b4 && b5) pm.bg = 1;
  else if (b4 && b5) pm.bg = 2;
  ledsApplyPreset(pm.led, pm.bg);
}

void presetMenuOpen(const Inputs &in, uint32_t now) {
  pm.state = PM_OPEN;
  pm.openedAt = now;
  pm.oldLed = pm.led = settings.led_mode;
  pm.oldBg = pm.bg = settings.bg_mode;
  pm.colorTouched = false;
  pm.anyTouched = false;
  pm.rawPattern = in.beams;
  pm.rawSince = now;
  pm.stablePattern = 0;
}

void presetMenuClose() {
  if (pm.anyTouched) {
    settings.led_mode = pm.led;
    settings.bg_mode = pm.bg;
    settingsSave();  // writes only changed bytes
  } else {
    ledsApplyPreset(pm.oldLed, pm.oldBg);  // cancelled: nothing saved
  }
  pm.state = PM_IDLE;
}

void presetMenuUpdate(const Inputs &in, uint32_t now) {
  switch (pm.state) {
    case PM_IDLE:
      if (in.config) {
        pm.state = PM_ARMED;
        pm.pressedAt = now;
      }
      break;
    case PM_ARMED:
      if (!in.config) pm.state = PM_IDLE;  // short press: nothing
      else if ((uint32_t)(now - pm.pressedAt) >= PRESET_MENU_HOLD_MS) presetMenuOpen(in, now);
      break;
    case PM_OPEN:
      if (!in.config) {
        presetMenuClose();
        break;
      }
      if (in.beams != pm.rawPattern) {
        pm.rawPattern = in.beams;
        pm.rawSince = now;
      } else if (pm.rawPattern != pm.stablePattern &&
                 (uint32_t)(now - pm.rawSince) >= PRESET_STABLE_MS) {
        pm.stablePattern = pm.rawPattern;
        presetMenuApplyPattern(pm.stablePattern);
      }
      break;
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Arduino hooks
// ---------------------------------------------------------------------------

// Runs in main() after init() and before USBDevice.attach(): plug only the
// USB interfaces of the saved input mode.
void initVariant() {
  settingsLoad();
  activeInputMode = settings.input_mode;
  if (activeInputMode == INPUT_IO4) {
    usbIdentity.configure(IO4_VID, IO4_PID, IO4_BCD, kIo4Manufacturer, kIo4Product, kIo4Serial);
    usbIdentity.begin();
    io4Hid.begin();
  } else {
    usbIdentity.configure(USB_VID, USB_PID, FW_VERSION_BCD, kKbManufacturer, kKbProduct,
                          kKbSerial);
    usbIdentity.begin();
    nkroKeyboard.begin();
  }
}

void appSetup() {
  inputsBegin();
  gameLedsBegin();
  ledsBegin();
  ledsApplyPreset(settings.led_mode, settings.bg_mode);  // no beams read here
  ledsStartupTest();

  // Config button still held after the start-up test: input-mode menu.
  inputsResync();
  Inputs in;
  inputsUpdate(in);
  if (in.config) bootMenuEnter(millis());
  pm.state = PM_IDLE;
}

void appLoop() {
  Inputs in;
  inputsUpdate(in);
  const uint32_t now = millis();

  gameLedsPoll();
  if (in.coinPressedEdge) coinCount++;

  bool maskBeams;
  if (appState == APP_BOOT_MENU) {
    // Leaves the menu only when the button is released, so the preset menu
    // cannot open from the same press.
    bootMenuUpdate(in, now);
    maskBeams = true;
  } else {
    presetMenuUpdate(in, now);
    maskBeams = (pm.state == PM_OPEN);
  }

  // While a menu is open the game sees no beams (keys released, IO4 beams
  // "clear"); the reports keep going. Buttons still pass through.
  sendGameInput(in, maskBeams ? 0 : in.beams);
  if (activeInputMode != INPUT_IO4) nkroKeyboard.task();

  ledsUpdateEffect(in.beams);
  if (appState == APP_BOOT_MENU) {
    bootMenuRender(now);
  } else if (pm.state == PM_OPEN) {
    const uint32_t t = now - pm.openedAt;
    if (t < kPulseOffMs) ledsShowSolid(CRGB::Black);
    else if (t < kPulseOffMs + kPulseOnMs) ledsShowPresetColors();
    else ledsShowEffect();  // live preview
  } else if (gameLedsActive()) {
    ledsShowGame(gameLedsColors(0), gameLedsColors(1), gameHandOverlay);
  } else {
    ledsShowEffect();
  }
  ledsFlush();
}
