#pragma once
#include <stdint.h>

// Unsigned timers continue to work at millis() rollover.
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
// Require repeated live CAT frames, then latch until repeated live NO_CAT frames.
// A link interruption resets timing but cannot rearm an already consumed visit.
struct CatVisitGate {
  bool armed=true, seen=false, qualified=false;
  uint32_t lastFrame=0;
  ClearWindow catWindow, clearWindow;
  void resetWindow() {
    seen=false; qualified=false; catWindow.reset(); clearWindow.reset();
  }
  void expire(uint32_t now,uint32_t freshness) {
    if(seen && now-lastFrame>=freshness) resetWindow();
  }
  void frame(bool cat,uint32_t now,uint32_t catHold,uint32_t clearHold,uint32_t freshness) {
    expire(now,freshness);
    seen=true; lastFrame=now;
    if(!armed) {
      if(clearWindow.check(!cat,now,clearHold)) armed=true;
      catWindow.reset(); qualified=false;
      return;
    }
    clearWindow.reset();
    qualified=catWindow.check(cat,now,catHold);
  }
  bool take(uint32_t now,uint32_t freshness) {
    expire(now,freshness);
    if(!armed || !qualified) return false;
    armed=false; resetWindow(); return true;
  }
};
