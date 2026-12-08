#pragma once
#include "config.h"
#include <Wire.h>
#include <Adafruit_VL53L0X.h>
#include <VL53L1X.h>

class TofProbe {
  enum Kind { Unknown, L0, L1 } kind=Unknown;
  Adafruit_VL53L0X l0;
  VL53L1X l1;
  uint32_t at=0;
  bool started=false, valid=false;
  bool ack=false;
  bool readReg(uint16_t reg,bool wide,uint8_t* result,uint8_t count) {
    Wire.beginTransmission(TOF_ADDRESS);
    if(wide) Wire.write(uint8_t(reg>>8));
    Wire.write(uint8_t(reg));
    if(Wire.endTransmission(false)!=0) return false;
    if(Wire.requestFrom(uint8_t(TOF_ADDRESS),count)!=count) return false;
    for(uint8_t i=0;i<count;++i) result[i]=Wire.read();
    return true;
  }
  bool reachable() {
    Wire.beginTransmission(TOF_ADDRESS); return Wire.endTransmission()==0;
  }
public:
  uint16_t mm=0;
  uint8_t status=255;
  const char* name() const { return kind==L0?"VL53L0X":kind==L1?"VL53L1X":"UNKNOWN"; }
  bool backgroundInSpec() const { return kind==L1 || (kind==L0 && CLEAR_MM<=2000); }
  const char* startupStatus() const {
    return started?"OK":(!ack?"NO_ACK_0x29":(kind==Unknown?"UNSUPPORTED_ID":"INIT_FAILED"));
  }
  bool begin() {
    // The PCB label is generic. Match model registers before choosing a driver.
    uint8_t id[2]={};
    if(!(ack=reachable())) return false;
    if(readReg(0xc0,false,id,2) && id[0]==0xee && id[1]==0xaa) {
      kind=L0;
      started=l0.begin(TOF_ADDRESS,false,&Wire,Adafruit_VL53L0X::VL53L0X_SENSE_LONG_RANGE) &&
        l0.startRangeContinuous(90);
    } else if(readReg(0x010f,true,id,2) && id[0]==0xea && id[1]==0xcc) {
      kind=L1; l1.setBus(&Wire); l1.setTimeout(45);
      if(!l1.init() || !l1.setDistanceMode(VL53L1X::Long) || !l1.setMeasurementTimingBudget(50000)) return false;
      l1.startContinuous(90); started=true;
    }
    return started;
  }
  void poll() {
    static uint32_t last=0;
    if(!started || millis()-last<15) return;
    last=millis();
    if(!reachable()) { valid=false; status=254; return; }
    if(kind==L0 && l0.isRangeComplete()) {
      mm=l0.readRangeResult(); status=l0.readRangeStatus();
      if(l0.Status!=VL53L0X_ERROR_NONE) status=254;
    } else if(kind==L1) {
      const bool ready=l1.dataReady();
      if(l1.last_status!=0) { valid=false; status=254; return; }
      if(!ready) return;
      mm=l1.read(false); status=uint8_t(l1.ranging_data.range_status);
      if(l1.timeoutOccurred() || l1.last_status!=0) status=254;
    } else return;
    valid=status==0 && mm>0 && mm!=65535;
    at=millis();
  }
  bool fresh() const { return valid && millis()-at<230; }
  bool nearTarget() const { return fresh() && mm<=NEAR_MM; }
  bool clearArea() const { return fresh() && mm>=CLEAR_MM && mm<=CLEAR_MAX_MM; }
};
