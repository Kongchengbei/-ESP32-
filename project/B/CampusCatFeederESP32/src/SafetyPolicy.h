#pragma once
#include <stdint.h>

namespace SafetyPolicy {
enum class ButtonRelease : uint8_t { IGNORE, STOP, ARM };
inline bool elapsedAtLeast(uint32_t now, uint32_t since, uint32_t duration) {
  return static_cast<uint32_t>(now - since) >= duration;
}
inline bool configCommandAllowed(bool feedActive) { return !feedActive; }
inline bool buttonReleasedForArm(bool debouncedReleased, bool rawReleased) {
  return debouncedReleased && rawReleased;
}
inline bool bowlWeightInSoftwareRange(float grams, float minGrams, float maxGrams) {
  return grams >= minGrams && grams <= maxGrams;
}
inline bool deliveryDeltaAccepted(float grams, float minGrams, float maxGrams) {
  return grams >= minGrams && grams <= maxGrams;
}
inline ButtonRelease buttonReleaseAction(uint32_t heldMs, uint32_t armHoldMs, uint32_t stopMaxMs) {
  if (heldMs >= armHoldMs) return ButtonRelease::ARM;
  if (heldMs < stopMaxMs) return ButtonRelease::STOP;
  return ButtonRelease::IGNORE;
}
}
