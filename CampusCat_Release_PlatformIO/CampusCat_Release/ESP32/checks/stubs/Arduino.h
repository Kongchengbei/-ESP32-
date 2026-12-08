#pragma once
#include <stdint.h>

constexpr uint8_t INPUT_PULLUP=2, OUTPUT=3, LOW=0, HIGH=1;
using portMUX_TYPE=int;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
uint32_t millis();
void pinMode(uint8_t pin,uint8_t mode);
int digitalRead(uint8_t pin);
void digitalWrite(uint8_t pin,uint8_t value);
void delayMicroseconds(unsigned us);
