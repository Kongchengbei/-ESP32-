#pragma once
#include <Arduino.h>

class Hx711Reader {
 public:
  Hx711Reader(uint8_t doutPin, uint8_t sckPin) : dout_(doutPin), sck_(sckPin) {}
  void begin();
  bool ready() const;
  bool readRaw(int32_t &raw);
 private:
  uint8_t dout_;
  uint8_t sck_;
};
