#include "dose_logic.h"
#include "visit_logic.h"
#include <cassert>

int main() {
  assert(delivered(WeighMode::CatchGain,10,13)==3);
  assert(delivered(WeighMode::HopperLoss,100,97)==3);
  assert(delivered(WeighMode::HopperLoss,97,100)==-3);
  assert(batchResult(1,1,3,0.25f)==BatchResult::Continue);
  assert(batchResult(1,3,3,0.25f)==BatchResult::Complete);
  assert(batchResult(1,4,3,0.25f)==BatchResult::Complete);
  assert(batchResult(2,4.1f,3,0.25f)==BatchResult::Complete);
  assert(batchResult(0,1,3,0.25f)==BatchResult::NoFlow);
  assert(batchResult(-1,1,3,0.25f)==BatchResult::WrongDirection);
  assert(batchResult(0.1f,3.1f,3,0.25f)==BatchResult::Complete);
  assert(batchResult(INFINITY,3,3,0.25f)==BatchResult::WrongDirection);
  assert(batchResult(1,-1,3,0.25f)==BatchResult::WrongDirection);
  // Existing food must not count as newly delivered food; compare against the same visit baseline.
  const float baseline=8;
  assert(batchResult(9-baseline,9-baseline,3,0.25f)==BatchResult::Continue);
  assert(batchResult(11-9,11-baseline,3,0.25f)==BatchResult::Complete);
  // Unreliable or eaten/removed food cannot authorize a top-up.
  assert(batchResult(0,2,3,0.25f)!=BatchResult::Continue);
  assert(batchResult(-1,2,3,0.25f)!=BatchResult::Continue);
  assert(!validScaleCalibration(INT32_MIN,100));
  assert(!validScaleCalibration(10,0));
  assert(!validScaleCalibration(10,NAN));
  assert(validScaleCalibration(100000,-400));
  assert(gramsFromRaw(90000,100000,-400)==25);
  assert(gramsFromRaw(100000,100000,-400)==0);
  assert(batchResult(NAN,3,3,0.25f)==BatchResult::WrongDirection);
  assert(batchResult(1,NAN,3,0.25f)==BatchResult::WrongDirection);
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
