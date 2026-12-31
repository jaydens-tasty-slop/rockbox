#ifndef GAMEOVER_H
#define GAMEOVER_H
#include <Arduboy2.h>

class GameOver {
  private:
  Arduboy2 arduboy;
  
  public:
    GameOver();
    ~GameOver();
    void Draw(const unsigned char*);
};


//Creator
GameOver::GameOver(){
  
}

//Destructor
GameOver::~GameOver(){
  // Rockbox: not deleted here: it is a global, destroyed when the game ends
}

//~Draws~
void GameOver::Draw(const unsigned char* sprite){
  Sprites::drawSelfMasked(89,15,sprite,0);
}

#endif
