#pragma once
#include "config.h"

constexpr uint8_t SERVO_CHANNEL = 0;
constexpr uint16_t MIN_SERVO_US = 900, MAX_SERVO_US = 2100;
inline bool validUs(uint16_t us) { return us >= MIN_SERVO_US && us <= MAX_SERVO_US; }
inline uint32_t servoDuty(uint16_t us) { return (uint32_t(us) * 65536u + 10000u) / 20000u; }
inline void writeServoUs(uint16_t us)
{
	if (validUs(us))
		ledcWrite(SERVO_CHANNEL, servoDuty(us));
}
inline bool startServo(uint16_t us)
{
	if (!validUs(us) || ledcSetup(SERVO_CHANNEL, 50, 16) <= 0)
		return false;
	writeServoUs(us);
	ledcAttachPin(SERVO_PIN, SERVO_CHANNEL);
	return true;
}
