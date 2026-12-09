#include "config.h"

// Isolate the HX711: Serial0 for logs, D17 for data, D18 for clock.
// No Wire, camera UART, OLED, servo PWM, NVS writes or automatic tare.
// Protocol reference: https://cdn.sparkfun.com/assets/b/f/5/a/e/hx711F_EN.pdf
namespace {
struct Profile { const char* name; uint8_t mode, pulseUs; };
const Profile profiles[]={
  {"INPUT_3US",INPUT,3},
  {"PULLUP_3US",INPUT_PULLUP,3},
  {"PULLUP_1US",INPUT_PULLUP,1} // Match production reader's pin mode and nominal pulse width.
};
constexpr uint32_t PROFILE_MS=8000;
portMUX_TYPE hxMux=portMUX_INITIALIZER_UNLOCKED;
uint8_t profile=0;
uint32_t modeAt=0, lastStatus=0, lastFrame=0, frames=0, allOnes=0, badFrames=0;
int32_t minRaw=INT32_MAX, maxRaw=INT32_MIN;

void startProfile(uint8_t next) {
  profile=next;
  pinMode(DISPENSE_DT,profiles[profile].mode);
  // Reset the ADC's serial state after a previous firmware/diagnostic profile.
  // Holding SCK high here deliberately powers down the ADC; no zero is measured or saved.
  digitalWrite(HX_CLK,LOW);
  digitalWrite(HX_CLK,HIGH); delayMicroseconds(80);
  digitalWrite(HX_CLK,LOW);
  frames=allOnes=badFrames=0; minRaw=INT32_MAX; maxRaw=INT32_MIN;
  modeAt=lastStatus=lastFrame=millis();
  Serial.printf("\nHXCHECK MODE=%s DT=%u SCK=%u window=%lu ms; reset ADC, NO TARE\n",
    profiles[profile].name,unsigned(DISPENSE_DT),unsigned(HX_CLK),(unsigned long)PROFILE_MS);
}

void readFrame() {
  if(digitalRead(DISPENSE_DT)!=LOW) return;
  uint32_t raw=0, maxHigh=0;
  bool clockOk=true;
  int after25=0;
  const uint8_t pulseUs=profiles[profile].pulseUs;
  portENTER_CRITICAL(&hxMux);
  // Recheck inside the protected sequence, then leave margin before the first edge.
  if(digitalRead(DISPENSE_DT)!=LOW) { portEXIT_CRITICAL(&hxMux); return; }
  delayMicroseconds(pulseUs);
  for(uint8_t i=0;i<25;++i) {
    const uint32_t highAt=micros();
    digitalWrite(HX_CLK,HIGH); delayMicroseconds(pulseUs);
    if(digitalRead(HX_CLK)!=HIGH) clockOk=false;
    if(i<24) raw=(raw<<1)|digitalRead(DISPENSE_DT);
    digitalWrite(HX_CLK,LOW);
    const uint32_t highUs=micros()-highAt;
    if(highUs>maxHigh) maxHigh=highUs;
    delayMicroseconds(pulseUs);
    if(digitalRead(HX_CLK)!=LOW) clockOk=false;
  }
  after25=digitalRead(DISPENSE_DT);
  portEXIT_CRITICAL(&hxMux);

  const int32_t value=(raw&0x800000u)?int32_t(raw)-0x1000000:int32_t(raw);
  const uint32_t now=millis(), interval=now-lastFrame;
  lastFrame=now; ++frames;
  if(raw==0xffffffu) ++allOnes;
  const bool framing=clockOk && after25==HIGH && maxHigh<=50;
  if(!framing) ++badFrames;
  if(value<minRaw) minRaw=value;
  if(value>maxRaw) maxRaw=value;
  const char* flag=raw==0xffffffu?"ALL_ONES":raw==0?"ALL_ZERO":
    (raw==0x7fffffu || raw==0x800000u)?"SATURATED":"DATA";
  Serial.printf("HXCHECK %s n=%lu raw=0x%06lX signed=%ld dt_ms=%lu after25=%d clk=%s high_us=%lu %s %s\n",
    profiles[profile].name,(unsigned long)frames,(unsigned long)raw,(long)value,
    (unsigned long)interval,after25,clockOk?"OK":"BAD",(unsigned long)maxHigh,
    framing?"FRAME_OK":"FRAME_BAD",flag);
}
}

void setup() {
  pinMode(SERVO_PIN,INPUT);
  pinMode(HX_CLK,OUTPUT); digitalWrite(HX_CLK,LOW);
  Serial.begin(115200);
  delay(200);
  Serial.println("HXCHECK ONLY: no servo output; no ToF/K210/OLED; D16 unused; no calibration changes.");
  Serial.println("Keep load unchanged through all three 8-second modes, then add/remove a known weight and compare the same mode.");
  Serial.println("FRAME_OK checks serial framing only; it does not prove a valid weight or a working load cell.");
  startProfile(0);
}

void loop() {
  if(millis()-modeAt>=PROFILE_MS) {
    Serial.printf("HXCHECK SUMMARY %s frames=%lu all_ones=%lu bad_frames=%lu min=%ld max=%ld\n",
      profiles[profile].name,(unsigned long)frames,(unsigned long)allOnes,(unsigned long)badFrames,
      (long)(frames?minRaw:0),(long)(frames?maxRaw:0));
    startProfile((profile+1)%(sizeof(profiles)/sizeof(profiles[0])));
  }
  readFrame();
  if(millis()-lastStatus>=1000) {
    lastStatus=millis();
    Serial.printf("HXCHECK STATUS %s DOUT=%d SCK=%d samples=%lu since_frame_ms=%lu\n",
      profiles[profile].name,digitalRead(DISPENSE_DT),digitalRead(HX_CLK),
      (unsigned long)frames,(unsigned long)(millis()-lastFrame));
  }
  delay(1);
}
