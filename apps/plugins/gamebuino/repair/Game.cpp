/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "Game.h"

#include "Bot.h"
#include "GridCursor.h"
#include "Images.h"
#include "Levels.h"
#include "Lives.h"
#include "MainMenu.h"
#include "Music.h"
#include "ProgressTracker.h"
#include "SoundFx.h"
#include "TileTray.h"
#include "TimeBar.h"

typedef bool (*AnimFunction)();

int8_t levelNum;
Score score;
Score drawScore;

constexpr int maxScoreDigits = 5;
char scoreStringBuf[maxScoreDigits + 1];

void updateScoreString(Score score) {
  snprintf(scoreStringBuf, maxScoreDigits + 1, "%d", score);
}

int animClk;
AnimFunction endGameAnimFun;
AnimFunction speedUpAnimFun;

bool inputDisabled;
GridCursor gridCursor;

void clearGameScreen();

bool speedUpBotsAnim();
bool retryAnim();
bool endGameAnim();
bool gameOverAnim();
bool levelDoneAnim();

void setEndGameAnimFunction(AnimFunction fun);
void setSpeedUpAnimFunction();

void abortGame();
void abortAttempt();

void loadLevel();
void startLevel();
void handleLevelDone();
void handleDeath();

void updateGame();
void drawGame();

const uint8_t gameOverGrid[] = {
   2, 10, 10, 10, 10, 10, 10, 10,  8,
   6,  8,  6, 12,  6, 14, 12,  6,  8,
   5,  4, 20, 22,  5,  5,  5, 20,  8,
   3,  9,  1,  1,  1,  1,  1,  3,  8,
   6, 12,  4,  4,  6,  8, 17, 12,  4,
   5,  5,  5,  5, 20,  8, 20, 13,  1,
   3,  9, 16,  9,  3,  8,  1,  1, 24,
   2, 10, 10, 10, 10, 10, 10, 10,  8,
};
const GridSpec gameOverGridSpec = GridSpec {
  .w = 9, .h = 8, .tiles = gameOverGrid
};

const uint8_t theEndGrid[] = {
   6, 10, 10, 10, 10, 10, 10, 10, 12,
   5,  2, 21,  8,  4,  4,  6,  8,  5,
   5,  0,  5,  0, 20, 22, 20,  8,  5,
   5,  0,  1,  0,  1,  1,  3,  8,  5,
   5,  0,  6,  8, 17, 12, 17, 12,  5,
   5,  0, 20,  8,  5,  5,  5,  5,  5,
   5,  0,  3,  8,  1,  1, 16,  9,  5,
   3, 10, 10, 10, 10, 10, 10, 10,  9,
};
const GridSpec theEndGridSpec = GridSpec {
  .w = 9, .h = 8, .tiles = theEndGrid
};

void clearGameScreen() {
  gb.display.clear(INDEX_BLACK);
  gb.display.setColor(INDEX_DARKGRAY);
  gb.display.fillRect(0, 0, displayW, statusY + statusH);
  gb.display.fillRect(0, trayY - 1, displayW, displayH - trayY + 1);
}

void disableInput() {
  inputDisabled = true;
  gridCursor.setDisabled(true);
  gridCursor.setHidden(true);
}

bool speedUpBotsAnim() {
  if (animClk++ % 6 == 0) {
   return !speedUpBots();
  }

  return false;
}

bool retryAnim() {
  ++animClk;

  if (animClk == 30) {
    gb.sound.fx(deathSfx);
  }

  if (animClk == 90) {
    startLevel();
    return true;
  }

  return false;
}

bool endGameAnim() {
  if (drawScore < score) {
    gb.sound.fx(scoreIncSfx);
    return false;
  }

  if (!lives.fullyDrawn()) {
    return false;
  }

  if (!gridMorpher.morphStep()) {
    return false;
  }

  if (animClk < 60) {
    ++animClk;
    return false;
  }
  if (animClk == 60) {
    if (lives.dec()) {
      incScore(100);
    } else {
      ++animClk;

      // Notify progress tracker of final score
      progressTracker.gameDone(score);
    }
    return false;
  }

  ++animClk;
  if (animClk == 250 || gb.buttons.held(BUTTON_A, 0) || touch.lifted) {
    showMainMenu();
    return true;
  }
  return false;
}

bool gameOverAnim() {
  ++animClk;

  if (animClk == 30) {
    gb.sound.fx(deathSfx);
    return false;
  }

  if (animClk == 90) {
    stopAllBots();
    gb.sound.fx(gameOverSfx);
    gridMorpher.init(&gameOverGridSpec);
    setEndGameAnimFunction(endGameAnim);
    return false;
  }

  return false;
}

bool levelDoneAnim() {
  if (drawScore != score) {
    gb.sound.fx(drawScore < score ? scoreIncSfx : scoreDecSfx);
    return false;
  }

  if (!lives.fullyDrawn()) {
    return false;
  }

  ++animClk;
  if (animClk == 1) {
    gb.sound.fx(levelDoneSfx);
  }

  if (animClk < 60) {
    // Wait
    return false;
  }

  // Life (or score) bonus
  if (animClk == 60) {
    lives.inc();
    gb.sound.fx(liveBonusSfx);
    return false;
  }

  if (animClk < 90) {
    // Wait
    return false;
  }

  // Score remaining time
  if (timeBar.scoreTicks()) {
    gb.sound.fx(scoreIncSfx);
    --animClk; // Undo increase
    return false;
  }

  if (animClk < 120) {
    // Wait
    return false;
  }

  // Penalize imperfections
  constexpr int gridScanPeriod = 5;
  if (animClk < (120 + grid.maxIndex() * gridScanPeriod)) {
    if ((animClk - 120) % gridScanPeriod != 0) {
      return false;
    }
    if (animClk == 120) {
      if (grid.isComplete()) {
        // No imperfections. Skip this scoring step
        animClk = 120 + grid.maxIndex() * gridScanPeriod - 1;
        return false;
      } else {
        gridCursor.setHidden(false);
      }
    }
    GridIndex index = (animClk - 120) / gridScanPeriod;
    GridPos pos = grid.indexToPos(index);
    gridCursor.setPos(pos);
    const GridTile* tile = grid.tileAt(pos);
    if (tile != nullptr && grid.patchTileAt(pos) != tile) {
      // Tile was patched so had open ends. Subtract points
      score -= 10;
    }
    return false;
  }
  if (animClk == (120 + grid.maxIndex() * gridScanPeriod)) {
    gridCursor.setHidden(true);

    // Notify progress tracker of final score
    progressTracker.levelDone(levelNum, score);
  }

  if (animClk < (150 + grid.maxIndex() * gridScanPeriod)) {
    // Wait some more
    return false;
  }

  ++levelNum;
  if (levelNum == numLevels) {
    gridMorpher.init(&theEndGridSpec);
    setEndGameAnimFunction(endGameAnim);
    return false;
  }
  startLevel();

  return true;
}

ScreenPos levelNumberPos;
ScreenPos targetLevelNumberPos;
ScreenPos levelTitlePos;
ScreenPos targetLevelTitlePos;
char levelNumString[3];

void updateLevelStart() {
  levelNumberPos.lerp(targetLevelNumberPos, 48);
  levelTitlePos.lerp(targetLevelTitlePos, 48);
  ++animClk;

  if (animClk == 30) {
    gb.sound.fx(getReadySfx);
  }

  if (animClk == 60 || gb.buttons.held(BUTTON_A, 0) || touch.lifted) {
    loadLevel();
  }
}

void drawLevelStart() {
  gb.display.clear();

  gb.display.setColor(INDEX_ORANGE);
  drawText(levelNumberPos.getX(), levelNumberPos.getY(), "level");
  drawText(levelNumberPos.getX() + 40, levelNumberPos.getY(), levelNumString);
  drawText(levelTitlePos.getX(), levelTitlePos.getY(), levels[levelNum].name);

  if (animClk >= 30) {
    gb.display.setColor(INDEX_YELLOW);
    drawCenteredText(displayH / 2 + 10, "get ready!");
  }
}

void startLevel() {
  levelNumberPos = ScreenPos(centerX - 27, 0);
  targetLevelNumberPos = ScreenPos(centerX - 27, displayH / 2 - 18);
  int x0 = centerX - textWidth(levels[levelNum].name) / 2;
  levelTitlePos = ScreenPos(x0, displayH - 12);
  targetLevelTitlePos = ScreenPos(x0, displayH / 2 - 4);

  snprintf(levelNumString, 3, "%02d", (levelNum + 1));

  music.stop();
  animClk = 0;

  updateFunction = updateLevelStart;
  drawFunction = drawLevelStart;
}

void setEndGameAnimFunction(AnimFunction fun) {
  endGameAnimFun = fun;
  animClk = 0;
  disableInput();
  timeBar.stop();
  music.stop();
}

void setSpeedUpAnimFunction() {
  speedUpAnimFun = speedUpBotsAnim;
  animClk = 0;
  disableInput();
}

void abortGame() {
  stopAllBots();
  while (lives.dec()) { /* void */ }

  setEndGameAnimFunction(gameOverAnim);
}

void abortAttempt() {
  disableInput();
  speedUpBots();
  crashAllBots();
}

void loadLevel() {
  // Destroy bots before creating new grid, so that they can release all claimed tiles of the old grid
  destroyAllBots();

  const LevelSpec& levelSpec = levels[levelNum];
  grid.init(levelSpec.grid);

  for (int i = 0; i < levelSpec.numBots; ++i) {
    addBot(levelSpec.bots[i]);
  }
  gridCursor.init(GridPos(levelSpec.grid.w / 2, levelSpec.grid.h / 2));

  tileTray.init(levelSpec.numTiles);
  timeBar.init(levelSpec.timeLimit);

  inputDisabled = false;
  music.start();
  progressTracker.startLevel(score);

  gb.display.clear(INDEX_BLACK);

  updateFunction = updateGame;
  drawFunction = drawGame;
}

void handleLevelDone() {
  setEndGameAnimFunction(levelDoneAnim);
}

void handleDeath() {
  if (lives.dec()) {
    setEndGameAnimFunction(retryAnim);
  } else {
    setEndGameAnimFunction(gameOverAnim);
  }
}

void startGame() {
  levelNum = 0;
  score = 0;
  drawScore = 1; // Forces re-generation of drawScoreString
  endGameAnimFun = nullptr;
  speedUpAnimFun = nullptr;

  lives.init();
  startLevel();
  progressTracker.startGame();
}

void handleGridComplete() {
  setSpeedUpAnimFunction();
}

void handleBotCrashed() {
  if (endGameAnimFun == nullptr) {
    // Act only on first crash (or clash)
    handleDeath();
  }
}

void handleBotClashed() {
  if (endGameAnimFun == nullptr) {
    // Act only on first clash (or crash)
    handleDeath();
  }
}

void incScore(int amount) {
  score += amount;
}

// The buttons beside the tray, for players with a touchscreen
constexpr int giveUpX = 1;
constexpr int menuX = displayW - 1 - touchButtonW;

bool buttonTouched(int x) {
  return touch.lifted && touch.in(x, touchButtonY - 6, touchButtonW, touchButtonH + 12);
}

bool giveUpTouched() {
  return !inputDisabled && buttonTouched(giveUpX);
}

void drawTouchButton(int x, const char* text) {
  gb.display.setColor(INDEX_BROWN);
  gb.display.fillRoundRect(x, touchButtonY, touchButtonW, touchButtonH, 1);
  gb.display.setColor(INDEX_BLACK);
  gb.display.setCursor(x + (touchButtonW - 4 * gb_strlen(text)) / 2 + 1, touchButtonY + 6);
  gb.display.print(text);
}

void updateGame() {
  if (buttonTouched(menuX)) {
    gb_open_menu();
  }

  grid.update();
  lives.update();
  if (!updateBots()) {
    handleLevelDone();
  }

  // Also update when user input is disabled as the cursor is also used when scoring the level.
  gridCursor.update();

  if (endGameAnimFun != nullptr) {
    if (endGameAnimFun()) {
      endGameAnimFun = nullptr;
    }
  } else {
    if (speedUpAnimFun != nullptr) {
      if (speedUpAnimFun()) {
        speedUpAnimFun = nullptr;
      }
    }

    if (!inputDisabled) {
      tileTray.update();
    }

    // Ignore while recording is enabled, as both are triggered via the same button
    if (gb.buttons.held(BUTTON_MENU, fps)) {
      abortGame();
      setEndGameAnimFunction(gameOverAnim);
    }
    if (gb.buttons.released(BUTTON_MENU) || giveUpTouched()) {
      // Suicide. Can be useful when pairing is impossible.
      abortAttempt();
    }
  }

  if (!timeBar.update()) {
    if (allBotsPairing()) {
      // Ignore
      timeBar.stop(true);
    } else {
      // Timed out!
      gb.sound.fx(timedOutSfx);
      stopAllBots();
      handleDeath();
    }
  }

  if (drawScore != score) {
    drawScore += sgn(score - drawScore);
    updateScoreString(drawScore);
  }
}

void drawGame() {
  clearGameScreen();

  lives.draw();
  timeBar.draw();
  grid.draw();
  drawBots();
  if (!inputDisabled) {
    tileTray.draw();
#ifdef HAVE_ONSCREEN_PAD
    drawTouchButton(giveUpX, "Give up");
    drawTouchButton(menuX, "Menu");
#endif
  }
  gridCursor.draw();

  gb.display.setColor(INDEX_BROWN);
  drawText(statusX + 12, statusY + 1, scoreStringBuf, 2);
  if (score >= progressTracker.hiScore()) {
    gb.display.drawImage(statusX, statusY + 2, throphyImage);
  }
}
