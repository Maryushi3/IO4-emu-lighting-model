#include "leds.h"

#include "config.h"

namespace {

// Strip buffers handed to FastLED. Index 0 = left tower, 1 = right tower.
CRGB out[2][LEDS_PER_TOWER];
CRGB shown[2][LEDS_PER_TOWER];
bool shownGameMode = false;
bool shownValid = false;
bool frameGameMode = false;
uint32_t lastShowMs = 0;

// Hand effect state (maryushi3's fades).
CRGB fx[2][LEDS_PER_TOWER];
uint8_t handLevel[3];  // 0-255 per level, for the game overlay
CRGB color[2];      // full color per tower
CRGB colorDead[2];  // background color per tower
uint32_t lastFadeMs = 0;

// Level 0 = lowest beams (index 0/1), 2 = highest (index 4/5). In maryushi3's
// firmware the lowest beams light strip LED 2, the highest strip LED 0.
const uint8_t kLevelStrip[3] = {2, 1, 0};

struct Preset {
  CRGB left, right;
};

// maryushi3 presets 0-7 (unchanged).
const Preset kPresets[8] = {
    {CRGB::White, CRGB::White},                      // 0 basic
    {CRGB::Red, CRGB::Blue},                         // 1 beat saber
    {CRGB::Aqua, CRGB::DarkMagenta},                 // 2 sound voltex
    {CRGB::Yellow, CRGB::Red},                       // 3 paprykarz
    {CRGB::MediumVioletRed, CRGB::MediumVioletRed},  // 4 reddish
    {CRGB::Lime, CRGB::Lime},                        // 5 greenish
    {CRGB::DeepSkyBlue, CRGB::DeepSkyBlue},          // 6 blue-ish
    {CRGB::Black, CRGB::Black},                      // 7 off
};

uint8_t stepChannel(uint8_t cur, int delta, uint8_t lo, uint8_t hi) {
  int v = (int)cur + delta;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return (uint8_t)v;
}

void fadeStep(uint8_t beams) {
  for (uint8_t level = 0; level < 3; level++) {
    // Like maryushi3: a level lights up on both towers if the left OR the
    // right beam of that level is blocked.
    const bool active = beams & (0x03 << (level * 2));
    const int delta = active ? FADE_UP_STEP : -FADE_DOWN_STEP;
    const uint8_t s = kLevelStrip[level];
    handLevel[level] = stepChannel(handLevel[level], delta, 0, 255);
    for (uint8_t t = 0; t < 2; t++) {
      CRGB &c = fx[t][s];
      c.r = stepChannel(c.r, delta, colorDead[t].r, color[t].r);
      c.g = stepChannel(c.g, delta, colorDead[t].g, color[t].g);
      c.b = stepChannel(c.b, delta, colorDead[t].b, color[t].b);
    }
  }
}

void showNow(bool gameMode) {
  if (gameMode) {
    // Game values are raw and dim (white is about 23/255): no scaling.
    FastLED.setCorrection(UncorrectedColor);
    FastLED.setBrightness(255);
  } else {
    FastLED.setCorrection(TypicalLEDStrip);
    FastLED.setBrightness(BUILTIN_BRIGHTNESS);
  }
  FastLED.show();
  lastShowMs = millis();
}

void fillAll(const CRGB &c) {
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) out[t][i] = c;
}

}  // namespace

void ledsBegin() {
  FastLED.addLeds<WS2811, PIN_LED_LEFT, RGB>(out[0], LEDS_PER_TOWER);
  FastLED.addLeds<WS2811, PIN_LED_RIGHT, RGB>(out[1], LEDS_PER_TOWER);
  // show() is only called when a color changes, so temporal dithering would
  // freeze at a random phase. Turn it off.
  FastLED.setDither(DISABLE_DITHER);
  fillAll(CRGB::Black);
  showNow(false);
}

void ledsStartupTest() {
  delay(1000);
  fillAll(CRGB::Red);
  showNow(false);
  delay(1000);
  fillAll(CRGB::Lime);
  showNow(false);
  delay(1000);
  fillAll(CRGB::Blue);
  showNow(false);
  delay(1000);
  // The effect starts from blue and settles into the preset range, as before.
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) fx[t][i] = CRGB::Blue;
  lastFadeMs = millis();
  shownValid = false;
}

void ledsApplyPreset(uint8_t ledMode, uint8_t bgMode) {
  const Preset &p = kPresets[ledMode & 7];
  color[0] = p.left;
  color[1] = p.right;
  for (uint8_t t = 0; t < 2; t++) {
    switch (bgMode) {
      case 0:  // black
        colorDead[t] = CRGB::Black;
        break;
      case 2:  // static full color
        colorDead[t] = color[t];
        break;
      case 1:  // preset color at 15 %, RGB scaled directly (no hue shift)
      default:
        colorDead[t] = color[t];
        colorDead[t].nscale8(BG_DIM_SCALE);
        break;
    }
  }
}

void ledsUpdateEffect(uint8_t beams) {
  const uint32_t now = millis();
  uint32_t elapsed = now - lastFadeMs;
  if (elapsed > 50UL * FADE_TICK_MS) {  // long stall (blocking flash etc.)
    elapsed = 50UL * FADE_TICK_MS;
    lastFadeMs = now - elapsed;
  }
  while (elapsed >= FADE_TICK_MS) {
    fadeStep(beams);
    lastFadeMs += FADE_TICK_MS;
    elapsed -= FADE_TICK_MS;
  }
}

void ledsShowEffect() {
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) out[t][i] = fx[t][i];
  frameGameMode = false;
}

// Same hue, max channel raised to GAME_HAND_BOOST_PEAK (never dimmed).
static CRGB boosted(const CRGB &c) {
  uint8_t m = c.r > c.g ? c.r : c.g;
  if (c.b > m) m = c.b;
  if (m == 0 || m >= GAME_HAND_BOOST_PEAK) return c;
  return CRGB((uint16_t)c.r * GAME_HAND_BOOST_PEAK / m, (uint16_t)c.g * GAME_HAND_BOOST_PEAK / m,
              (uint16_t)c.b * GAME_HAND_BOOST_PEAK / m);
}

void ledsShowGame(const CRGB *left, const CRGB *right, bool handOverlay) {
  for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) {
    out[0][i] = left[i];
    out[1][i] = right[i];
  }
  if (handOverlay) {
    for (uint8_t level = 0; level < 3; level++) {
      const uint8_t amount = handLevel[level];
      if (!amount) continue;
      const uint8_t s = kLevelStrip[level];
      for (uint8_t t = 0; t < 2; t++) out[t][s] = blend(out[t][s], boosted(out[t][s]), amount);
    }
  }
  frameGameMode = true;
}

void ledsShowSolid(const CRGB &c) {
  fillAll(c);
  frameGameMode = false;
}

void ledsShowPresetColors() {
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) out[t][i] = color[t];
  frameGameMode = false;
}

void ledsFlush() {
  bool changed = !shownValid || frameGameMode != shownGameMode;
  if (!changed) {
    for (uint8_t t = 0; t < 2 && !changed; t++)
      for (uint8_t i = 0; i < LEDS_PER_TOWER; i++)
        if (out[t][i] != shown[t][i]) {
          changed = true;
          break;
        }
  }
  if (!changed) return;
  if ((uint32_t)(millis() - lastShowMs) < LED_MIN_SHOW_INTERVAL_MS) return;  // next pass
  showNow(frameGameMode);
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < LEDS_PER_TOWER; i++) shown[t][i] = out[t][i];
  shownGameMode = frameGameMode;
  shownValid = true;
}

void ledsFlashBlocking(const CRGB &c, uint8_t times) {
  for (uint8_t n = 0; n < times; n++) {
    fillAll(c);
    showNow(false);
    delay(150);
    fillAll(CRGB::Black);
    showNow(false);
    delay(150);
  }
  shownValid = false;
}
