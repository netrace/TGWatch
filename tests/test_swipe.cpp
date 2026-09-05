#include <cassert>
#include <iostream>
#include "SwipeDetector.h"
int main() {
  SwipeDetector s;
  assert(s.sample(true,20,80,0)==0);
  assert(s.sample(true,40,82,40)==0);
  assert(s.sample(true,90,85,100)==1);
  assert(s.sample(true,180,80,200)==0); // one switch, even when finger keeps moving
  s.sample(false,0,0,220);
  s.sample(true,270,80,300);
  assert(s.sample(true,200,77,400)==-1);
  s.sample(false,0,0,500);
  s.sample(true,100,30,600);
  assert(s.sample(true,110,100,700)==0); // vertical gesture
  assert(s.sample(true,240,100,800)==0);
  s.sample(false,0,0,900);
  s.sample(true,100,80,1000);
  assert(s.sample(true,105,82,1050)==0); // tap/jitter
  s.sample(false,0,0,1100);
  s.sample(true,100,80,1200);
  assert(s.sample(true,180,80,2800)==0); // old contact must not fire later
  s.sample(false,0,0,2900);
  s.sample(true,100,80,0xFFFFFFF0u);
  assert(s.sample(true,180,80,70)==1); // millis wrap
  std::cout<<"PASS swipe in both directions, one switch per gesture, release, tap, vertical, timeout, timer wrap\n";
}
