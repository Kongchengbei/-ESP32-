#pragma once
#include "config.h"
#include <math.h>

// Only D17 is sampled. A missing/failed D16 never holds up this scale.
class HxBowl {
  portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
  int32_t bank[5]={};
  uint8_t idx=0, n=0;
  uint32_t at=0;
  static int32_t decode(uint32_t v) {
    return (v&0x800000u)?int32_t(v)-0x1000000:int32_t(v);
  }
public:
  void begin() {
    pinMode(HX_CLK,OUTPUT); digitalWrite(HX_CLK,LOW);
    pinMode(DISPENSE_DT,INPUT_PULLUP);
  }
  void resetWindow() { idx=0; n=0; }
  void poll() {
    if(digitalRead(DISPENSE_DT)) return;
    if(n && millis()-at>=450) resetWindow(); // Do not mix readings across a lost-data interval.
    uint32_t raw=0;
    portENTER_CRITICAL(&mux);
    for(uint8_t i=0;i<25;++i) {
      digitalWrite(HX_CLK,HIGH); delayMicroseconds(1);
      if(i<24) raw=(raw<<1)|digitalRead(DISPENSE_DT);
      digitalWrite(HX_CLK,LOW); delayMicroseconds(1);
    }
    portEXIT_CRITICAL(&mux);
    if(raw==0x7fffff || raw==0x800000) { resetWindow(); return; }
    bank[idx]=decode(raw);
    idx=(idx+1)%5; if(n<5) ++n;
    at=millis();
  }
  bool fresh() const { return n==5 && millis()-at<450; }
  int32_t mean() const {
    if(!n) return 0;
    int32_t sum=0; for(uint8_t j=0;j<n;++j) sum+=bank[j]; return sum/n;
  }
  bool calibrated() const {
    return validScaleCalibration(DISPENSE_ZERO_RAW,DISPENSE_COUNTS_PER_G);
  }
  float mass() const {
    return calibrated() && fresh() ? gramsFromRaw(mean(),DISPENSE_ZERO_RAW,DISPENSE_COUNTS_PER_G) : NAN;
  }
  bool stable(float grams) const {
    if(!fresh() || !calibrated()) return false;
    int32_t lo=bank[0],hi=lo;
    for(uint8_t j=1;j<5;++j) { if(bank[j]<lo) lo=bank[j]; if(bank[j]>hi) hi=bank[j]; }
    return float(hi-lo)/fabsf(DISPENSE_COUNTS_PER_G)<=grams;
  }
};
