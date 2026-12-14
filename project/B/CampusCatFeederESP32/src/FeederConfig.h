#pragma once
#include <Arduino.h>

namespace FeederConfig {
constexpr uint8_t HX_DOUT_PIN = 32;
constexpr uint8_t HX_SCK_PIN = 33;
constexpr uint8_t HUSKY_RX_PIN = 16; // HUSKYLENS TX -> ESP32 RX
constexpr uint8_t HUSKY_TX_PIN = 17; // HUSKYLENS RX <- ESP32 TX
constexpr uint8_t SERVO_PIN = 26;
constexpr uint8_t ARM_BUTTON_PIN = 27; // momentary NO button from GPIO27 to GND
constexpr uint32_t USB_BAUD = 115200;
constexpr uint32_t HUSKY_BAUD = 9600;

// Bench-adjust these values for the actual linkage; do not use endpoints blindly.
constexpr uint16_t SERVO_CLOSED_US = 900;
constexpr uint16_t SERVO_OPEN_US = 1650;
constexpr uint16_t SERVO_MIN_US = 500;
constexpr uint16_t SERVO_MAX_US = 2400;
constexpr uint32_t MAX_OPEN_MS = 500;
constexpr uint32_t MAX_TOTAL_OPEN_MS_BOOT = 2000;
constexpr uint8_t MAX_FEEDS_BOOT = 4;
constexpr uint8_t MAX_SERVO_TRANSITIONS_BOOT = 10;
constexpr uint32_t FEED_COOLDOWN_MS = 120000;
constexpr uint32_t HUSKY_POLL_MS = 250;
constexpr uint32_t HUSKY_RETRY_MS = 5000;
constexpr uint32_t BUTTON_DEBOUNCE_MS = 40;
constexpr uint32_t BUTTON_ARM_HOLD_MS = 2000;
constexpr uint32_t BUTTON_SHORT_PRESS_MAX_MS = 1000;
constexpr uint8_t CAT_CONFIRM_POLLS = 3;
constexpr uint8_t MAX_HUSKY_FAILURES = 3;
constexpr uint32_t WEIGHT_STALE_MS = 2000;
constexpr uint32_t WEIGHT_SAMPLE_MS = 250;
constexpr uint8_t STABLE_SAMPLES = 5;
constexpr float STABLE_SPAN_G = 3.0f;
constexpr float BOWL_FULL_THRESHOLD_G = 40.0f;
constexpr float MIN_BOWL_WEIGHT_G = -20.0f;
constexpr float MIN_DELIVERY_G = 1.0f;
constexpr float MAX_DELIVERY_G = 30.0f;
constexpr float MAX_BOWL_WEIGHT_G = 1000.0f;
constexpr uint32_t VERIFY_TIMEOUT_MS = 12000;
}
