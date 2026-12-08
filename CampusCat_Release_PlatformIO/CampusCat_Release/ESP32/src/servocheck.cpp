#include "servo_pwm.h"

// The fallback positions are for an unloaded servo ONLY, not the mounted mechanism.
constexpr uint16_t BENCH_CLOSE=1200, BENCH_OPEN=1800, MID_US=1500;
constexpr uint16_t TICK_MS=1250;
bool active=false, cycling=false;
uint16_t pos=MID_US;
uint8_t leg=0;
uint32_t movedAt=0;

uint16_t closePos() { return validUs(CLOSE_US)?CLOSE_US:BENCH_CLOSE; }
uint16_t openPos() { return validUs(OPEN_US)?OPEN_US:BENCH_OPEN; }
bool moveTo(uint16_t next, const char* tag) {
  if(!validUs(next)) return false;
  if(active) writeServoUs(next);
  else if(!(active=startServo(next))) {
    Serial.println("PWM_INIT_FAILED"); return false;
  }
  pos=next; movedAt=millis();
  Serial.printf("%s %u us\n",tag,unsigned(pos));
  return true;
}
void stopSignal() {
  cycling=false;
  if(active) { ledcDetachPin(SERVO_PIN); pinMode(SERVO_PIN,INPUT); active=false; }
  Serial.println("SERVO SIGNAL OFF (not a power switch)");
}

void setup() {
  pinMode(SERVO_PIN,INPUT);
  Serial.begin(115200);
#ifdef CAMPUSCAT_AUTO_SERVO_CYCLE
  Serial.println("SERVOCYCLE: unload servo / remove linkage. Starts in 1.5 s, 3 cycles.");
  movedAt=millis();
  cycling=true;
#else
  Serial.println("SERVOCHECK UNLOADED: m=center, o=open, c=close, +/-=100 us, [ / ]=25 us, s=signal off.");
#endif
}

void loop() {
  if(Serial.available()) {
    const char c=Serial.read();
    if(c=='s') stopSignal();
#ifndef CAMPUSCAT_AUTO_SERVO_CYCLE
    else if(c=='m') moveTo(MID_US,"CENTER");
    else if(c=='o') moveTo(openPos(),"OPEN POS");
    else if(c=='c') moveTo(closePos(),"CLOSE POS");
    else if(c=='+' || c=='-' || c=='[' || c==']') {
      const int delta=c=='+'?100:c=='-'?-100:c=='['?-25:25;
      const int next=int(pos)+delta;
      if(next<1100 || next>1900) Serial.println("JOG LIMIT 1100-1900 us");
      else moveTo(uint16_t(next),"JOG");
    }
#endif
  }
  if(cycling && millis()-movedAt>=(leg==0?1500:TICK_MS)) {
    if(leg>=7) stopSignal(); // three opens, ending on the close test position
    else {
      const bool open=(leg%2)!=0;
      if(!moveTo(open?openPos():closePos(),open?"SWING OPEN":"SWING CLOSE")) stopSignal();
      ++leg;
    }
  }
  delay(2);
}
