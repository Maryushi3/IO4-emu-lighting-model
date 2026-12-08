#include "game_leds.h"

#include "config.h"
#include "usb_devices.h"

namespace {

const uint8_t kFraming = 0xE0;
const uint8_t kEscape = 0xD0;
const uint16_t kBoardLen[2] = {53 * 3, 63 * 3};
const uint16_t kTowerOffset[2] = {50 * 3, 60 * 3};  // first tower byte in the frame

enum ParseState : uint8_t { WAIT_SYNC, READ_BOARD, READ_DATA };

ParseState state = WAIT_SYNC;
bool escaped = false;
uint8_t board = 0;
uint16_t count = 0;
uint8_t towerBytes[9];

CRGB colors[2][3];
uint16_t frameCounter = 0;
bool frameSinceOpen = false;
bool haveFrame = false;
uint32_t lastFrameMs = 0;
bool portWasOpen = false;

void commitFrame(uint8_t tower) {
  for (uint8_t i = 0; i < 3; i++) {
#if GAME_LED_REVERSED
    uint8_t strip = 2 - i;
#else
    uint8_t strip = i;
#endif
    colors[tower][strip] = CRGB(towerBytes[i * 3], towerBytes[i * 3 + 1], towerBytes[i * 3 + 2]);
  }
  frameCounter++;
  frameSinceOpen = true;
  haveFrame = true;
  lastFrameMs = millis();
}

void feed(uint8_t b) {
  if (b == kFraming) {
    // Start of a frame. A frame still in progress was short: dropped.
    state = READ_BOARD;
    return;
  }
  switch (state) {
    case WAIT_SYNC:
      return;
    case READ_BOARD:
      if (b < 2) {
        board = b;
        count = 0;
        escaped = false;
        state = READ_DATA;
      } else {
        state = WAIT_SYNC;  // slider (board 2) or junk
      }
      return;
    case READ_DATA:
      if (escaped) {
        escaped = false;
        if (b != kFraming - 1 && b != kEscape - 1) {
          state = WAIT_SYNC;  // invalid escape sequence
          return;
        }
        b++;
      } else if (b == kEscape) {
        escaped = true;
        return;
      }
      {
        const uint16_t off = kTowerOffset[board];
        if (count >= off && count < off + 9) towerBytes[count - off] = b;
      }
      if (++count == kBoardLen[board]) {
        commitFrame(board);
        state = WAIT_SYNC;
      }
      return;
  }
}

}  // namespace

void gameLedsBegin() {
  for (uint8_t t = 0; t < 2; t++)
    for (uint8_t i = 0; i < 3; i++) colors[t][i] = CRGB::Black;
}

void gameLedsPoll() {
  // Line state: DTR or RTS set means a program has the port open.
  const bool open = Serial.dtr() || Serial.rts();
  if (portWasOpen && !open) frameSinceOpen = false;
  portWasOpen = open;

  // At most both banks plus what arrives meanwhile, so a fast sender cannot
  // hold up the loop.
  uint8_t buf[64];
  for (uint8_t k = 0; k < 4; k++) {
    int n = cdcReadPacket(buf);
    if (n < 0) break;
    for (int i = 0; i < n; i++) feed(buf[i]);
  }
}

bool gameLedsActive() {
  if (!haveFrame) return false;
  if (portWasOpen && frameSinceOpen) return true;
  return (uint32_t)(millis() - lastFrameMs) < GAME_LED_TIMEOUT_MS;
}

const CRGB *gameLedsColors(uint8_t tower) { return colors[tower ? 1 : 0]; }

uint16_t gameLedsFrameCounter() { return frameCounter; }
