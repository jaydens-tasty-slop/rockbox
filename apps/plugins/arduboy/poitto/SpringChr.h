#include "MapChr.h"
#include "AChr.h"
#include "MyChr.h"

#ifndef SpringChr_h
#define SpringChr_h

class SpringChr : public MapChr
{
  public:
  AChr* hitChrs[8]; // memory, every character can stand here
  byte hitChrsIndex = 0;
  MyChr* myChr;

  SpringChr(byte px, byte py, byte pw, byte ph, MyChr* myChr);
  virtual void init();
  virtual void draw();
  virtual void hitY(AChr* target);
  void addHitChrs(AChr* target);
  virtual void preMove();
  virtual void postMove();

};

#endif
