#include "config.h"
#include "servo_pwm.h"
#include "hx_bowl.h"
#include "visit_logic.h"
#include <Adafruit_SSD1306.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include <string.h>

enum class State
{
	SelfTest,
	Idle,
	Baseline,
	Open,
	Settle,
	Fault
};
State state = State::SelfTest;
HxBowl bowlScale;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
esp_timer_handle_t closeTimer = nullptr;
bool oledOk = false, pwmActive = false, cooling = false;
bool collectingSettledSamples = false;
CatVisitGate visit;
ClearWindow clearWindow;
StableWeightWindow weighWindow;
uint32_t entered = 0, lastDose = 0, lastLog = 0;
uint8_t batches = 0;
float totalBase = 0, batchBase = 0, doseGain = 0;

// Keep the proven Arduino UART2 RX path; TX is not mapped under the pinned core.
constexpr uart_port_t K210_UART = UART_NUM_2;
constexpr int K210_RX_PIN = 19;
constexpr uint32_t K210_BAUD = 115200, K210_FRESH_MS = 1200, K210_FRAME_GAP_MS = 100;
bool cameraSeen = false, cameraCat = false, cameraUartOk = false;
uint32_t cameraAt = 0;

uint32_t age(uint32_t start) { return millis() - start; }
bool cameraOnline() { return cameraSeen && age(cameraAt) < K210_FRESH_MS; }
void pollCamera(bool reset = false)
{
	static char line[5]; // exact payload: CAT:0 or CAT:1
	static uint8_t len = 0;
	static bool discard = false;
	static uint32_t lastByte = 0;
	if (!cameraUartOk)
		return;
	if (reset)
	{
		// Discard already buffered bytes and ignore the first partial frame.
		len = 0;
		discard = true;
		if (uart_flush_input(K210_UART) != ESP_OK)
		{
			cameraUartOk = false;
			cameraSeen = false;
		}
		return;
	}
	if (len && age(lastByte) > K210_FRAME_GAP_MS)
	{
		len = 0;
		discard = true;
	}
	for (uint8_t n = 0; n < 64 && Serial2.available(); ++n)
	{
		const int c = Serial2.read();
		if (c < 0)
			break;
		lastByte = millis();
		if (c == '\n')
		{
			if (!discard && len == sizeof(line) && memcmp(line, "CAT:", 4) == 0 &&
				(line[4] == '0' || line[4] == '1'))
			{
				const bool cat = line[4] == '1';
				if (!cameraOnline() || cat != cameraCat)
					Serial.printf("K210 CAT:%u\n", unsigned(cat));
				cameraSeen = true;
				cameraCat = cat;
				cameraAt = lastByte;
				if (state == State::Idle)
					visit.frame(cat, lastByte, CAT_HOLD_MS, NO_CAT_HOLD_MS, K210_FRESH_MS);
			}
			len = 0;
			discard = false;
		}
		else if (!discard)
		{
			if (len < sizeof(line))
				line[len++] = char(c);
			else
				discard = true;
		}
	}
}

void enter(State s)
{
	state = s;
	entered = millis();
	clearWindow.reset();
	weighWindow.reset();
	visit.resetWindow(); // Preserve the consumed-visit latch across state/link changes.
}
const char *stateName()
{
	switch (state)
	{
	case State::SelfTest:
		return "SELF_TEST";
	case State::Idle:
		return "IDLE";
	case State::Baseline:
		return "BASELINE";
	case State::Open:
		return "GATE_OPEN";
	case State::Settle:
		return "WEIGH";
	default:
		return "FAULT";
	}
}
void closeCallback(void *) 
	{ 
		writeServoUs(CLOSE_US); 
	} // only created for a configured gate
void closeGate()
{
	if (pwmActive)
		writeServoUs(CLOSE_US);
	if (closeTimer && esp_timer_is_active(closeTimer))
		esp_timer_stop(closeTimer);
}
void fault(const char *why)
{
	closeGate();
	enter(State::Fault);
	Serial.printf("FAULT %s; CLOSE commanded. Disconnect servo power for inspection.\n", why);
}
bool stableBowl()
{
	return bowlScale.stable(BOWL_STABLE_G);
}
bool stableWeightReady()
{
	return weighWindow.check(stableBowl(), bowlScale.mass(), millis(), BOWL_STABLE_HOLD_MS, BOWL_STABLE_G);
}
bool feedingSensorsOk()
{
	// A cat near the bowl is expected during feeding; do not require an empty scene.
	return cameraOnline() && bowlScale.fresh();
}
bool goodGateConfig()
{
	return validUs(CLOSE_US) && validUs(OPEN_US) && abs(int(CLOSE_US) - int(OPEN_US)) >= 100 &&
		   GATE_OPEN_MS >= 100 && GATE_OPEN_MS <= 1000;
}
bool roomInBowl(float added)
{
	const float bowl = bowlScale.mass();
	return isfinite(bowl) && bowl >= -1.0f && bowl + added <= BOWL_MAX_G;
}
void openBatch()
{
	// Initial bowl range was checked by authorizeDose. Retain the upper limit on every pulse.
	const float bowl = bowlScale.mass();
	if (!feedingSensorsOk() || !stableBowl() || !isfinite(bowl) || bowl + DOSE_MARGIN_G > BOWL_MAX_G)
	{
		fault("INTERLOCK_BEFORE_OPEN");
		return;
	}
	batchBase = bowl;
	if (batches == 0)
	{
		totalBase = batchBase;
		doseGain = 0;
		cooling = true;
		lastDose = millis();
	}
	++batches;
	enter(State::Open);
	writeServoUs(OPEN_US);
	if (esp_timer_start_once(closeTimer, uint64_t(GATE_OPEN_MS) * 1000) != ESP_OK)
	{
		fault("CLOSE_TIMER");
		return;
	}
	Serial.printf("GATE_OPEN batch=%u pulse=%u us hold=%u ms\n", unsigned(batches), unsigned(OPEN_US), unsigned(GATE_OPEN_MS));
}
void authorizeDose()
{
	if (!roomInBowl(TARGET_G + DOSE_MARGIN_G))
	{
		Serial.println("DENY BOWL_REMAINDER");
		enter(State::Idle);
		return;
	}
	if (!ENABLE_GATE)
	{
		Serial.printf("DRY_RUN: would dispense target=%.1fg in batches; servo signal remains OFF\n", TARGET_G);
		enter(State::Idle);
		return;
	}
	const uint32_t elapsed = age(lastDose);
	if (cooling && elapsed < COOLDOWN_MS)
	{
		Serial.printf("DENY COOLDOWN remaining_ms=%lu\n", (unsigned long)(COOLDOWN_MS - elapsed));
		enter(State::Idle);
		return;
	}
	batches = 0;
	openBatch();
}
const char *waitReason()
{
	if (!bowlScale.fresh())
		return "HX_D17_NOT_READY";
	if (!bowlScale.calibrated())
		return "HX_D17_CALIBRATION";
	if (!stableBowl())
		return "HX_D17_UNSTABLE";
	if (!cameraOnline())
		return "K210_OFFLINE";
	if (ENABLE_GATE)
	{
		if (!goodGateConfig())
			return "GATE_CALIBRATION";
		if (!pwmActive || !closeTimer)
			return "GATE_TIMER";
	}
	return nullptr;
}
void setup()
{
	pinMode(SERVO_PIN, INPUT);
	Serial.begin(115200);
	bool pwmInitFault = false;
	if (ENABLE_GATE && validUs(CLOSE_US))
	{
		// Command the calibrated closed position before probing other peripherals.
		pwmActive = startServo(CLOSE_US);
		pwmInitFault = !pwmActive;
	}
	Serial2.begin(K210_BAUD, SERIAL_8N1, K210_RX_PIN, -1);
	cameraUartOk = bool(Serial2);
	bowlScale.begin();
	Wire.begin(I2C_SDA, I2C_SCL, 100000);
	Wire.setTimeOut(20);
	Wire.beginTransmission(OLED_ADDRESS);
	if (Wire.endTransmission() == 0)
		oledOk = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, false, false);
	// EN, power-on and upload resets start a new session without a cooldown wait.
	// The old cumulative bench budget is unused; TARGET_G is this dose's bowl gain.
	cooling = false;
	lastDose = 0;
	batches = 0;
	doseGain = 0;
	if (ENABLE_GATE && goodGateConfig() && pwmActive)
	{
		esp_timer_create_args_t args = {};
		args.callback = closeCallback;
		args.name = "gate_close";
		if (esp_timer_create(&args, &closeTimer) != ESP_OK)
			closeTimer = nullptr;
	}
	enter(State::SelfTest);
	Serial.printf("CAMPUSCAT RELEASE: trigger=K210 OLED=%d AutoGate=%d\n",
				  oledOk, ENABLE_GATE);
	Serial.printf("AUTO START; monitor is optional; CAT_HOLD=%u ms CAM_RX=%s; ToF unused\n",
				  unsigned(CAT_HOLD_MS), cameraUartOk ? "OK" : "ERROR");
	Serial.println("SCALE: bowl D17 only (raw_dispense / DISPENSE_* calibration); D16 unused; direct bowl gain");
	Serial.printf("DOSE: target=%.1fg bowl gain; batch=%u ms; max_batches=%u; no cumulative budget\n",
				  TARGET_G, unsigned(GATE_OPEN_MS), unsigned(MAX_BATCHES));
	Serial.println("SESSION: reset on boot; cooldown starts with first batch");
	if (pwmInitFault)
		fault("PWM_INIT");
}
void loop()
{
	if (state == State::Open && age(entered) >= GATE_OPEN_MS)
	{
		closeGate();
		bowlScale.resetWindow();
		collectingSettledSamples = false;
		enter(State::Settle);
		Serial.printf("GATE_CLOSE pulse=%u us\n", unsigned(CLOSE_US));
	}
	bowlScale.poll();
	pollCamera();
	visit.expire(millis(), K210_FRESH_MS);
	switch (state)
	{
	case State::SelfTest:
		if (clearWindow.check(age(entered) >= BOOT_SETTLE_MS && !waitReason(), millis(), NO_CAT_HOLD_MS))
		{
			enter(State::Idle);
			pollCamera(true); // Start confirmation with newly received frames after self-test.
			Serial.println(visit.armed ? (ENABLE_GATE ? "ARMED AUTO" : "ARMED AUTO DRY RUN") : "READY: WAIT_NO_CAT_FOR_NEXT_VISIT");
		}
		break;
	case State::Idle:
		if (!cameraOnline() || !bowlScale.fresh())
		{
			closeGate();
			enter(State::SelfTest);
			break;
		}
		if (visit.take(millis(), K210_FRESH_MS))
		{
			Serial.println("VISIT CAT: prepare bowl baseline; no wait for cat to leave");
			enter(State::Baseline);
		}
		break;
	case State::Baseline:
		if (!cameraOnline() || !cameraCat)
		{
			Serial.println("DENY CAT_NOT_PRESENT_BEFORE_FEED");
			enter(State::Idle);
		}
		else if (age(entered) > BOWL_SETTLE_TIMEOUT_MS)
		{
			Serial.println("DENY NO_STABLE_BOWL_BASELINE");
			enter(State::Idle);
		}
		else if (stableWeightReady())
			authorizeDose();
		break;
	case State::Open:
		if (!feedingSensorsOk())
			fault("INTERLOCK_WHILE_OPEN");
		break;
	case State::Settle:
		if (!cameraOnline())
		{
			fault("INTERLOCK_WHILE_WEIGHING");
			break;
		}
		if (age(entered) > BOWL_SETTLE_TIMEOUT_MS)
		{
			fault("UNRELIABLE_BOWL_NO_TOPUP");
			break;
		}
		// Flush pre-close samples, wait for falling food, then require a stable interval.
		if (age(entered) < BOWL_SETTLE_MIN_MS)
			break;
		if (!collectingSettledSamples)
		{
			// Discard all samples from the settling interval, including impact peaks.
			bowlScale.resetWindow();
			weighWindow.reset();
			collectingSettledSamples = true;
			break;
		}
		if (!stableWeightReady())
			break;
		{
			const float reading = bowlScale.mass();
			const float batch = reading - batchBase;
			const float total = reading - totalBase;
			doseGain = total; // Report only settled measurements, never in-flight peaks.
			Serial.printf("BATCH %u added=%.2fg total=%.2fg\n", batches, batch, total);
			switch (batchResult(total, TARGET_G, batches, MAX_BATCHES))
			{
			case BatchResult::Invalid:
				fault("UNRELIABLE_BOWL_NO_TOPUP");
				break;
			case BatchResult::Limit:
				fault("BATCH_LIMIT");
				break;
			case BatchResult::Complete:
				Serial.printf("%s bowl_gain=%.2fg target=%.2fg; no more pulses\n",
							  total > TARGET_G + DOSE_MARGIN_G ? "FEED_OVER_TARGET" : "FEED_OK", total, TARGET_G);
				enter(State::Idle);
				break;
			case BatchResult::Continue:
				openBatch();
				break;
			}
		}
		break;
	default:
		break;
	}
	if (state != State::Open && age(lastLog) >= 900)
	{
		lastLog = millis();
		Serial.printf("%s HX=%u raw_dispense=%ld bowl_D17=%.2fg dose=%.2f/%.1fg batch=%u K210=%s visit=%s\n",
					  stateName(), bowlScale.fresh(),
					  (long)bowlScale.mean(), bowlScale.mass(), doseGain, TARGET_G, unsigned(batches),
					  !cameraOnline() ? "OFFLINE" : (cameraCat ? "CAT" : "NO_CAT"),
					  visit.armed ? "ARMED" : "WAIT_NO_CAT");
		if (!bowlScale.fresh())
			Serial.printf("HX DOUT: bowl(D17)=%d; 0=ready; D16 unused\n",
						  digitalRead(DISPENSE_DT));
		if (state == State::SelfTest)
		{
			const char *why = waitReason();
			Serial.printf("WAIT %s\n", why ? why : "SETTLING");
		}
		if (oledOk)
		{
			oled.clearDisplay();
			oled.setTextColor(SSD1306_WHITE);
			oled.setTextSize(1);
			oled.setCursor(0, 0);
			oled.println("CampusCat FS90");
			oled.println(stateName());
			oled.printf("K210 %s\n", !cameraOnline() ? "OFFLINE" : (cameraCat ? "CAT" : "NO_CAT"));
			oled.printf("Bowl(D17) %.1fg\n", bowlScale.mass());
			oled.printf("Dose %.1f/%.0fg\n", doseGain, TARGET_G);
			oled.display();
		}
	}
	delay(1);
}
