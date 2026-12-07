#include "inputs.h"

#include "config.h"

namespace {

const uint8_t kBeamPortBits[BEAM_COUNT] = BEAM_PORT_BITS;
const uint8_t kBeamPins[BEAM_COUNT] = BEAM_PINS;

struct Button {
  uint8_t pin;
  bool state;     // debounced, true = pressed
  bool lastRaw;
  uint32_t changedAt;

  void begin(uint8_t p) {
    pin = p;
    pinMode(pin, INPUT_PULLUP);
    state = false;
    lastRaw = false;
    changedAt = millis();
  }

  void resync(uint32_t now) {
    state = lastRaw = digitalRead(pin) == LOW;
    changedAt = now;
  }

  // Returns true if the debounced state changed.
  bool update(uint32_t now) {
    bool raw = digitalRead(pin) == LOW;
    if (raw != lastRaw) {
      lastRaw = raw;
      changedAt = now;
    }
    if (raw != state && (uint32_t)(now - changedAt) >= BUTTON_DEBOUNCE_MS) {
      state = raw;
      return true;
    }
    return false;
  }
};

Button btnConfig, btnTest, btnService, btnCoin;

}  // namespace

void inputsBegin() {
  for (uint8_t i = 0; i < BEAM_COUNT; i++) pinMode(kBeamPins[i], INPUT_PULLUP);
  btnConfig.begin(PIN_BTN_CONFIG);
  btnTest.begin(PIN_BTN_TEST);
  btnService.begin(PIN_BTN_SERVICE);
  btnCoin.begin(PIN_BTN_COIN);
}

void inputsResync() {
  const uint32_t now = millis();
  btnConfig.resync(now);
  btnTest.resync(now);
  btnService.resync(now);
  btnCoin.resync(now);
}

uint8_t readBeams() {
  const uint8_t port = PINB;
  uint8_t beams = 0;
  for (uint8_t i = 0; i < BEAM_COUNT; i++) {
    if (port & (1 << kBeamPortBits[i])) beams |= (1 << i);
  }
#if TOWERS_SWAPPED
  // Swap left (even index) and right (odd index) beams.
  beams = ((beams & 0x15) << 1) | ((beams & 0x2A) >> 1);
#endif
  return beams;
}

void inputsUpdate(Inputs &in) {
  const uint32_t now = millis();
  in.beams = readBeams();
  btnConfig.update(now);
  btnTest.update(now);
  btnService.update(now);
  in.coinPressedEdge = btnCoin.update(now) && btnCoin.state;
  in.config = btnConfig.state;
  in.test = btnTest.state;
  in.service = btnService.state;
  in.coin = btnCoin.state;
}
