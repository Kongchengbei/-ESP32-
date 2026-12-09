#include <Arduino.h>
#include <Preferences.h>
#include "src/HUSKYLENS/HUSKYLENS.h"
#include "src/FeederConfig.h"
#include "src/Hx711Reader.h"
#include "src/ServoGate.h"
#include "src/SafetyPolicy.h"

using namespace FeederConfig;

enum class State : uint8_t { LOCKED, DISARMED, ARMED, OPENING, VERIFYING, COOLING, FAULT };
struct Settings {
  bool calibrated = false;
  int32_t zeroRaw = 0;
  float countsPerGram = 0.0f;
  uint8_t catId = 0;
};

Preferences prefs;
Settings settings;
Hx711Reader scale(HX_DOUT_PIN, HX_SCK_PIN);
ServoGate gate(SERVO_PIN);
HUSKYLENS husky;
State state = State::LOCKED;
bool armedByUser = false;
bool gateOpen = false;
bool huskyReady = false;
bool servoReady = false;
bool observeMode = false;
bool faultLatched = false;
int32_t rawNow = 0;
float weightNowG = NAN;
uint32_t lastWeightAt = 0, lastHuskyPoll = 0, lastStableSample = 0;
uint32_t lastHuskyRetry = 0;
uint32_t stateSince = 0, lastFeedAt = 0, totalOpenMsBoot = 0;
uint32_t feedOpenAt = 0;
uint16_t servoTransitions = 0;
uint8_t feedsBoot = 0, huskyFailures = 0, catHits = 0, stableCount = 0;
float weightBeforeFeed = NAN;
float weightWindow[STABLE_SAMPLES];
uint8_t weightWindowCount = 0, weightWindowPos = 0;
String serialLine;
bool buttonRawReleased = true, buttonStableReleased = true;
bool buttonSawPress = false;
uint32_t buttonRawChangedAt = 0, buttonPressedAt = 0;

const char *stateName(State s) {
  switch (s) {
    case State::LOCKED: return "LOCKED";
    case State::DISARMED: return "DISARMED";
    case State::ARMED: return "ARMED";
    case State::OPENING: return "OPENING";
    case State::VERIFYING: return "VERIFYING";
    case State::COOLING: return "COOLING";
    case State::FAULT: return "FAULT";
  }
  return "?";
}

void logLine(const String &s) { Serial.printf("[%lu] %s\n", millis(), s.c_str()); }
void persistSettings() {
  prefs.putBool("cal", settings.calibrated);
  prefs.putInt("zero", settings.zeroRaw);
  prefs.putFloat("scale", settings.countsPerGram);
  prefs.putUChar("cat", settings.catId);
}
void loadSettings() {
  settings.calibrated = prefs.getBool("cal", false);
  settings.zeroRaw = prefs.getInt("zero", 0);
  settings.countsPerGram = prefs.getFloat("scale", 0.0f);
  settings.catId = prefs.getUChar("cat", 0);
  if (!isfinite(settings.countsPerGram) || fabsf(settings.countsPerGram) < 0.01f) settings.calibrated = false;
}
bool weightFresh() { return lastWeightAt != 0 && millis() - lastWeightAt <= WEIGHT_STALE_MS && isfinite(weightNowG); }
void requestClosed() {
  const bool wasOpen = gateOpen;
  if (gateOpen) {
    totalOpenMsBoot += millis() - feedOpenAt;
    gateOpen = false;
  }
  // Closing is a safety action and always overrides the open-transition budget.
  if (!gate.commandPulse(SERVO_CLOSED_US)) logLine("ERROR servo close command failed");
  if (wasOpen && servoTransitions < MAX_SERVO_TRANSITIONS_BOOT) ++servoTransitions;
}
void enterFault(const String &reason) {
  requestClosed();
  faultLatched = true;
  armedByUser = false;
  catHits = 0;
  state = State::FAULT;
  stateSince = millis();
  logLine("FAULT: " + reason);
}
bool prerequisites(String &why) {
  if (!SafetyPolicy::buttonReleasedForArm(buttonStableReleased, digitalRead(ARM_BUTTON_PIN) == HIGH)) {
    why = "release the physical arm/stop button before arming"; return false;
  }
  if (!settings.calibrated) { why = "scale not calibrated; use tare then cal <known_grams>"; return false; }
  if (settings.catId == 0) { why = "cat class ID unset; use catid <learned_ID>"; return false; }
  if (!huskyReady) { why = "HUSKYLENS UART not responding"; return false; }
  if (!weightFresh()) { why = "HX711 weight is stale/unavailable"; return false; }
  if (!servoReady) { why = "servo PWM is unavailable"; return false; }
  return true;
}
void printStatus() {
  Serial.printf("state=%s armed=%s fault=%s calibration=%s zero_raw=%ld counts_per_g=%.4f cat_id=%u husky=%s weight=",
    stateName(state), armedByUser ? "yes" : "no", faultLatched ? "yes" : "no", settings.calibrated ? "yes" : "no",
    static_cast<long>(settings.zeroRaw), settings.countsPerGram, settings.catId, huskyReady ? "ok" : "down");
  if (weightFresh()) Serial.printf("%.1f g", weightNowG); else Serial.print("stale");
  Serial.printf(" feeds_boot=%u/%u total_open_ms=%lu servo_transitions=%u/%u\n", feedsBoot, MAX_FEEDS_BOOT,
    static_cast<unsigned long>(totalOpenMsBoot), servoTransitions, MAX_SERVO_TRANSITIONS_BOOT);
}
void addWeightSample(float g) {
  weightWindow[weightWindowPos] = g;
  weightWindowPos = (weightWindowPos + 1) % STABLE_SAMPLES;
  if (weightWindowCount < STABLE_SAMPLES) ++weightWindowCount;
    if (weightWindowCount == STABLE_SAMPLES) {
    float lo = weightWindow[0], hi = lo;
    for (uint8_t i = 1; i < STABLE_SAMPLES; ++i) { lo = min(lo, weightWindow[i]); hi = max(hi, weightWindow[i]); }
    if (hi - lo <= STABLE_SPAN_G) { if (stableCount < 255) ++stableCount; } else stableCount = 0;
  }
}
bool stableWeight() { return weightWindowCount == STABLE_SAMPLES && stableCount >= 2; }
bool huskySeesCat() {
  if (!husky.request()) {
    if (huskyFailures < 255) ++huskyFailures;
    logLine("HUSKYLENS request failed");
    if (huskyFailures >= MAX_HUSKY_FAILURES) { huskyReady = false; enterFault("HUSKYLENS communication lost"); }
    return false;
  }
  huskyFailures = 0;
  int available = husky.available();
  bool match = false;
  while (available-- > 0) {
    HUSKYLENSResult result = husky.read();
    if (result.ID == settings.catId) match = true;
  }
  return match;
}
void startFeed() {
  if (feedsBoot >= MAX_FEEDS_BOOT) { enterFault("per-boot feed limit reached"); return; }
  if (totalOpenMsBoot >= MAX_TOTAL_OPEN_MS_BOOT) { enterFault("per-boot gate-open time limit reached"); return; }
  if (servoTransitions + 2 > MAX_SERVO_TRANSITIONS_BOOT) { enterFault("servo transition limit reached"); return; }
  if (!weightFresh() || !stableWeight()) { enterFault("weight is unavailable or unstable before opening"); return; }
  if (!SafetyPolicy::bowlWeightInSoftwareRange(weightNowG, MIN_BOWL_WEIGHT_G, MAX_BOWL_WEIGHT_G)) { enterFault("bowl weight outside calibrated software range"); return; }
  if (weightNowG >= BOWL_FULL_THRESHOLD_G) {
    catHits = 0;
    state = State::COOLING;
    stateSince = millis();
    lastFeedAt = millis();
    logLine("feed inhibited: bowl already at/above configured threshold");
    return;
  }
  weightBeforeFeed = weightNowG;
  stableCount = 0; weightWindowCount = 0; weightWindowPos = 0;
  if (!gate.commandPulse(SERVO_OPEN_US)) { enterFault("servo open command failed"); return; }
  ++servoTransitions;
  gateOpen = true;
  feedOpenAt = millis();
  ++feedsBoot;
  state = State::OPENING;
  stateSince = millis();
  catHits = 0;
  logLine("gate opened for bounded dispensing; pre-feed bowl weight=" + String(weightBeforeFeed, 1) + " g");
}
void handleCommand(String line) {
  line.trim(); line.toLowerCase();
  const bool feedActive = state == State::OPENING || state == State::VERIFYING;
  if (!SafetyPolicy::configCommandAllowed(feedActive) &&
      (line == "arm" || line == "resetfault" || line == "tare" || line.startsWith("cal ") || line.startsWith("catid "))) {
    logLine("command refused while opening or verifying; close/verification has priority");
    return;
  }
  if (line == "help") {
    logLine("commands: help | status | observe [off] | tare | cal <known_grams> | catid <1..255> | arm | disarm | resetfault");
  } else if (line == "status") printStatus();
  else if (line == "observe") {
    if (armedByUser || faultLatched) logLine("observe refused while armed or fault-locked");
    else { observeMode = true; logLine("read-only observation enabled; no feed action is possible in this mode"); }
  } else if (line == "observe off") { observeMode = false; logLine("read-only observation stopped"); }
  else if (line == "disarm") {
    const bool interrupted = gateOpen || state == State::OPENING || state == State::VERIFYING;
    armedByUser = false; catHits = 0;
    if (interrupted) enterFault("serial stop interrupted a feed cycle");
    else if (!faultLatched) state = State::DISARMED;
    logLine("disarmed");
  }
  else if (line == "arm") {
    String why;
    if (faultLatched) logLine("arm refused: fault latched; use resetfault after correcting cause");
    else if (!prerequisites(why)) logLine("arm refused: " + why);
    else { armedByUser = true; state = State::ARMED; catHits = 0; logLine("ARMED for this boot only"); }
  } else if (line == "resetfault") {
    if (gateOpen) requestClosed();
    if (lastWeightAt == 0 || millis() - lastWeightAt > WEIGHT_STALE_MS) logLine("reset refused: HX711 data not fresh");
    else { faultLatched = false; armedByUser = false; state = State::DISARMED; huskyFailures = 0; logLine("fault cleared; still disarmed, issue arm explicitly"); }
  } else if (line == "tare") {
    if (gateOpen) { logLine("tare refused while gate open"); return; }
    int32_t raw;
    if (!scale.readRaw(raw)) { logLine("tare failed: HX711 not ready; retry when bowl is empty and stable"); return; }
    settings.zeroRaw = raw; settings.calibrated = false; settings.countsPerGram = 0;
    persistSettings(); weightWindowCount = 0; lastWeightAt = 0;
    armedByUser = false; if (!faultLatched) state = State::LOCKED;
    logLine("tare saved; now place a known mass and issue cal <grams>");
  } else if (line.startsWith("cal ")) {
    const float grams = line.substring(4).toFloat();
    int32_t raw;
    if (gateOpen) { logLine("cal refused while gate open"); return; }
    if (grams <= 0 || grams > 1000 || !scale.readRaw(raw)) { logLine("cal failed: use cal <known_mass_g> with HX711 ready"); return; }
    const float scaleValue = static_cast<float>(raw - settings.zeroRaw) / grams;
    if (!isfinite(scaleValue) || fabsf(scaleValue) < 0.01f) { logLine("cal failed: implausible reading; check wiring and tare"); return; }
    settings.countsPerGram = scaleValue; settings.calibrated = true; persistSettings();
    weightWindowCount = 0; lastWeightAt = 0; armedByUser = false; if (!faultLatched) state = State::DISARMED;
    logLine("calibration saved to NVS; counts_per_g=" + String(settings.countsPerGram, 4) + " (must be verified with independent masses)");
  } else if (line.startsWith("catid ")) {
    const int id = line.substring(6).toInt();
    if (id < 1 || id > 255) { logLine("catid refused: expected learned class ID 1..255"); return; }
    settings.catId = static_cast<uint8_t>(id); persistSettings();
    armedByUser = false; if (!faultLatched) state = State::DISARMED;
    logLine("cat ID saved; ensure this ID is the cat class learned on HUSKYLENS, then use arm");
  } else if (line.length()) logLine("unknown command; send help");
}
void pollSerial() {
  uint8_t byteBudget = 32;
  while (Serial.available() && byteBudget-- > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') { if (serialLine.length()) { handleCommand(serialLine); serialLine = ""; } }
    else if (serialLine.length() < 80) serialLine += c;
  }
}
void attemptHuskyConnect() {
  if (millis() - lastHuskyRetry < HUSKY_RETRY_MS) return;
  lastHuskyRetry = millis();
  huskyReady = husky.begin(Serial2);
  if (huskyReady) huskyReady = husky.writeAlgorithm(ALGORITHM_OBJECT_RECOGNITION);
  if (huskyReady) {
    huskyFailures = 0;
    logLine("HUSKYLENS connected; Object Recognition mode requested. Confirm this mode and learned cat ID on device.");
  } else logLine("HUSKYLENS reconnect/mode request failed; feeder remains disarmed");
}
void pollArmButton() {
  const bool releasedNow = digitalRead(ARM_BUTTON_PIN) == HIGH;
  if (releasedNow != buttonRawReleased) { buttonRawReleased = releasedNow; buttonRawChangedAt = millis(); }
  if (buttonRawReleased == buttonStableReleased || millis() - buttonRawChangedAt < BUTTON_DEBOUNCE_MS) return;
  buttonStableReleased = buttonRawReleased;
  if (!buttonStableReleased) {
    buttonSawPress = true;
    buttonPressedAt = millis();
    const bool interrupted = gateOpen || state == State::OPENING || state == State::VERIFYING;
    armedByUser = false; catHits = 0;
    if (gateOpen) requestClosed();
    if (interrupted) enterFault("physical stop button interrupted a feed cycle");
    else if (!faultLatched) state = State::DISARMED;
    logLine("physical button pressed: feeder disarmed immediately");
  } else {
    if (!buttonSawPress) return; // A button held during power-up cannot arm the feeder.
    buttonSawPress = false;
    const uint32_t heldMs = millis() - buttonPressedAt;
    const SafetyPolicy::ButtonRelease action = SafetyPolicy::buttonReleaseAction(heldMs, BUTTON_ARM_HOLD_MS, BUTTON_SHORT_PRESS_MAX_MS);
    if (action == SafetyPolicy::ButtonRelease::ARM) {
      String why;
      if (faultLatched) logLine("button arm refused: fault latched; clear with resetfault after inspection");
      else if (!prerequisites(why)) logLine("button arm refused: " + why);
      else { armedByUser = true; catHits = 0; state = State::ARMED; logLine("long press accepted: ARMED for this boot"); }
    } else if (action == SafetyPolicy::ButtonRelease::STOP) logLine("short press: stopped and remains disarmed");
    else logLine("button held 1-2 seconds: stopped and remains disarmed; hold at least 2 seconds to arm");
  }
}
void pollScale() {
  if (millis() - lastWeightAt < WEIGHT_SAMPLE_MS) return;
  int32_t raw;
  if (scale.readRaw(raw)) {
    rawNow = raw; lastWeightAt = millis();
    if (settings.calibrated) { weightNowG = (static_cast<float>(rawNow - settings.zeroRaw) / settings.countsPerGram); addWeightSample(weightNowG); }
  }
}
void pollObserve() {
  if (!observeMode || armedByUser || faultLatched || !huskyReady || millis() - lastHuskyPoll < HUSKY_POLL_MS) return;
  lastHuskyPoll = millis();
  if (!husky.request()) {
    huskyReady = false;
    logLine("observe: HUSKYLENS request failed; scheduled reconnect, remains disarmed");
    return;
  }
  int count = husky.available();
  if (count == 0) logLine("observe: no result");
  while (count-- > 0) {
    HUSKYLENSResult result = husky.read();
    Serial.printf("[%lu] observe id=%d x=%d y=%d width=%d height=%d\n", millis(), result.ID,
      result.xCenter, result.yCenter, result.width, result.height);
  }
}
void serviceGateDeadline() {
  if (!gateOpen || !SafetyPolicy::elapsedAtLeast(millis(), feedOpenAt, MAX_OPEN_MS)) return;
  requestClosed();
  state = State::VERIFYING; stateSince = millis(); lastStableSample = 0;
  stableCount = 0; weightWindowCount = 0; weightWindowPos = 0;
  logLine("gate closed at time limit; waiting for stable bowl weight");
}
void setup() {
  Serial.begin(USB_BAUD);
  delay(150);
  Serial.println("CampusCatFeederESP32 boot; auto-feed is disabled until calibration, cat ID, and explicit arm command.");
  prefs.begin("campuscat", false); loadSettings();
  scale.begin();
  pinMode(ARM_BUTTON_PIN, INPUT_PULLUP);
  buttonRawReleased = buttonStableReleased = digitalRead(ARM_BUTTON_PIN) == HIGH;
  buttonRawChangedAt = millis();
  servoReady = gate.begin(SERVO_CLOSED_US);
  if (!servoReady) {
    logLine("CRITICAL: PWM attach/closed pulse failed; feeder remains disarmed");
    state = State::FAULT; faultLatched = true;
  }
  Serial2.begin(HUSKY_BAUD, SERIAL_8N1, HUSKY_RX_PIN, HUSKY_TX_PIN);
  husky.setTimeOutDuration(100);
  huskyReady = husky.begin(Serial2);
  if (huskyReady) huskyReady = husky.writeAlgorithm(ALGORITHM_OBJECT_RECOGNITION);
  if (!huskyReady) logLine("HUSKYLENS startup handshake/mode request failed; automatic retries continue while disarmed");
  state = (state == State::FAULT) ? State::FAULT : State::LOCKED;
  lastWeightAt = 0;
  logLine("boot complete; servo commanded closed; no automatic arming");
  logLine("send help for serial commands; USB console is Serial, HUSKYLENS is Serial2");
}
void loop() {
  pollArmButton();
  serviceGateDeadline();
  pollSerial();
  pollScale();
  serviceGateDeadline();
  if (!huskyReady && !armedByUser && state != State::OPENING && state != State::VERIFYING) attemptHuskyConnect();
  pollObserve();
  if (armedByUser && !faultLatched && !weightFresh()) enterFault("HX711 data stale");
  if (armedByUser && !faultLatched && weightFresh() &&
      !SafetyPolicy::bowlWeightInSoftwareRange(weightNowG, MIN_BOWL_WEIGHT_G, MAX_BOWL_WEIGHT_G)) enterFault("bowl weight outside calibrated software range");
  if (state == State::ARMED && millis() - lastHuskyPoll >= HUSKY_POLL_MS) {
    lastHuskyPoll = millis();
    const bool match = huskySeesCat();
    if (state == State::FAULT) return;
    catHits = match ? min<uint8_t>(static_cast<uint8_t>(catHits + 1), CAT_CONFIRM_POLLS) : 0;
    if (catHits >= CAT_CONFIRM_POLLS) {
      if (lastFeedAt && millis() - lastFeedAt < FEED_COOLDOWN_MS) { catHits = 0; }
      else startFeed();
    }
  }
  if (state == State::VERIFYING) {
    if (!weightFresh()) { enterFault("HX711 stale during delivery verification"); return; }
    if (SafetyPolicy::elapsedAtLeast(millis(), stateSince, VERIFY_TIMEOUT_MS)) { enterFault("bowl weight did not stabilize before verification timeout"); return; }
    if (millis() - lastStableSample >= WEIGHT_SAMPLE_MS) {
      lastStableSample = millis();
      if (stableWeight()) {
        const float delta = weightNowG - weightBeforeFeed;
        logLine("delivery check delta=" + String(delta, 1) + " g");
        if (!SafetyPolicy::deliveryDeltaAccepted(delta, MIN_DELIVERY_G, MAX_DELIVERY_G)) { enterFault("delivery weight outside configured acceptance window; inspect food path and bowl disturbance"); return; }
        lastFeedAt = millis(); state = State::COOLING; stateSince = millis();
        logLine("delivery accepted; cooldown started");
      }
    }
  }
  if (state == State::COOLING) {
    if (millis() - stateSince >= FEED_COOLDOWN_MS) {
      String why;
      if (armedByUser && !faultLatched && prerequisites(why)) { state = State::ARMED; logLine("cooldown complete; armed"); }
      else { armedByUser = false; state = State::DISARMED; logLine("cooldown complete; prerequisites changed, disarmed"); }
    }
  }
  if (state == State::FAULT && gateOpen) requestClosed();
  delay(1);
}
