#pragma once
#include <stdint.h>

// A visit starts only after a stable, valid background with live NO_CAT.
// Both timers are unsigned so they continue to work at millis() rollover.
struct ClearWindow {
  bool active=false;
  uint32_t since=0;
  void reset() { active=false; }
  bool check(bool clear,uint32_t now,uint32_t hold) {
    if(!clear) { reset(); return false; }
    if(!active) { active=true; since=now; }
    return now-since>=hold;
  }
};
inline bool newCatVisit(bool newFrame,bool cat,bool linkLive,uint32_t dwell,uint32_t hold) {
  return newFrame && cat && linkLive && dwell>=hold;
}
