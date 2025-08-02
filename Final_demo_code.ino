#define BLYNK_TEMPLATE_ID "TMPL6s06PTW94"
#define BLYNK_TEMPLATE_NAME "IOT PROJECT"
#define BLYNK_AUTH_TOKEN "AP5z_Znym0rmt92k1rfPW8iCkqeoBIXi"

#define BLYNK_PRINT Serial

#include <SoftwareSerial.h>
#include <BlynkSimpleShieldEsp8266.h>
#include <DHT.h>

char ssid[] = "projectEEE";
char pass[] = "abcde1234";

SoftwareSerial EspSerial(2, 3); // RX, TX
#define ESP8266_BAUD 9600
ESP8266 wifi(&EspSerial);

#define DHTPIN 9
#define DHTTYPE DHT11
#define RelayPin 10
#define FanPin 8
#define ServoPin 12
#define InA 11                 // DC pump control pin
#define SensorPin A0           // Water level sensor

// ⬇️ Fixed servo pulse width (no Blynk control)
const uint16_t servoPulseWidth = 1100;  // microseconds

DHT dht(DHTPIN, DHTTYPE);
BlynkTimer timer;

// Flags for manual control
bool manualControl = false;
bool manualFanControl = false;
bool rotateServo = false;
bool manualPumpControl = false;
int  pumpManualState = 0;

// ⬇️ Servo automation state
bool manualServoMode = false;     // V8: 0=auto, 1=manual
bool servoAutoIsOn = false;       // current auto state (ON/OFF)
int  servoTimerId = -1;           // timer id for auto schedule

// Forward declarations
void startServoAutomation();
void stopServoAutomation();
void scheduleNextServoAuto();
void servoAutoCallback();

void sendSensorData()
{
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();

  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("Failed to read from DHT sensor!");
    return;
  }

  Blynk.virtualWrite(V0, temperature);
  Blynk.virtualWrite(V1, humidity);

  Serial.print("Temperature: ");
  Serial.print(temperature);
  Serial.print(" °C, Humidity: ");
  Serial.print(humidity);
  Serial.println(" %");

  int waterLevel = analogRead(SensorPin);
  Blynk.virtualWrite(V12, waterLevel);
}

void setup()
{
  Serial.begin(115200);
  EspSerial.begin(ESP8266_BAUD);
  delay(10);

  connectToBlynk();

  dht.begin();

  pinMode(RelayPin, OUTPUT);
  pinMode(FanPin, OUTPUT);
  pinMode(ServoPin, OUTPUT);
  pinMode(InA, OUTPUT);
  pinMode(SensorPin, INPUT);

  digitalWrite(RelayPin, HIGH);
  digitalWrite(FanPin, HIGH);
  digitalWrite(ServoPin, LOW);
  digitalWrite(InA, LOW); // Pump OFF initially

  timer.setInterval(2000L, sendSensorData);

  // ⬇️ Start in automated servo mode
  startServoAutomation();
}

void connectToBlynk()
{
  while (!Blynk.connected()) {
    Serial.println("Connecting to Blynk...");
    Blynk.begin(BLYNK_AUTH_TOKEN, wifi, ssid, pass, "blynk.cloud", 80);
    delay(5000);
  }
  Serial.println("Connected to Blynk!");
}

void loop()
{
  if (!Blynk.connected()) {
    connectToBlynk();
  }

  Blynk.run();
  timer.run();

  float temperature = dht.readTemperature();

  // Auto mode: light
  if (!manualControl) {
    digitalWrite(RelayPin, temperature < 35 ? LOW : HIGH);
  }

  // Auto mode: fan
  if (!manualFanControl) {
    digitalWrite(FanPin, temperature > 35 ? LOW : HIGH);
  }

  // Auto or manual mode: pump
  if (manualPumpControl) {
    digitalWrite(InA, pumpManualState ? HIGH : LOW);
  } else {
    int waterLevel = analogRead(SensorPin);
    Serial.print("Water Level Sensor: ");
    Serial.println(waterLevel);

    if (waterLevel < 400) {
      digitalWrite(InA, HIGH);  // Turn pump ON
    } else {
      digitalWrite(InA, LOW);   // Turn pump OFF
    }
  }

  // Servo drive – uses fixed 1100 µs pulse when rotateServo == true
  if (rotateServo) {
    generateServoPulse(ServoPin, servoPulseWidth);
    delay(18); // ~20 ms frame
  }
}

// Manual PWM signal for servo
void generateServoPulse(int pin, int highTimeMicroseconds) {
  digitalWrite(pin, HIGH);
  delayMicroseconds(highTimeMicroseconds);
  digitalWrite(pin, LOW);
}

// ---------------------- Servo automation helpers ------------------------

void startServoAutomation() {
  // Enter auto mode: OFF for 60s first, then ON 10s / OFF 60s loop
  manualServoMode = false;
  servoAutoIsOn = false;   // start with OFF period
  rotateServo = false;

  if (servoTimerId != -1) {
    timer.deleteTimer(servoTimerId);
    servoTimerId = -1;
  }
  scheduleNextServoAuto(); // first toggle after 60s
}

void stopServoAutomation() {
  if (servoTimerId != -1) {
    timer.deleteTimer(servoTimerId);
    servoTimerId = -1;
  }
  servoAutoIsOn = false;
  rotateServo = false; // ensure servo is off when leaving auto
}

void scheduleNextServoAuto() {
  // If currently ON, next period is 10s; if OFF, next is 60s
  unsigned long next = servoAutoIsOn ? 10000UL : 60000UL;
  servoTimerId = timer.setTimeout(next, servoAutoCallback);
}

void servoAutoCallback() {
  // Toggle state and apply only if we are still in auto mode
  servoAutoIsOn = !servoAutoIsOn;
  if (!manualServoMode) {
    rotateServo = servoAutoIsOn; // ON for 10s, OFF for 60s pattern
  }
  scheduleNextServoAuto();
}

// ---------------------- BLYNK Controls ------------------------

BLYNK_WRITE(V3) {
  if (manualControl) {
    digitalWrite(RelayPin, param.asInt() == 1 ? LOW : HIGH);
  }
}

BLYNK_WRITE(V4) {
  manualControl = param.asInt();
  if (!manualControl) {
    float temperature = dht.readTemperature();
    digitalWrite(RelayPin, temperature < 35 ? LOW : HIGH);
  }
}

BLYNK_WRITE(V5) {
  if (manualFanControl) {
    digitalWrite(FanPin, param.asInt() == 1 ? LOW : HIGH);
  }
}

BLYNK_WRITE(V6) {
  manualFanControl = param.asInt();
  if (!manualFanControl) {
    float temperature = dht.readTemperature();
    digitalWrite(FanPin, temperature > 35 ? LOW : HIGH);
  }
}

// V7: Manual servo ON/OFF (only works when V8==1 / manualServoMode==true)
BLYNK_WRITE(V7) {
  if (manualServoMode) {
    rotateServo = (param.asInt() == 1);
  }
}

// V8: Servo mode selector — 0: Auto (1min OFF / 10s ON loop), 1: Manual (V7 controls)
BLYNK_WRITE(V8) {
  int mode = param.asInt();
  if (mode == 1) {
    manualServoMode = true;
    stopServoAutomation();   // stop the auto scheduler
    rotateServo = false;     // wait for V7 command
  } else {
    startServoAutomation();  // resume auto cycling
  }
}

BLYNK_WRITE(V11) {
  manualPumpControl = param.asInt(); // 1: manual, 0: auto
}

BLYNK_WRITE(V10) {
  pumpManualState = param.asInt(); // 1: ON, 0: OFF
}
