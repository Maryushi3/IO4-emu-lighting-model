// Tower LEDs: built-in presets with the hand effect, game colors, and menu
// feedback.
#pragma once

#include <Arduino.h>
#include <FastLED.h>

#define LEDS_PER_TOWER 3

void ledsBegin();
// Blocking red, green, blue start-up test (about 4 s, as before).
void ledsStartupTest();

// Selects the built-in colors (maryushi3 presets 0-7, background 0-2).
void ledsApplyPreset(uint8_t ledMode, uint8_t bgMode);

// Advances the hand-effect fades (time-based). beams: bit i = beam i blocked.
void ledsUpdateEffect(uint8_t beams);

// What the towers show this pass. Exactly one source is chosen per pass by
// the caller.
void ledsShowEffect();                   // built-in preset + hand effect
// handOverlay: brighten the game color where a hand is (see config.h).
void ledsShowGame(const CRGB *left, const CRGB *right, bool handOverlay);
void ledsShowSolid(const CRGB &color);   // menu feedback, built-in brightness
void ledsShowPresetColors();             // full preset colors on all LEDs

// Sends the frame to the strips if it changed (rate-limited). Call once per
// loop pass after one of the ledsShow* calls.
void ledsFlush();

// Blocking: flashes a color `times` times, then leaves the LEDs off.
void ledsFlashBlocking(const CRGB &color, uint8_t times);
