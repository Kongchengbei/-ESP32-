#include "Hx711Reader.h"

void Hx711Reader::begin() {
  pinMode(dout_, INPUT);
  pinMode(sck_, OUTPUT);
  digitalWrite(sck_, LOW);
}

bool Hx711Reader::ready() const { return digitalRead(dout_) == LOW; }

bool Hx711Reader::readRaw(int32_t &raw) {
  if (!ready()) return false;
  uint32_t value = 0;
  noInterrupts();
  for (uint8_t i = 0; i < 24; ++i) {
    digitalWrite(sck_, HIGH);
    delayMicroseconds(1);
    value = (value << 1) | (digitalRead(dout_) ? 1U : 0U);
    digitalWrite(sck_, LOW);
    delayMicroseconds(1);
  }
  // One additional pulse selects channel A, gain 128 for the next conversion.
  digitalWrite(sck_, HIGH);
  delayMicroseconds(1);
  digitalWrite(sck_, LOW);
  interrupts();
  if (value & 0x800000UL) value |= 0xFF000000UL;
  raw = static_cast<int32_t>(value);
  return true;
}
