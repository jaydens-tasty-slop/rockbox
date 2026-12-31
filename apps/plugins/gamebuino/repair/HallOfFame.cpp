/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "HallOfFame.h"

#include "Images.h"
#include "Levels.h"
#include "MainMenu.h"
#include "Music.h"
#include "ProgressTracker.h"
#include "Utils.h"

bool screenDrawn;

void updateHallOfFame() {
  if (gb.buttons.held(BUTTON_A, 0) || touch.lifted) {
    showMainMenu();
  }
}

void drawHallOfFame() {
  constexpr int bufLen = 8;
  char buf[bufLen];

  if (screenDrawn) {
    // Draw only once, as screen is static and drawText is slow. The avoids CPU overload
    // when music is enabled.
    return;
  }

  gb.display.clear();

  drawCenteredTitle(titleY, "hi-score");
  snprintf(buf, bufLen, "%d", progressTracker.hiScore());
  drawCenteredTitle(titleY + 26, buf);

  gb.display.setColor(INDEX_ORANGE);
  drawCenteredText(titleY + 53, "best level scores");
  for (int i = 0; i < numLevels; i++) {
    int x0 = (i / 5) * centerX;
    int y0 = (i %5) * 12 + titleY + 67;

    snprintf(buf, bufLen, "%d.", (i + 1));
    drawText(x0 + 22 - textWidth(buf, 2), y0, buf, 2);

    snprintf(buf, bufLen, "%d", progressTracker.levelHiScore(i));
    drawText(x0 + 56 - textWidth(buf, 2), y0, buf, 2);
  }

  screenDrawn = true;
}

void showHallOfFame() {
  updateFunction = updateHallOfFame;
  drawFunction = drawHallOfFame;
  screenDrawn = false;
}
