// Beam and button inputs.
#pragma once

#include <Arduino.h>

#define BEAM_COUNT 6
#define BEAMS_ALL 0x3F

struct Inputs {
  uint8_t beams;  // bit i = beam i blocked (segatools beam index)
  bool test;
  bool service;
  bool coin;
  bool config;
  bool coinPressedEdge;  // true for one update after the coin button went down
};

void inputsBegin();
// Takes the current pin levels as the debounced state, without edges. Call
// after a blocking pause (the start-up test), when the debouncer did not run.
void inputsResync();
// Call every loop pass.
void inputsUpdate(Inputs &in);
// Raw beam snapshot (one PINB read).
uint8_t readBeams();
