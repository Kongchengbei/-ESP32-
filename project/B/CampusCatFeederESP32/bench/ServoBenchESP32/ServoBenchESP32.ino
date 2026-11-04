#include <Arduino.h>

// Isolated servo bench test. Disconnect the integration servo signal first.
constexpr uint8_t SERVO_PIN = 26;
constexpr uint16_t CLOSED_US = 900;
constexpr uint16_t OPEN_US = 1650;
constexpr uint32_t MAX_OPEN_MS = 500;
bool isOpen = false;
bool servoReady = false;
uint32_t openedAt = 0;
String line;

bool pulse(uint16_t us) {
  const uint32_t duty = (static_cast<uint32_t>(us) * 65535UL) / 20000UL;
  return servoReady && ledcWrite(SERVO_PIN, duty);
}
void closeGate() {
  const bool ok = pulse(CLOSED_US);
  isOpen = false;
  if (!ok) Serial.println("ERROR: closed pulse command failed");
  else Serial.println("closed pulse sent");
}
void setup() {
  Serial.begin(115200);
  servoReady = ledcAttach(SERVO_PIN, 50, 16);
  if (!servoReady) {
    Serial.println("LEDC attach failed; output disabled");
    return;
  }
  closeGate();
  Serial.println("servo bench ready; send open (<=500ms auto-close) or close");
}
void loop() {
  // Service the time limit before USB work, then again after the bounded read.
  if (isOpen && millis() - openedAt >= MAX_OPEN_MS) closeGate();
  uint8_t byteBudget = 32;
  while (Serial.available() && byteBudget-- > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      line.trim(); line.toLowerCase();
      if (line == "open") {
        if (!servoReady) Serial.println("PWM unavailable; reset board and check attach result");
        else if (isOpen) Serial.println("already open; existing auto-close deadline is unchanged");
        else if (pulse(OPEN_US)) { isOpen = true; openedAt = millis(); Serial.println("open pulse sent; software auto-close deadline is 500 ms"); }
        else Serial.println("open PWM command failed");
      } else if (line == "close") closeGate();
      else if (line.length()) Serial.println("commands: open | close");
      line = "";
    } else if (line.length() < 40) line += c;
  }
  if (isOpen && millis() - openedAt >= MAX_OPEN_MS) closeGate();
}
