/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Copyright 2020, Erwin Bonsma
 */

#include "MainMenu.h"

#include "Bot.h"
#include "Game.h"
#include "HallOfFame.h"
#include "HelpMenu.h"
#include "Images.h"
#include "Levels.h" // for GridSpec
#include "Music.h"
#include "Utils.h"
#include "TileGrid.h"

constexpr int numButtons = 4;
constexpr int buttonW = 14;
constexpr int buttonH = 15;
constexpr int buttonSep = 16;
constexpr int buttonX0 = centerX - (buttonW * numButtons + buttonSep * (numButtons - 1)) / 2;
constexpr int buttonY = titleY + 110;

uint8_t activeButton = 1;
uint8_t clk = 0;
bool buttonsShown = false;
bool firstDraw;

const uint8_t tilesTitle[] = {
  17, 12,  4,  4,  6, 14, 12, 17, 12,  4,  6,  8,
  20, 13,  5,  5,  5,  5,  5, 20, 13,  5, 20,  8,
  16, 13,  3, 13,  1,  5,  1, 20,  9, 20, 11,  8,
   0,  7, 14, 11, 10, 11, 10, 11, 14, 11, 12,  0,
   0,  5, 20, 12,  6, 14, 21,  8,  7,  8,  5,  0,
   0,  5, 20, 13,  5,  5,  5,  0,  3, 12,  5,  0,
   0,  5, 16,  9,  7,  9,  5,  0,  2,  9,  5,  0,
   0,  7, 14, 10, 11, 14, 11, 14, 10, 14, 13,  0,
  17, 13,  7,  8,  0, 20, 12,  7, 12,  5, 20, 12,
  20, 13, 20,  8, 25, 20,  9, 20, 22,  5, 20, 13,
   1,  1,  3,  8,  0,  1,  0,  1,  1,  1,  1,  1
};

const GridSpec titleGrid = GridSpec { .w = 12, .h = 11, .tiles = tilesTitle };
const BotSpec titleBot1 = BotSpec { .pos = GridPos(0, 0), .dir = Direction::West, .type = smallBotType };
const BotSpec titleBot2 = BotSpec { .pos = GridPos(11, 10), .dir = Direction::South, .type = smallBotType };

void highlightButton(int x0, int y0, ColorIndex iconColor = INDEX_ORANGE) {
  gb.display.setColor(INDEX_YELLOW);
  for (int x = x0 + buttonW + 2; --x >= x0; ) {
    for (int y = y0 + buttonH + 2; --y >= y0; ) {
      if (
        gb.display.getPixelIndex(x, y)==INDEX_DARKGRAY && (
          gb.display.getPixelIndex(x + 1, y) == iconColor ||
          gb.display.getPixelIndex(x - 1, y) == iconColor ||
          gb.display.getPixelIndex(x, y + 1) == iconColor ||
          gb.display.getPixelIndex(x, y - 1) == iconColor
        )
      ) {
        gb.display.drawPixel(x, y);
      }
    }
  }
}

void drawButtons() {
  for (int i = 0; i < numButtons; i++) {
    int frameIndex = i + (i == 3 && !music.isEnabled());
    buttonsImage.setFrame(frameIndex);
    int x = buttonX0 + i * (buttonW + buttonSep);
    gb.display.drawImage(x, buttonY, buttonsImage);
    if (i == activeButton) {
      highlightButton(x - 1, buttonY - 1, (frameIndex < numButtons) ? INDEX_ORANGE : INDEX_BROWN);
    }
  }
}

void updateMainMenu() {
  grid.update();
  updateBots();

  if (!buttonsShown) {
    if (++clk < 50) {
      return;
    }
    buttonsShown = true;
  }

  if (gb.buttons.held(BUTTON_LEFT, 0)) {
    activeButton = (activeButton + numButtons - 1) % numButtons;
  }
  if (gb.buttons.held(BUTTON_RIGHT, 0)) {
    activeButton = (activeButton + 1) % numButtons;
  }
  bool chosen = gb.buttons.held(BUTTON_A, 0);
  if (touch.down || touch.lifted) {
    for (int i = 0; i < numButtons; i++) {
      if (touch.in(buttonX0 + i * (buttonW + buttonSep) - buttonSep / 2, buttonY - 8,
                   buttonW + buttonSep, buttonH + 16)) {
        activeButton = i;
        chosen = touch.lifted;
      }
    }
  }
  if (chosen) {
    switch (activeButton) {
      case 0:
        showHelp();
        break;
      case 1:
        startGame();
        break;
      case 2:
        showHallOfFame();
        break;
      case 3:
        music.toggleEnabled();
        break;
    }
  }
}

void drawMainMenu() {
  if (firstDraw) {
    // Only draw this fixed contents once, to reduce CPU load.
    gb.display.clear(INDEX_DARKGRAY);

    gb.display.setColor(INDEX_BROWN);
    gb.display.fillRoundRect(centerX - 50, titleY + 1, 100, 14, 1);

    gb.display.setColor(INDEX_BLACK);
    drawText(centerX - 49, titleY + 2, "eriban presents");
    drawText(centerX - 34, titleY + 112, "version 1.2.1");

    firstDraw = false;
  }

  grid.draw();
  drawBots();

  gb.display.drawImage(centerX - 45, titleY + 45, titleResistor1Image);
  gb.display.drawImage(centerX - 45, titleY + 58, titleResistor2Image);
  gb.display.drawImage(centerX - 45, titleY + 71, titleResistor1Image);
  gb.display.drawImage(centerX + 41, titleY + 45, titleImpedanceImage);
  gb.display.drawImage(centerX + 42, titleY + 58, titleResistor1Image);
  gb.display.drawImage(centerX + 41, titleY + 71, titleImpedanceImage);
  gb.display.drawImage(centerX + 10, titleY + 59, titleICImage);
  gb.display.drawImage(centerX + 10, titleY + 68, titleICImage);
  gb.display.drawImage(centerX - 15, titleY + 85, titleCapacitor1Image);
  gb.display.drawImage(centerX + 0, titleY + 100, titleCapacitor2Image);
  gb.display.drawImage(centerX + 4, titleY + 97, titleCapacitor2Image);

  if (buttonsShown) {
    // Clear display buffer where buttons are drawn
    gb.display.setColor(INDEX_DARKGRAY);
    gb.display.fillRect(0, buttonY - 1, displayW, buttonH + 2);
    drawButtons();
  }
}

void showMainMenu() {
  music.ensureStarted();
  firstDraw = true;

  destroyAllBots();
  grid.init(titleGrid, 8);
  addBot(titleBot1);
  addBot(titleBot2);

  updateFunction = updateMainMenu;
  drawFunction = drawMainMenu;
}
