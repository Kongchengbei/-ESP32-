#include "hx_bowl.h"
#include <cassert>

uint32_t now=0, sample=100000;
unsigned bits=0, clocks=0;
bool ready=true, clockHigh=false;
uint32_t millis() { return now; }
void pinMode(uint8_t pin,uint8_t) { assert(pin==DISPENSE_DT || pin==HX_CLK); }
int digitalRead(uint8_t pin) {
  assert(pin==17); // Any use of D16, including waiting for its ready line, fails this test.
  if(!clockHigh) return ready?0:1;
  assert(bits<24);
  return (sample>>(23-bits++))&1;
}
void digitalWrite(uint8_t pin,uint8_t value) {
  assert(pin==HX_CLK);
  clockHigh=value==HIGH;
  if(clockHigh) ++clocks;
}
void delayMicroseconds(unsigned) {}
void read(HxBowl& scale,uint32_t raw) {
  sample=raw; bits=clocks=0;
  scale.poll();
  assert(bits==24 && clocks==25);
}

int main() {
  HxBowl scale;
  scale.begin();
  assert(!scale.fresh());
  for(int i=0;i<4;++i) { now+=100; read(scale,100000); assert(!scale.fresh()); }
  now+=100; read(scale,100000);
  assert(scale.fresh() && scale.mean()==100000);
  // The acquisition check also works after the user fills in a valid calibration.
  if(validScaleCalibration(DISPENSE_ZERO_RAW,DISPENSE_COUNTS_PER_G)) {
    assert(scale.calibrated() && isfinite(scale.mass()) && scale.stable(1));
  } else {
    assert(!scale.calibrated() && isnan(scale.mass()) && !scale.stable(1));
  }
  ready=false; bits=clocks=0; scale.poll();
  assert(bits==0 && clocks==0);
  now+=450; assert(!scale.fresh());
  ready=true;
  read(scale,200000); assert(!scale.fresh()); // Old samples discarded after loss of data.
  for(int i=0;i<4;++i) { now+=100; read(scale,200000); }
  assert(scale.fresh() && scale.mean()==200000);
  scale.resetWindow(); assert(!scale.fresh()); // Gate-close flush.
  for(int i=0;i<5;++i) { now+=100; read(scale,0xffff9c); }
  assert(scale.fresh() && scale.mean()==-100); // Signed HX711 output.
  now+=100; read(scale,0x7fffff); assert(!scale.fresh());
  for(int i=0;i<5;++i) { now+=100; read(scale,100000); }
  assert(scale.fresh());
  now+=100; read(scale,0x800000); assert(!scale.fresh());
}
