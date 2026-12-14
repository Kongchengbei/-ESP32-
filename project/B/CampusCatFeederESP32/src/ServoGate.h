#pragma once
#include <Arduino.h>

class ServoGate {
 public:
  explicit ServoGate(uint8_t pin) : pin_(pin), attached_(false) {}
  bool begin(uint16_t closeUs);
  bool commandPulse(uint16_t pulseUs);
 private:
  uint8_t pin_;
  bool attached_;
};
