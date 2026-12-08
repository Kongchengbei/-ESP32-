#pragma once
#include <Arduino.h>
#include "dose_logic.h"
#include <stdint.h>

// Legacy pin names retained: only DISPENSE_DT (D17) is read, as the food bowl.
// BOWL_DT (D16) is unused; the hopper scale can be disconnected.
constexpr uint8_t SERVO_PIN=4, BOWL_DT=16, DISPENSE_DT=17, HX_CLK=18, I2C_SDA=21, I2C_SCL=22;

// Measure with the empty fixtures installed. Do not use boot-time auto-tare.
constexpr int32_t HX_ZERO_UNSET=INT32_MIN;
constexpr int32_t BOWL_ZERO_RAW=HX_ZERO_UNSET;     // legacy D16 calibration; unused
constexpr int32_t DISPENSE_ZERO_RAW=HX_ZERO_UNSET; // D17 raw_dispense with the final empty bowl installed
constexpr float BOWL_COUNTS_PER_G=730.5f;            // (loaded_raw - empty_raw) / grams, signed
// Measured delta 8766.5 counts, using bracketed empty medians; gram accuracy unverified.
// Recalibrate with a known mass; final empty-bowl zero above remains UNSET.
constexpr float DISPENSE_COUNTS_PER_G=730.5f;
constexpr WeighMode DISPENSE_MODE=WeighMode::Unset; // legacy setting; D17 always measures bowl gain

#if defined(CAMPUSCAT_DRY_RUN)
constexpr bool ENABLE_GATE=false;
#else
constexpr bool ENABLE_GATE=true;
#endif
constexpr uint16_t CLOSE_US=900, OPEN_US=1500; // fill with measured positions from servocheck
constexpr uint16_t GATE_OPEN_MS=250;
constexpr uint16_t NEAR_MM=2000, CLEAR_MM=2100, CLEAR_MAX_MM=3500;
static_assert(NEAR_MM<CLEAR_MM && CLEAR_MM<=CLEAR_MAX_MM,"invalid ToF thresholds");
constexpr uint16_t BOOT_SETTLE_MS=2000;
constexpr uint16_t NEAR_HOLD_MS=1600, CLEAR_HOLD_MS=700;
constexpr uint32_t LEAVE_TIMEOUT_MS=20000;
constexpr float TARGET_G=3.0f, DOSE_MARGIN_G=1.0f, BOWL_MAX_G=25.0f;
constexpr float MIN_BATCH_G=0.25f, DISPENSE_STABLE_G=0.6f, BOWL_STABLE_G=1.0f;
constexpr uint8_t MAX_BATCHES=8;
constexpr uint16_t BOWL_SETTLE_MIN_MS=1000, BOWL_STABLE_HOLD_MS=700;
constexpr uint16_t BOWL_SETTLE_TIMEOUT_MS=5000;
constexpr uint32_t COOLDOWN_MS=60UL*60UL*1000UL;
constexpr uint16_t BENCH_BUDGET_TENTHS=120; // 12.0 g; charge target + margin before opening
constexpr uint8_t TOF_ADDRESS=0x29, OLED_ADDRESS=0x3c;
