#include "ServoGate.h"
#include "FeederConfig.h"

bool ServoGate::begin(uint16_t closeUs) {
  attached_ = ledcAttach(pin_, 50, 16);
  if (!attached_) return false;
  return commandPulse(closeUs);
}

bool ServoGate::commandPulse(uint16_t pulseUs) {
  if (!attached_ || pulseUs < FeederConfig::SERVO_MIN_US || pulseUs > FeederConfig::SERVO_MAX_US) return false;
  // 50 Hz period = 20,000 us; 16-bit duty is 0..65,535.
  const uint32_t duty = (static_cast<uint32_t>(pulseUs) * 65535UL) / 20000UL;
  return ledcWrite(pin_, duty);
}
