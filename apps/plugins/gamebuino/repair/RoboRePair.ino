#include <Gamebuino-Meta.h>

#include "MainMenu.h"
#include "ProgressTracker.h"
#include "Utils.h"

UpdateFunction updateFunction;
DrawFunction drawFunction;

void setup() {
  gb.begin();
  progressTracker.init();
  showMainMenu();
}

void loop() {
  while(!gb.update());

  updateTouch();
  updateFunction();
  drawFunction();
}
