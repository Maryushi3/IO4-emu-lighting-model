// Build-time configuration: pins, timings, USB identities.
#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Firmware version. Shown as bcdDevice and in the product string in the
// keyboard modes (Device Manager > Details > Hardware Ids "REV_0200").
// IO4 mode must report bcdDevice 0x0100 like the real board.
// ---------------------------------------------------------------------------
#define FW_VERSION_STR "2.0.0"
#define FW_VERSION_BCD 0x0200

// ---------------------------------------------------------------------------
// Pins (unchanged wiring of maryushi3/ChunithmIO-Lightning-Model)
// ---------------------------------------------------------------------------
#define PIN_LED_LEFT 5
#define PIN_LED_RIGHT 6

#define PIN_BTN_CONFIG 3   // to GND
#define PIN_BTN_TEST 2     // to GND
#define PIN_BTN_SERVICE 4  // to GND
#define PIN_BTN_COIN 7     // to GND

// Beams, in beam index order 0..5 (segatools order, bottom to top,
// alternating left/right tower). HIGH = beam blocked.
//   index: 0   1   2   3   4   5
//   pin:   8  14   9  15  10  16
// All six pins are on port B, so one PINB read gives a consistent snapshot:
//   8 = PB4, 14 = PB3, 9 = PB5, 15 = PB1, 10 = PB6, 16 = PB2
#define BEAM_PORT_BITS {4, 3, 5, 1, 6, 2}
#define BEAM_PINS {8, 14, 9, 15, 10, 16}

// Set to 1 if the towers are plugged into the wrong sides (the order then
// becomes b, a, d, c, f, e). Swaps left/right beams in software.
#define TOWERS_SWAPPED 0

// ---------------------------------------------------------------------------
// Timings
// ---------------------------------------------------------------------------
#define BUTTON_DEBOUNCE_MS 10
#define PRESET_MENU_HOLD_MS 500      // config button long press
#define PRESET_STABLE_MS 150         // bit pattern must be stable this long
#define FACTORY_RESET_HOLD_MS 3000   // all 6 beams in the boot menu

// Hand-effect fades. maryushi3's firmware added +10 / -3 per loop() pass. One
// pass sent 6 keyboard reports, and with 1 ms USB polling that is about 6 ms
// per pass. The fades are now time-based with that reference.
#define FADE_TICK_MS 6
#define FADE_UP_STEP 10
#define FADE_DOWN_STEP 3

#define BUILTIN_BRIGHTNESS 96
#define BG_DIM_SCALE 38  // 15 %: nscale8 gives 255 * (38 + 1) / 256 = 38

// Minimum time between two FastLED.show() calls. FastLED itself waits until
// 1/400 s has passed since the last show (busy loop), so stay above that.
#define LED_MIN_SHOW_INTERVAL_MS 4

// ---------------------------------------------------------------------------
// Game LED data over the USB serial port (segatools cabLedOutputSerial=1)
// ---------------------------------------------------------------------------
// Game source stays active while the port is open (DTR/RTS set) and a valid
// frame arrived since it was opened, OR while frames arrived within this
// timeout (covers hosts that never set DTR).
#define GAME_LED_TIMEOUT_MS 2000
// Hand effect on top of the game colors: the level with the hand fades from
// the game color to the same hue made brighter (max channel brought up to
// GAME_HAND_BOOST_PEAK), same +10/-3 fades as the built-in effect. Black
// stays black. Start value of a runtime setting (0 = pure game LEDs); a
// serial command to switch it is planned.
#ifndef GAME_HAND_OVERLAY_DEFAULT  // can also be set with -D in build_flags
#define GAME_HAND_OVERLAY_DEFAULT 0
#endif
#define GAME_HAND_BOOST_PEAK 192

// Strip index i shows game LED 50+i (left) / 60+i (right). The game and the
// cab feed the tower from the same connector, so this is most likely right.
// Set to 1 if the game colors appear upside down on the towers.
#define GAME_LED_REVERSED 0

// ---------------------------------------------------------------------------
// USB identities
// ---------------------------------------------------------------------------
#define IO4_VID 0x0CA3
#define IO4_PID 0x0021
#define IO4_BCD 0x0100
// Strings as read from a real 837-15257 board (note the three spaces after
// 15257). The real board has no serial number string.
#define IO4_MANUFACTURER "SEGA INTERACTIVE"
#define IO4_PRODUCT \
  "I/O CONTROL BD;15257   ;01;90;1831;6679A;00;GOUT=14_ADIN=8,E_ROTIN=4_COININ=2_SWIN=2,E_UQ1=41,6;"

// Keyboard modes use the VID/PID of the selected board definition
// (USB_VID/USB_PID from the Arduino core build), so a normal Pro Micro /
// Leonardo driver binds and the PC never sees a phantom IO4.
#define KB_MANUFACTURER "ChunithmIO"
#define KB_PRODUCT "ChunithmIO Air Towers v" FW_VERSION_STR
#define KB_SERIAL "CHUNIIO-AIR"
