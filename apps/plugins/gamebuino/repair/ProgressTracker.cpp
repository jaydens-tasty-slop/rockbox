/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "ProgressTracker.h"

#include "Levels.h"

//-----------------------------------------------------------------------------
// ProgressTracker implementation

constexpr uint8_t VMAJOR = 1;
constexpr uint8_t VMINOR = 0;

constexpr uint8_t SAVEINDEX_VMAJOR = 0;
constexpr uint8_t SAVEINDEX_VMINOR = 1;
constexpr uint8_t SAVEINDEX_HISCORE = 2;
constexpr uint8_t SAVEINDEX_LEVELHI_L0 = 3;
constexpr uint8_t SAVEINDEX_LAST = SAVEINDEX_LEVELHI_L0 + numLevels - 1;

void ProgressTracker::clearStoredHiScore() {
  gb.save.set(SAVEINDEX_HISCORE, (int32_t)0);
}

void ProgressTracker::clearStoredLevelScores() {
  for (uint8_t level = 0; level < numLevels; level++) {
    gb.save.set(SAVEINDEX_LEVELHI_L0 + level, (int32_t)0);
  }
}

void ProgressTracker::init() {
  static const SaveDefault defaults[SAVEINDEX_LAST + 1] = {
    { 0, SAVETYPE_INT, { 0 }, 0 },
    { 1, SAVETYPE_INT, { 0 }, 0 },
    { 2, SAVETYPE_INT, { 0 }, 0 },
    { 3, SAVETYPE_INT, { 0 }, 0 },
    { 4, SAVETYPE_INT, { 0 }, 0 },
    { 5, SAVETYPE_INT, { 0 }, 0 },
    { 6, SAVETYPE_INT, { 0 }, 0 },
    { 7, SAVETYPE_INT, { 0 }, 0 },
    { 8, SAVETYPE_INT, { 0 }, 0 },
    { 9, SAVETYPE_INT, { 0 }, 0 },
    { 10, SAVETYPE_INT, { 0 }, 0 },
    { 11, SAVETYPE_INT, { 0 }, 0 },
    { 12, SAVETYPE_INT, { 0 }, 0 },
  };
  gb.save.config(defaults);

  if (
    gb.save.get(SAVEINDEX_VMAJOR) != VMAJOR ||
    gb.save.get(SAVEINDEX_VMINOR) != VMINOR
  ) {
    // Reset all data. Although format itself has not changed, levels have been
    // tweaked so that previous scores are not valid anymore.
    clearStoredLevelScores();
    clearStoredHiScore();
  }

  gb.save.set(SAVEINDEX_VMAJOR, (int32_t)VMAJOR);
  gb.save.set(SAVEINDEX_VMINOR, (int32_t)VMINOR);
}

Score ProgressTracker::levelHiScore(int level) {
  return gb.save.get(SAVEINDEX_LEVELHI_L0 + level);
}

Score ProgressTracker::hiScore() {
  return gb.save.get(SAVEINDEX_HISCORE);
}

void ProgressTracker::startGame() {
  _score = 0;
  _improvedHiScore = false;
}

void ProgressTracker::updateHiScore() {
  Score oldHiScore = hiScore();

  if (_score > oldHiScore) {
    gb.save.set(SAVEINDEX_HISCORE, (int32_t)_score);
    _improvedHiScore = true;
  }
}

void ProgressTracker::startLevel(Score score) {
  _score = score;
}

bool ProgressTracker::levelDone(int level, Score score) {
  Score oldLevelHi = levelHiScore(level);
  Score levelScore = score - _score;
  bool improvedLevelHi = false;

  if (levelScore > oldLevelHi) {
    // New level hi-score!
    gb.save.set(SAVEINDEX_LEVELHI_L0 + level, levelScore);
    improvedLevelHi = true;
  }

  updateHiScore();

  return improvedLevelHi;
}

bool ProgressTracker::gameDone(Score finalScore) {
  _score = finalScore;

  updateHiScore();

  return improvedHiScore();
}

ProgressTracker progressTracker;
