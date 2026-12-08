#include "config.h"
#include "servo_pwm.h"
#include "hx_bowl.h"
#include "tof_probe.h"
#include "visit_logic.h"
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include <string.h>

enum class State { SelfTest, Idle, Near, Baseline, Open, Settle, Fault };
State state=State::SelfTest;
HxBowl bowlScale;
TofProbe tof;
Preferences budget;
Adafruit_SSD1306 oled(128,64,&Wire,-1);
esp_timer_handle_t closeTimer=nullptr;
bool tofOk=false, oledOk=false, storeOk=false, pwmActive=false, cooling=false;
bool readyForVisit=true; // First visit may start without waiting for a cat already present to leave.
ClearWindow clearWindow;
StableWeightWindow weighWindow;
uint32_t entered=0, lastDose=0, lastLog=0, lastTofProbe=0;
uint32_t reserved=0;
uint8_t batches=0;
float totalBase=0,batchBase=0;

// Keep the proven Arduino UART2 RX path; TX is not mapped under the pinned core.
constexpr uart_port_t K210_UART=UART_NUM_2;
constexpr int K210_RX_PIN=19;
constexpr uint32_t K210_BAUD=115200, K210_FRESH_MS=1200, K210_FRAME_GAP_MS=100;
bool cameraSeen=false, cameraCat=false, cameraUartOk=false;
bool visitCameraSeen=false, visitCameraCat=false;
uint32_t cameraAt=0;

uint32_t age(uint32_t start) { return millis()-start; }
bool cameraOnline() { return cameraSeen && age(cameraAt)<K210_FRESH_MS; }
bool sceneClear() { return cameraOnline() && !cameraCat && tof.clearArea(); }
void pollCamera(bool reset=false) {
  static char line[5];             // exact payload: CAT:0 or CAT:1
  static uint8_t len=0;
  static bool discard=false;
  static uint32_t lastByte=0;
  if(!cameraUartOk) return;
  if(reset) {
    // Discard already buffered bytes and ignore the first partial frame.
    len=0; discard=true;
    if(uart_flush_input(K210_UART)!=ESP_OK) { cameraUartOk=false; cameraSeen=false; }
    return;
  }
  if(len && age(lastByte)>K210_FRAME_GAP_MS) { len=0; discard=true; }
  for(uint8_t n=0;n<64 && Serial2.available();++n) {
    const int c=Serial2.read();
    if(c<0) break;
    lastByte=millis();
    if(c=='\n') {
      if(!discard && len==sizeof(line) && memcmp(line,"CAT:",4)==0 &&
         (line[4]=='0' || line[4]=='1')) {
        const bool cat=line[4]=='1';
        if(!cameraOnline() || cat!=cameraCat) Serial.printf("K210 CAT:%u\n",unsigned(cat));
        cameraSeen=true; cameraCat=cat; cameraAt=lastByte;
        // Reception is always monitored; only new frames in the qualified visit window count.
        if(state==State::Near && tof.nearTarget()) { visitCameraSeen=true; visitCameraCat=cat; }
      }
      len=0; discard=false;
    } else if(!discard) {
      if(len<sizeof(line)) line[len++]=char(c);
      else discard=true;
    }
  }
}

void enter(State s) { state=s; entered=millis(); clearWindow.reset(); weighWindow.reset(); }
const char* stateName() {
  switch(state) {
    case State::SelfTest:return "SELF_TEST"; case State::Idle:return "IDLE";
    case State::Near:return "NEAR"; case State::Baseline:return "BASELINE";
    case State::Open:return "GATE_OPEN"; case State::Settle:return "WEIGH";
    default:return "FAULT";
  }
}
void closeCallback(void*) { writeServoUs(CLOSE_US); } // only created for a configured gate
void closeGate() {
  if(pwmActive) writeServoUs(CLOSE_US);
  if(closeTimer && esp_timer_is_active(closeTimer)) esp_timer_stop(closeTimer);
}
void fault(const char* why) {
  closeGate(); enter(State::Fault);
  Serial.printf("FAULT %s; CLOSE commanded. Disconnect servo power for inspection.\n",why);
}
bool stableBowl() {
  return bowlScale.stable(BOWL_STABLE_G);
}
bool stableWeightReady() {
  return weighWindow.check(stableBowl(),bowlScale.mass(),millis(),BOWL_STABLE_HOLD_MS,BOWL_STABLE_G);
}
bool feedingSensorsOk() {
  // A cat near the bowl is expected during feeding; do not require an empty scene.
  return cameraOnline() && tof.fresh() && bowlScale.fresh();
}
bool goodGateConfig() {
  return validUs(CLOSE_US) && validUs(OPEN_US) && abs(int(CLOSE_US)-int(OPEN_US))>=100 &&
    GATE_OPEN_MS>=100 && GATE_OPEN_MS<=650;
}
bool roomInBowl(float added) {
  const float bowl=bowlScale.mass();
  return isfinite(bowl) && bowl>=-1.0f && bowl+added<=BOWL_MAX_G;
}
void openBatch() {
  const float remaining=batches ? fmaxf(0.0f,TARGET_G-(bowlScale.mass()-totalBase)) : TARGET_G;
  if(!feedingSensorsOk() || !stableBowl() || !roomInBowl(remaining+DOSE_MARGIN_G)) {
    fault("INTERLOCK_BEFORE_OPEN"); return;
  }
  batchBase=bowlScale.mass();
  if(batches==0) totalBase=batchBase;
  ++batches;
  enter(State::Open);
  writeServoUs(OPEN_US);
  if(esp_timer_start_once(closeTimer,uint64_t(GATE_OPEN_MS)*1000)!=ESP_OK) {
    fault("CLOSE_TIMER"); return;
  }
  Serial.printf("GATE_OPEN batch=%u pulse=%u us hold=%u ms\n",unsigned(batches),unsigned(OPEN_US),unsigned(GATE_OPEN_MS));
}
void authorizeDose() {
  const uint32_t charge=uint32_t((TARGET_G+DOSE_MARGIN_G)*10.0f+0.5f);
  if(!roomInBowl(TARGET_G+DOSE_MARGIN_G)) { Serial.println("DENY BOWL_REMAINDER"); enter(State::Idle); return; }
  if(!ENABLE_GATE) { Serial.println("DRY_RUN: would dispense; servo signal remains OFF"); enter(State::Idle); return; }
  if(!storeOk || reserved>BENCH_BUDGET_TENTHS || charge>BENCH_BUDGET_TENTHS-reserved ||
     (cooling && age(lastDose)<COOLDOWN_MS)) {
    Serial.println("DENY BENCH_BUDGET_OR_COOLDOWN"); enter(State::Idle); return;
  }
  const uint32_t next=reserved+charge;
  if(budget.putUInt("reserve",next)!=sizeof(next)) { fault("NVS_WRITE"); return; }
  reserved=next; cooling=true; lastDose=millis(); batches=0;
  openBatch();
}
const char* waitReason() {
  if(!tofOk) return tof.startupStatus();
  if(!tof.backgroundInSpec()) return "TOF_BACKGROUND_OUT_OF_SPEC";
  if(!tof.fresh()) return "TOF_NOT_READY";
  if(!bowlScale.fresh()) return "HX_D17_NOT_READY";
  if(!bowlScale.calibrated()) return "HX_D17_CALIBRATION";
  if(!stableBowl()) return "HX_D17_UNSTABLE";
  if(!cameraOnline()) return "K210_OFFLINE";
  if(ENABLE_GATE) {
    if(!goodGateConfig()) return "GATE_CALIBRATION";
    if(!pwmActive || !closeTimer || !storeOk) return "GATE_TIMER_OR_NVS";
  }
  return nullptr;
}
void setup() {
  pinMode(SERVO_PIN,INPUT);
  Serial.begin(115200);
  bool pwmInitFault=false;
  if(ENABLE_GATE && validUs(CLOSE_US)) {
    // Command the calibrated closed position before probing other peripherals.
    pwmActive=startServo(CLOSE_US);
    pwmInitFault=!pwmActive;
  }
  Serial2.begin(K210_BAUD,SERIAL_8N1,K210_RX_PIN,-1);
  cameraUartOk=bool(Serial2);
  bowlScale.begin();
  Wire.begin(I2C_SDA,I2C_SCL,100000); Wire.setTimeOut(20);
  tofOk=tof.begin(); lastTofProbe=millis();
  Wire.beginTransmission(OLED_ADDRESS);
  if(Wire.endTransmission()==0) oledOk=oled.begin(SSD1306_SWITCHCAPVCC,OLED_ADDRESS,false,false);
  storeOk=budget.begin("catfs90v1",false);
  if(storeOk) {reserved=budget.getUInt("reserve",0); cooling=reserved!=0; lastDose=millis();}
  if(ENABLE_GATE && goodGateConfig() && pwmActive) {
    esp_timer_create_args_t args={}; args.callback=closeCallback; args.name="gate_close";
    if(esp_timer_create(&args,&closeTimer)!=ESP_OK) closeTimer=nullptr;
  }
  enter(State::SelfTest);
  Serial.printf("CAMPUSCAT RELEASE: model=%s ToF=%d OLED=%d AutoGate=%d NVS=%d\n",
    tof.name(),tofOk,oledOk,ENABLE_GATE,storeOk);
  Serial.printf("AUTO START; monitor is optional; NEAR=%u mm TOF_INIT=%s CAM_RX=%s\n",
    unsigned(NEAR_MM),tof.startupStatus(),cameraUartOk?"OK":"ERROR");
  Serial.println("SCALE: bowl D17 only (raw_dispense / DISPENSE_* calibration); D16 unused; direct bowl gain");
  if(pwmInitFault) fault("PWM_INIT");
}
void loop() {
  if(state==State::Open && age(entered)>=GATE_OPEN_MS) {
    closeGate(); bowlScale.resetWindow(); enter(State::Settle);
    Serial.printf("GATE_CLOSE pulse=%u us\n",unsigned(CLOSE_US));
  }
  if(state==State::SelfTest && !tofOk && age(lastTofProbe)>=3000 && strcmp(tof.startupStatus(),"NO_ACK_0x29")==0) {
    tofOk=tof.begin(); lastTofProbe=millis();
  }
  bowlScale.poll(); tof.poll(); pollCamera();
  switch(state) {
    case State::SelfTest:
      if(clearWindow.check(age(entered)>=BOOT_SETTLE_MS && !waitReason(),millis(),CLEAR_HOLD_MS)) {
        enter(State::Idle);
        Serial.println(readyForVisit?(ENABLE_GATE?"ARMED AUTO":"ARMED AUTO DRY RUN"):"READY: WAIT_CLEAR_FOR_NEXT_VISIT");
      }
      break;
    case State::Idle:
      if(!cameraOnline() || !tof.fresh() || !bowlScale.fresh()) {
        closeGate(); enter(State::SelfTest); break;
      }
      if(!readyForVisit && clearWindow.check(sceneClear(),millis(),CLEAR_HOLD_MS)) readyForVisit=true;
      if(readyForVisit && tof.nearTarget()) {
        readyForVisit=false; visitCameraSeen=false; visitCameraCat=false;
        pollCamera(true);
        enter(State::Near);
        Serial.printf("NEAR %u mm: wait for new camera status\n",unsigned(tof.mm));
      }
      break;
    case State::Near:
      if(!tof.nearTarget()) enter(State::Idle);
      else if(newCatVisit(visitCameraSeen,visitCameraCat,cameraOnline(),age(entered),NEAR_HOLD_MS)) {
        Serial.println("VISIT CAT: prepare bowl baseline; no wait for cat to leave"); enter(State::Baseline);
      }
      break;
    case State::Baseline:
      if(!cameraOnline() || !cameraCat || !tof.nearTarget()) {
        Serial.println("DENY CAT_NOT_PRESENT_BEFORE_FEED"); enter(State::Idle);
      } else if(age(entered)>BOWL_SETTLE_TIMEOUT_MS) {
        Serial.println("DENY NO_STABLE_BOWL_BASELINE"); enter(State::Idle);
      } else if(stableWeightReady()) authorizeDose();
      break;
    case State::Open:
      if(!feedingSensorsOk()) fault("INTERLOCK_WHILE_OPEN");
      break;
    case State::Settle:
      if(!cameraOnline() || !tof.fresh()) {fault("INTERLOCK_WHILE_WEIGHING"); break;}
      if(age(entered)>BOWL_SETTLE_TIMEOUT_MS) {fault("UNRELIABLE_BOWL_NO_TOPUP"); break;}
      // Flush pre-close samples, wait for falling food, then require a stable interval.
      if(age(entered)<BOWL_SETTLE_MIN_MS) break;
      if(!stableWeightReady()) break;
      {
        const float reading=bowlScale.mass();
        const float batch=reading-batchBase;
        const float total=reading-totalBase;
        Serial.printf("BATCH %u added=%.2fg total=%.2fg\n",batches,batch,total);
        switch(batchResult(batch,total,TARGET_G,MIN_BATCH_G)) {
          case BatchResult::WrongDirection:fault("WRONG_WEIGHT_DIRECTION");break;
          case BatchResult::NoFlow:fault("NO_FLOW");break;
          case BatchResult::Complete:
            Serial.printf("%s bowl_gain=%.2fg target=%.2fg; no more pulses\n",
              total>TARGET_G+DOSE_MARGIN_G?"FEED_OVER_TARGET":"FEED_OK",total,TARGET_G);
            enter(State::Idle);break;
          case BatchResult::Continue:
            if(batches>=MAX_BATCHES) fault("BATCH_LIMIT"); else openBatch();
            break;
        }
      }
      break;
    default: break;
  }
  if(state!=State::Open && age(lastLog)>=900) {
    lastLog=millis();
    Serial.printf("%s TOF=%s:%u/%u valid=%u HX=%u raw_dispense=%ld bowl_D17=%.2fg reserved=%.1fg K210=%s\n",
      stateName(),tof.name(),tof.mm,tof.status,tof.fresh(),bowlScale.fresh(),
      (long)bowlScale.mean(),bowlScale.mass(),reserved/10.0f,
      !cameraOnline()?"OFFLINE":(cameraCat?"CAT":"NO_CAT"));
    if(!bowlScale.fresh()) Serial.printf("HX DOUT: bowl(D17)=%d; 0=ready; D16 unused\n",
      digitalRead(DISPENSE_DT));
    if(state==State::SelfTest) {
      const char* why=waitReason();
      Serial.printf("WAIT %s\n",why?why:"SETTLING");
    }
    if(oledOk) {
      oled.clearDisplay(); oled.setTextColor(SSD1306_WHITE); oled.setTextSize(1); oled.setCursor(0,0);
      oled.println("CampusCat FS90"); oled.println(stateName()); oled.printf("ToF %u %s\n",tof.mm,tof.fresh()?"OK":"INVALID");
      oled.printf("Bowl(D17) %.1fg\n",bowlScale.mass()); oled.display();
    }
  }
  delay(1);
}
