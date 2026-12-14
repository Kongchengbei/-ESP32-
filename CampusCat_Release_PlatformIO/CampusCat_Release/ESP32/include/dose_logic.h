#pragma once
#include <stdint.h>
#include <math.h>

inline bool validScaleCalibration(int32_t zero,float gain) {
  return zero> -8388608 && zero<8388607 && isfinite(gain) && fabsf(gain)>0.001f;
}
inline float gramsFromRaw(int32_t raw,int32_t zero,float signedGain) {
  return (raw-zero)/signedGain;
}

enum class WeighMode { Unset, CatchGain, HopperLoss };
inline float delivered(WeighMode mode,float before,float after) {
  return mode==WeighMode::HopperLoss ? before-after : after-before;
}
enum class BatchResult { Invalid, Complete, Limit, Continue };
// Only the settled gain since the first opening counts toward the dose.
inline BatchResult batchResult(float total,float target,uint8_t batches,uint8_t limit) {
  if(!isfinite(total) || !isfinite(target)) return BatchResult::Invalid;
  if(total>=target) return BatchResult::Complete;
  return batches>=limit ? BatchResult::Limit : BatchResult::Continue;
}

// Require a whole stable interval, including the drift of the averaged readings.
struct StableWeightWindow {
  bool active=false;
  uint32_t since=0;
  float low=0, high=0;
  void reset() { active=false; }
  bool check(bool stable,float value,uint32_t now,uint32_t hold,float tolerance) {
    if(!stable || !isfinite(value)) { reset(); return false; }
    if(!active) { active=true; since=now; low=high=value; }
    if(value<low) low=value;
    if(value>high) high=value;
    if(high-low>tolerance) { since=now; low=high=value; }
    return now-since>=hold;
  }
};
