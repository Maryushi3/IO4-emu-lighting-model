// Game LED frames from segatools (cabLedOutputSerial=1) over the USB serial
// port.
//
// Frame: 0xE0, board, RGB bytes. A data byte 0xE0 or 0xD0 is sent as 0xD0
// followed by the byte minus 1.
//   board 0: 53 LEDs (159 bytes), LEDs 50-52 = left tower
//   board 1: 63 LEDs (189 bytes), LEDs 60-62 = right tower
//   board 2: slider, ignored
// segatools keeps the escaped length in a uint8_t, so a frame with many
// escapes gets cut. Only frames with the exact unescaped length are used.
#pragma once

#include <Arduino.h>
#include <FastLED.h>

void gameLedsBegin();
// Reads everything waiting on the CDC port (non-blocking) and parses it.
void gameLedsPoll();
// True while the game LED source is active (see GAME_LED_TIMEOUT_MS).
bool gameLedsActive();
// Latest game colors, index 0 = left tower, 1 = right tower, already in strip
// order (strip index 0..2).
const CRGB *gameLedsColors(uint8_t tower);
// Increments every time a valid tower frame arrives.
uint16_t gameLedsFrameCounter();
