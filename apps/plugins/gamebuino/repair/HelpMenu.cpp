/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "HelpMenu.h"

#include "Images.h"
#include "MainMenu.h"
#include "Music.h"
#include "Utils.h"

#if defined(HAVE_ONSCREEN_PAD)
constexpr const char* placeHelp = "slide over the grid and let go where the tile fits and extends a path";
constexpr const char* switchHelp = "touch another tile to use that one";
#elif defined(TS17_LARK)
constexpr const char* placeHelp = "vol+ puts the tile on the grid when it fits and extends a path";
constexpr const char* switchHelp = "the centre key changes it";
#elif defined(HAVE_GAME_KEYS)
constexpr const char* placeHelp = "menu puts the tile on the grid when it fits and extends a path";
constexpr const char* switchHelp = "back changes it";
#else
constexpr const char* placeHelp = "select puts the tile on the grid when it fits and extends a path";
constexpr const char* switchHelp = "select+down changes it";
#endif

constexpr int numHelpPages = 2;
int helpPage;
bool helpDrawn;

void updateHelp() {
  if (gb.buttons.held(BUTTON_A, 0) || touch.lifted) {
    helpDrawn = false;
    if (++helpPage == numHelpPages) {
      showMainMenu();
    }
  }
}

void drawHelp() {
  if (helpDrawn) {
    // Draw only once, as screen is static
    return;
  }

  gb.display.clear();
  drawCenteredTitle(titleY, "help");

  int y = titleY + 34;
  gb.display.setColor(INDEX_YELLOW);
  if (helpPage == 0) {
    y = drawParagraph(y, "re-unite (re-pair) the bots");
    gb.display.setColor(INDEX_ORANGE);
    drawParagraph(y + 6, "guide them by extending the tracks they traverse");
  } else {
    y = drawParagraph(y, placeHelp);
    gb.display.setColor(INDEX_ORANGE);
    drawParagraph(y + 4, switchHelp);
  }

  helpDrawn = true;
}

void showHelp() {
  updateFunction = updateHelp;
  drawFunction = drawHelp;
  helpDrawn = false;
  helpPage = 0;
}
