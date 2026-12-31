/*
 * Bumble Bots, a Gamebuino game
 *
 * Copyright 2018, Erwin Bonsma
 */

#include <Gamebuino-Meta.h>

#include "Game.h"
#include "LevelMenu.h"
#include "StatsScreen.h"
#include "ProgressTracker.h"

void signalDeath(const char* causeOfDeath) {
  game.signalDeath(causeOfDeath);
}

void signalPickupCollected() {
  game.signalPickupCollected();
}

void signalBoxDestroyed(Box& box) {
  game.signalBoxDestroyed(box);
}

LevelMenu levelMenu;
StatsScreen statsScreen;
LoopHandler* loopHandler;

void showLevelMenu() {
  levelMenu.init();
  loopHandler = &levelMenu;
}

void showStatsScreen() {
  statsScreen.reset();
  loopHandler = &statsScreen;
}

void startGameAtLevel(uint8_t levelNum) {
  game.init(levelNum);
  loopHandler = &game;
}

void setup() {
  gb.begin();
  gb.setFrameRate(25);

  progressTracker.init();

  showLevelMenu();
}

void loop() {
  while (!gb.update());
  gb.display.clear();
  gb.lights.clear();

  if (gb.buttons.held(BUTTON_MENU, 0) && loopHandler != &levelMenu) {
    showLevelMenu();
  }

  loopHandler->update();
  loopHandler->draw();

}
