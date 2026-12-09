#include "config.h"
#include <Wire.h>

// Diagnose only the existing I2C pins; leave K210 firmware/wiring and servo settings alone.
// No servo PWM, weighing, gate commands or NVS writes.
namespace {
uint32_t lastScan=0;
bool firstScan=true;
uint8_t pass=0;
bool targetFound=false;
struct Profile { const char* name; uint8_t sda,scl; uint32_t frequency; };
const Profile profiles[]={
  {"NORMAL_100K",I2C_SDA,I2C_SCL,100000},
  {"NORMAL_50K",I2C_SDA,I2C_SCL,50000},
  {"NORMAL_10K",I2C_SDA,I2C_SCL,10000},
  {"REVERSED_10K",I2C_SCL,I2C_SDA,10000}
};

bool readId(uint16_t reg,bool wide,uint8_t* id) {
  Wire.beginTransmission(TOF_ADDRESS);
  if(wide) Wire.write(uint8_t(reg>>8));
  Wire.write(uint8_t(reg));
  const uint8_t error=Wire.endTransmission(false);
  if(error) {
    Serial.printf("TOFCHECK ID reg=0x%04X write_error=%u\n",unsigned(reg),unsigned(error));
    return false;
  }
  const uint8_t count=Wire.requestFrom(uint8_t(TOF_ADDRESS),uint8_t(2));
  if(count!=2) {
    Serial.printf("TOFCHECK ID reg=0x%04X bytes=%u expected=2\n",unsigned(reg),unsigned(count));
    while(Wire.available()) Wire.read();
    return false;
  }
  id[0]=Wire.read(); id[1]=Wire.read();
  return true;
}

void identifyTof() {
  uint8_t id[2]={};
  if(readId(0xc0,false,id)) {
    Serial.printf("TOFCHECK ID8_C0=0x%02X%02X\n",unsigned(id[0]),unsigned(id[1]));
    if(id[0]==0xee && id[1]==0xaa) {
      Serial.println("TOFCHECK MODEL=VL53L0X");
      return;
    }
  }
  if(readId(0x010f,true,id)) {
    Serial.printf("TOFCHECK ID16_010F=0x%02X%02X\n",unsigned(id[0]),unsigned(id[1]));
    if(id[0]==0xea && id[1]==0xcc) {
      Serial.println("TOFCHECK MODEL=VL53L1X");
      return;
    }
  }
  Serial.println("TOFCHECK MODEL=UNCONFIRMED; keep raw ID values for diagnosis");
}

bool scanBus(const Profile& profile) {
  Wire.end();
  const bool started=Wire.begin(int(profile.sda),int(profile.scl),profile.frequency);
  Wire.setTimeOut(25);
  Serial.printf("TOFCHECK WIRE_BEGIN=%s profile=%s\n",started?"OK":"FAILED",profile.name);
  if(!started) return false;
  delay(5);
  const int sda=digitalRead(profile.sda), scl=digitalRead(profile.scl);
  Serial.printf("TOFCHECK SCAN profile=%s hz=%lu SDA(D%u)=%d SCL(D%u)=%d\n",
    profile.name,(unsigned long)profile.frequency,unsigned(profile.sda),sda,unsigned(profile.scl),scl);
  if(sda!=HIGH || scl!=HIGH) {
    Serial.println("TOFCHECK BUS_HELD_LOW: idle lines are not both high; scan skipped");
    return false;
  }

  uint8_t found=0, errors=0;
  uint8_t tofError=255; // 255 means this address has not been probed.
  bool aborted=false;
  uint32_t slowestUs=0;
  // Probe the expected ToF address first, so an early abort elsewhere cannot hide its status.
  for(uint8_t slot=0;slot<=0x70;++slot) {
    const uint8_t address=slot==0?TOF_ADDRESS:uint8_t(0x08+slot-1);
    if(slot!=0 && address==TOF_ADDRESS) continue;
    const uint32_t at=micros();
    Wire.beginTransmission(address);
    const uint8_t error=Wire.endTransmission();
    if(address==TOF_ADDRESS) tofError=error;
    const uint32_t elapsed=micros()-at;
    if(elapsed>slowestUs) slowestUs=elapsed;
    if(error==0) {
      ++found;
      Serial.printf("TOFCHECK ACK addr7=0x%02X\n",unsigned(address));
    } else if(error!=2) {
      ++errors;
      Serial.printf("TOFCHECK ERROR addr7=0x%02X code=%u elapsed_us=%lu\n",
        unsigned(address),unsigned(error),(unsigned long)elapsed);
    }
    // Let released open-drain lines settle before judging the post-transaction idle state.
    delay(1);
    if(elapsed>200000 || errors>=3 || digitalRead(profile.scl)!=HIGH || digitalRead(profile.sda)!=HIGH) {
      aborted=true;
      Serial.printf("TOFCHECK SCAN_ABORT addr7=0x%02X SDA=%d SCL=%d\n",
        unsigned(address),digitalRead(profile.sda),digitalRead(profile.scl));
      break;
    }
  }
  const char* tofStatus=tofError==255?"NOT_PROBED":tofError==0?"ACK":tofError==2?"NACK":tofError==5?"TIMEOUT":"ERROR";
  Serial.printf("TOFCHECK RESULT profile=%s found=%u errors=%u tof_0x29=%s code=%u aborted=%u slowest_us=%lu\n",
    profile.name,unsigned(found),unsigned(errors),tofStatus,unsigned(tofError),unsigned(aborted),(unsigned long)slowestUs);
  if(tofError==0) identifyTof();
  Serial.println("TOFCHECK END");
  return tofError==0;
}
}

void setup() {
  pinMode(SERVO_PIN,INPUT);
  Serial.begin(115200);
  delay(200);
  Serial.println("TOFCHECK ONLY: no servo output, no K210 UART, no weighing, no calibration or NVS changes.");
  Serial.println("Addresses below use 7 bits; default ST ToF 0x29 corresponds to an 8-bit write address of 0x52.");
  Serial.println("TOFCHECK profiles: normal SDA21/SCL22 at 100/50/10 kHz, then reversed roles at 10 kHz; no wiring changes.");
}

void loop() {
  if(targetFound) { delay(20); return; }
  if(firstScan || millis()-lastScan>=5000) {
    firstScan=false;
    targetFound=scanBus(profiles[pass++%(sizeof(profiles)/sizeof(profiles[0]))]);
    if(targetFound) Serial.println("TOFCHECK TARGET_RESPONDING: profile changes stopped; keep this result for comparison");
    lastScan=millis();
  }
  delay(1);
}
