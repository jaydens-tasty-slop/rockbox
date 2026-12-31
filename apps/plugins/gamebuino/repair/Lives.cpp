/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "Lives.h"

#include "Game.h"
#include "Images.h"
#include "Utils.h"

// Global
Lives lives;

constexpr int maxLives = 3;

inline int liveX(int i) {
  return displayW - statusX - 7 - 10 * i;
}

void Lives::inc() {
  // Allow the number of lives to (temporarily) exceed the maximum. These bonus lives will be
  // converted into points.
  ++_numLives;
}

bool Lives::dec() {
  if (_numLives == 0) {
    return false;
  }

  --_numLives;
  return true;
}

void Lives::init() {
  _numLives = maxLives;
  _drawLives = 0;
  _clk = 0;
}

void Lives::update() {
  ++_clk;
  if (_clk % 4 != 0) {
    return;
  }

  int delta = (_numLives << 3) - _drawLives;
  _drawLives += sgn(delta);

  // Prevent the lives from exceeding the maximum
  if (_drawLives == ((maxLives + 1) << 3)) {
    _numLives--;
    incScore(100);
    --_drawLives;
  }
}

void Lives::draw() {
  // Draw full/static lives
  livesImage.setFrame(0);
  int fullLives = _drawLives >> 3; // Fast division by eight
  for (int i = fullLives; --i >= 0; ) {
    gb.display.drawImage(liveX(i), statusY + 1, livesImage);
  }

  // Draw live that is appearing/disappearing
  int mod = _drawLives & 0x07; // Fast modulus eight
  if (mod != 0) {
    livesImage.setFrame(8 - mod);
    gb.display.drawImage(liveX(fullLives), statusY + 1, livesImage);
  }
}
