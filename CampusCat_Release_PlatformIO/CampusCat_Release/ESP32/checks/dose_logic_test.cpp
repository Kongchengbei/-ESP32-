#include "dose_logic.h"
#include "visit_logic.h"
#include <cassert>

int main() {
  assert(delivered(WeighMode::CatchGain,10,13)==3);
  assert(delivered(WeighMode::HopperLoss,100,97)==3);
  assert(delivered(WeighMode::HopperLoss,97,100)==-3);
  // A zero, negative or small settled change still allows another pulse.
  assert(batchResult(-1.04f,12,1,8)==BatchResult::Continue);
  assert(batchResult(0,12,2,8)==BatchResult::Continue);
  assert(batchResult(0.1f,12,3,8)==BatchResult::Continue);
  assert(batchResult(11.99f,12,7,8)==BatchResult::Continue);
  assert(batchResult(11.99f,12,8,8)==BatchResult::Limit);
  assert(batchResult(12,12,8,8)==BatchResult::Complete);
  assert(batchResult(INFINITY,12,1,8)==BatchResult::Invalid);
  assert(batchResult(NAN,12,1,8)==BatchResult::Invalid);
  // Existing food does not count. A stalled batch or a dip below the last
  // reading must not reset the baseline or double-count the next gain.
  const float bowlStart=8;
  const float weights[]={12,12,11,17,20};
  for(uint8_t i=0;i<5;++i)
    assert(batchResult(weights[i]-bowlStart,12,i+1,8)==
           (i==4 ? BatchResult::Complete : BatchResult::Continue));
  assert(batchResult(22-bowlStart,12,1,8)==BatchResult::Complete);
  // A brief impact peak cannot finish the required stable hold.
  StableWeightWindow impact;
  assert(!impact.check(true,35,1000,700,1));
  assert(!impact.check(true,17,1100,700,1));
  assert(!impact.check(true,17.1f,1799,700,1));
  assert(impact.check(true,17,1800,700,1));
  assert(batchResult(17-bowlStart,12,1,8)==BatchResult::Continue);
  assert(!validScaleCalibration(INT32_MIN,100));
  assert(!validScaleCalibration(10,0));
  assert(!validScaleCalibration(10,NAN));
  assert(validScaleCalibration(100000,-400));
  assert(gramsFromRaw(90000,100000,-400)==25);
  assert(gramsFromRaw(100000,100000,-400)==0);
  StableWeightWindow weight;
  assert(!weight.check(true,10,1000,700,1));
  assert(!weight.check(true,10.2f,1699,700,1));
  assert(weight.check(true,10.3f,1700,700,1));
  assert(!weight.check(false,10,1701,700,1));
  assert(!weight.check(true,10,1800,700,1));
  assert(!weight.check(true,NAN,2500,700,1));
  assert(!weight.check(true,10,2600,700,1));
  assert(!weight.check(true,10.8f,3000,700,1));
  assert(!weight.check(true,11.6f,3300,700,1)); // Slow drift must restart the hold.
  assert(!weight.check(true,11.7f,3999,700,1));
  assert(weight.check(true,11.6f,4000,700,1));
  weight.reset();
  assert(!weight.check(true,11,UINT32_MAX-500,700,1));
  assert(weight.check(true,11,199,700,1));
  ClearWindow window;
  assert(!window.check(true,1000,700));
  assert(!window.check(true,1699,700));
  assert(window.check(true,1700,700));
  assert(!window.check(false,1701,700));
  assert(!window.check(true,1800,700));
  assert(!window.check(false,2500,700));
  assert(!window.check(true,UINT32_MAX-500,700));
  assert(window.check(true,199,700));
  CatVisitGate visit;
  const auto frame=[&visit](bool cat,uint32_t now) { visit.frame(cat,now,1600,700,1200); };
  frame(true,1000);
  assert(!visit.take(1000,1200));
  assert(!visit.take(2199,1200)); // One CAT frame cannot qualify by waiting.
  frame(true,2200); // Offline gap restarts confirmation.
  frame(true,3000);
  frame(false,3700); // An intervening NO_CAT restarts confirmation.
  frame(true,3800);
  frame(true,4600);
  assert(!visit.take(5400,1200)); // Need a new CAT frame to finish the hold.
  frame(true,5400);
  assert(visit.take(5400,1200)); // First cat need not leave before feeding.
  frame(true,6200);
  frame(true,7000);
  frame(true,7800);
  assert(!visit.take(7800,1200)); // Same cat cannot trigger another cycle.
  visit.resetWindow(); // Sensor recovery must not release the consumed latch.
  frame(true,9000);
  frame(true,9800);
  frame(true,10600);
  assert(!visit.take(10600,1200));
  frame(false,11000);
  frame(false,12200); // Missing link cannot count as a continuous clear scene.
  assert(!visit.armed);
  frame(false,12900);
  assert(visit.armed);
  frame(true,13000);
  frame(true,13800);
  frame(true,14600);
  assert(visit.take(14600,1200));
  // All confirmation and rearm windows also span millis() rollover.
  CatVisitGate wrap;
  wrap.frame(true,UINT32_MAX-1000,1600,700,1200);
  wrap.frame(true,UINT32_MAX-200,1600,700,1200);
  wrap.frame(true,599,1600,700,1200);
  assert(wrap.take(599,1200));
  wrap.frame(false,700,1600,700,1200);
  wrap.frame(false,1400,1600,700,1200);
  assert(wrap.armed);
}
