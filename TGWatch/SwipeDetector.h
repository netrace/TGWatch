#pragma once
#include <stdint.h>
#include <stdlib.h>

class SwipeDetector {
public:
  // Returns -1/1 once per horizontal gesture; tapping and vertical scrolling do not switch.
  int sample(bool down,int x,int y,uint32_t now) {
    if (!down) { tracking=false; fired=false; return 0; }
    if (!tracking) { tracking=true; fired=false; startX=x; startY=y; began=now; return 0; }
    if (fired) return 0;
    int dx=x-startX, dy=y-startY;
    uint32_t elapsed=now-began;
    if (elapsed>1500 || abs(dy)>40) { fired=true; return 0; }
    if (elapsed>=30 && abs(dx)>=50 && abs(dx)>abs(dy)*2) {
      fired=true; return dx<0?-1:1;
    }
    return 0;
  }
private:
  bool tracking=false,fired=false;
  int startX=0,startY=0;
  uint32_t began=0;
};
