#include <Wire.h>
#include <U8g2lib.h>
#include <ThingSpeak.h>
#include <WiFiS3.h>           // kept only for ThingSpeak client
#include <Adafruit_NeoPixel.h>

// ======================================================
//                    OLED CONFIG (SSD1309 I2C)
// ======================================================
U8G2_SSD1309_128X64_NONAME2_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#define OLED_ADDR 0x3D

// ======================================================
//                    LED CONFIG
// ======================================================
#define LED_PIN    7
#define LED_COUNT  28
#define BRIGHTNESS 80

#define FRONT_START 14
#define LEFT_START  21
#define BACK_START  0
#define RIGHT_START 7
#define SEG_COUNT   7

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ======================================================
//                    MOTOR PINS
// ======================================================
#define EN_FL  5
#define IN1_FL 8
#define IN2_FL 9

#define EN_FR  6
#define IN1_FR 10
#define IN2_FR 11

#define EN_RL  3
#define IN1_RL 12
#define IN2_RL 13

#define EN_RR  4
#define IN1_RR A0
#define IN2_RR A1

// ======================================================
//                    ULTRASONIC SENSOR
// ======================================================
#define TRIG_PIN 2
#define ECHO_PIN 1

long duration;
int  distance;
int  rightDist, leftDist;

// ======================================================
//                    I2C - NANO SLAVE
// ======================================================
#define NANO_ADDR 8
// 12 bytes: float temp(4) + float hum(4) + int16 ldr(2) + int16 gas(2)

float nanoTemp = 0;
float nanoHum  = 0;
int   nanoLDR  = 0;
int   nanoGas  = 0;

void readNanoSensors() {
  Wire.requestFrom(NANO_ADDR, 12);
  if (Wire.available() >= 12) {
    byte buf[12];
    for (int i = 0; i < 12; i++) buf[i] = Wire.read();
    int16_t ldrRaw, gasRaw;
    memcpy(&nanoTemp, &buf[0], 4);
    memcpy(&nanoHum,  &buf[4], 4);
    memcpy(&ldrRaw,   &buf[8],  2);
    memcpy(&gasRaw,   &buf[10], 2);
    nanoLDR = (int)ldrRaw;
    nanoGas = (int)gasRaw;
  }
}

// Send movement command to Nano → triggers speaker pin
// K1=Forward  K2=Backward  K3=Left  K4=Right  K5=Diagonal(checking)
void sendNanoCommand(int cmd) {
  Wire.beginTransmission(NANO_ADDR);
  Wire.write(cmd);
  Wire.endTransmission();
}

// ======================================================
//                    WiFi + ThingSpeak
// ======================================================
const char* ssid         = "DIP-XPON-2.4G";
const char* password     = "12345678";
unsigned long myChannelNumber = 1;
const char* myWriteAPIKey     = "X1PKKJVH6NV63L8C";
WiFiClient tsClient;
IPAddress ip;

// ======================================================
//                    STATE
// ======================================================
String currentMode    = "IDLE";
String lastSentMode   = "";   // track so we only send I2C on mode change

// ======================================================
//                    RGB LED
// ======================================================
unsigned long ledTimer = 0;
uint8_t colorIndex = 0;
uint32_t rainbowColors[7];

// ======================================================
//                    TIMERS
// ======================================================
unsigned long lastNanoRead   = 0;
const unsigned long nanoInterval = 2000;   // read Nano sensors every 2s

unsigned long lastTSUpload   = 0;
const unsigned long tsInterval   = 20000;  // ThingSpeak every 20s

// ======================================================
//                    OLED HELPERS
// ======================================================
void blinkAllRainbow() {
  if (millis() - ledTimer >= 150) {
    ledTimer = millis();
    for (int i = 0; i < LED_COUNT; i++)
      strip.setPixelColor(i, rainbowColors[colorIndex]);
    strip.show();
    colorIndex++;
    if (colorIndex >= 7) colorIndex = 0;
  }
}

void scrollIntro() {
  const char* line1 = "SCHOOLNET PRESENTS";
  const char* line2 = "BOTFINITY";
  u8g2.setFont(u8g2_font_6x12_tf);
  int w1 = u8g2.getStrWidth(line1);
  int w2 = u8g2.getStrWidth(line2);
  int centerX1 = (128 - w1) / 2;
  int centerX2 = (128 - w2) / 2;
  for (int pos = -w1; pos <= centerX1; pos++) {
    u8g2.clearBuffer();
    u8g2.drawStr(pos, 20, line1);
    u8g2.drawStr((pos - centerX1 + centerX2), 40, line2);
    u8g2.sendBuffer();
    blinkAllRainbow();
    delay(15);
  }
  delay(1000);
}

void showBootScreen() {
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x12_tf);
    u8g2.drawStr(10, 20, "SCHOOLNET PRESENTS");
    u8g2.drawStr(37, 40, "BOTFINITY");
    u8g2.sendBuffer();
    blinkAllRainbow();
  }
}

// oledStatus lines set by obstacle logic — OLED always shows
// sensor data on top 2 rows + live movement/obstacle status on bottom 2 rows
String oledStatus1 = "Starting...";
String oledStatus2 = "";

void updateOLED() {
  int ldrBit = (nanoLDR < 512) ? 1 : 0;  // 1=good light, 0=dark

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);

  String l1 = "T:" + String(nanoTemp, 1) + "C H:" + String(nanoHum, 1) + "%";
  String l2 = "LDR:" + String(ldrBit) + "  Gas:" + String(nanoGas);

  u8g2.drawStr(0, 13, l1.c_str());
  u8g2.drawStr(0, 27, l2.c_str());
  u8g2.drawStr(0, 43, oledStatus1.c_str());
  u8g2.drawStr(0, 57, oledStatus2.c_str());

  u8g2.sendBuffer();
}

// ======================================================
//                    LED HELPERS
// ======================================================
void clearLED() { strip.clear(); strip.show(); }

void glowSegment(int start, uint8_t r, uint8_t g, uint8_t b) {
  clearLED();
  for (int i = start; i < start + SEG_COUNT; i++)
    strip.setPixelColor(i, strip.Color(r, g, b));
  strip.show();
}

// ======================================================
//                    MOTOR FUNCTIONS
//   Each also sends I2C command to Nano for speaker
//   only when direction actually changes (lastSentMode)
// ======================================================
void setSpeed(int spd) {
  analogWrite(EN_FL, spd);
  analogWrite(EN_FR, spd);
  analogWrite(EN_RL, spd);
  analogWrite(EN_RR, spd);
}

void stopMotors() {
  digitalWrite(IN1_FL, LOW); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_FR, LOW); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RL, LOW); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_RR, LOW); digitalWrite(IN2_RR, LOW);
  currentMode = "STOP";
}

void forward() {
  if (lastSentMode != "FORWARD") { sendNanoCommand(1); lastSentMode = "FORWARD"; }
  setSpeed(150);
  digitalWrite(IN1_FL, LOW);  digitalWrite(IN2_FL, HIGH);
  digitalWrite(IN1_FR, LOW);  digitalWrite(IN2_FR, HIGH);
  digitalWrite(IN1_RL, LOW);  digitalWrite(IN2_RL, HIGH);
  digitalWrite(IN1_RR, LOW);  digitalWrite(IN2_RR, HIGH);
  currentMode = "FORWARD";
  glowSegment(FRONT_START, 0, 255, 0);
}

void backward() {
  if (lastSentMode != "BACKWARD") { sendNanoCommand(2); lastSentMode = "BACKWARD"; }
  setSpeed(150);
  digitalWrite(IN1_FL, HIGH); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_FR, HIGH); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RL, HIGH); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_RR, HIGH); digitalWrite(IN2_RR, LOW);
  currentMode = "BACKWARD";
  glowSegment(BACK_START, 0, 0, 255);
}

void left() {
  if (lastSentMode != "LEFT") { sendNanoCommand(3); lastSentMode = "LEFT"; }
  setSpeed(200);
  digitalWrite(IN1_FL, LOW);  digitalWrite(IN2_FL, HIGH);
  digitalWrite(IN1_RL, LOW);  digitalWrite(IN2_RL, HIGH);
  digitalWrite(IN1_FR, HIGH); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RR, HIGH); digitalWrite(IN2_RR, LOW);
  currentMode = "LEFT";
  glowSegment(LEFT_START, 255, 255, 0);
}

void right() {
  if (lastSentMode != "RIGHT") { sendNanoCommand(4); lastSentMode = "RIGHT"; }
  setSpeed(200);
  digitalWrite(IN1_FL, HIGH); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_RL, HIGH); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_FR, LOW);  digitalWrite(IN2_FR, HIGH);
  digitalWrite(IN1_RR, LOW);  digitalWrite(IN2_RR, HIGH);
  currentMode = "RIGHT";
  glowSegment(RIGHT_START, 0, 255, 255);
}

// ======================================================
//                    ULTRASONIC
// ======================================================
int getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration == 0) return 0;
  return duration * 0.034 / 2;
}

int checkRightDistance() {
  right();
  delay(400);
  stopMotors();
  delay(200);
  return getDistance();
}

int checkLeftDistance() {
  left();
  delay(600);
  stopMotors();
  delay(200);
  return getDistance();
}

// ======================================================
//                    SETUP
// ======================================================
void setup() {
  Serial.begin(115200);

  // Motor pins
  pinMode(EN_FL, OUTPUT); pinMode(IN1_FL, OUTPUT); pinMode(IN2_FL, OUTPUT);
  pinMode(EN_FR, OUTPUT); pinMode(IN1_FR, OUTPUT); pinMode(IN2_FR, OUTPUT);
  pinMode(EN_RL, OUTPUT); pinMode(IN1_RL, OUTPUT); pinMode(IN2_RL, OUTPUT);
  pinMode(EN_RR, OUTPUT); pinMode(IN1_RR, OUTPUT); pinMode(IN2_RR, OUTPUT);

  // Ultrasonic
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // NeoPixel
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();

  rainbowColors[0] = strip.Color(255, 0,   0);
  rainbowColors[1] = strip.Color(0,   255, 0);
  rainbowColors[2] = strip.Color(0,   0,   255);
  rainbowColors[3] = strip.Color(255, 255, 0);
  rainbowColors[4] = strip.Color(0,   255, 255);
  rainbowColors[5] = strip.Color(255, 0,   255);
  rainbowColors[6] = strip.Color(255, 255, 255);

  // I2C as master + OLED
  Wire.begin();
  Wire.setClock(100000);
  u8g2.setI2CAddress(OLED_ADDR << 1);
  u8g2.begin();

  // Boot animation
  scrollIntro();
  showBootScreen();

  // WiFi for ThingSpeak only
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(0, 20, "WiFi Connecting");
  u8g2.drawStr(0, 40, "Please wait...");
  u8g2.sendBuffer();

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }

  // Wait until DHCP assigns a real IP (not 0.0.0.0)
  while (WiFi.localIP() == INADDR_NONE) { delay(100); }
  ip = WiFi.localIP();

  Serial.println("\nWiFi Connected: " + ip.toString());

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(0, 20, "WiFi Connected!");
  u8g2.drawStr(0, 40, ip.toString().c_str());
  u8g2.sendBuffer();
  delay(1500);

  ThingSpeak.begin(tsClient);

  lastNanoRead   = millis();
  lastTSUpload   = millis();
}

// ======================================================
//                    LOOP
// ======================================================
void loop() {
  unsigned long currentMillis = millis();

  // ---- Read Nano sensors periodically ----
  if (currentMillis - lastNanoRead >= nanoInterval) {
    readNanoSensors();
    lastNanoRead = currentMillis;
  }

  // ---- ThingSpeak upload ----
  if (currentMillis - lastTSUpload >= tsInterval) {
    ThingSpeak.setField(1, nanoTemp);
    ThingSpeak.setField(2, nanoHum);
    ThingSpeak.setField(3, (nanoLDR < 512) ? 1 : 0);
    ThingSpeak.setField(4, nanoGas);
    ThingSpeak.setField(5, distance);
    unsigned long result = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);
    if (result == 200) Serial.println("ThingSpeak OK");
    else { Serial.print("ThingSpeak failed: "); Serial.println(result); }
    lastTSUpload = currentMillis;
  }

  // ---- Obstacle Avoidance ----
  distance = getDistance();

  if (distance > 30 || distance == 0) {
    // Path clear → forward, trigger K1 on Nano
    forward();
    oledStatus1 = "Dist:" + String(distance) + "cm FWD";
    oledStatus2 = "Mode: FORWARD";
    updateOLED();

  } else {
    // Obstacle detected → stop and scan
    stopMotors();
    lastSentMode = "";  // reset so next direction triggers speaker

    oledStatus1 = "Dist:" + String(distance) + "cm";
    oledStatus2 = "Obstacle! Scanning";
    updateOLED();
    delay(600);

    // ---- Retry loop: try up to 3 times to find a clear side ----
    bool routeFound = false;
    int  attempts   = 0;

    while (!routeFound && attempts < 3) {
      attempts++;

      rightDist = checkRightDistance();
      oledStatus1 = "Try " + String(attempts) + "/3";
      oledStatus2 = "R:" + String(rightDist) + "cm";
      updateOLED();
      delay(600);

      leftDist = checkLeftDistance();
      oledStatus2 = "R:" + String(rightDist) + " L:" + String(leftDist);
      updateOLED();
      delay(600);

      if (rightDist > 30 || leftDist > 30) {
        routeFound = true;

        if (rightDist > leftDist) {
          right();   // K4
          oledStatus1 = "Going RIGHT";
          oledStatus2 = "R:" + String(rightDist) + "cm clear";
        } else {
          left();    // K3
          oledStatus1 = "Going LEFT";
          oledStatus2 = "L:" + String(leftDist) + "cm clear";
        }
        updateOLED();
        delay(600);

      } else {
        stopMotors();
        oledStatus1 = "Both blocked!";
        oledStatus2 = "Retry " + String(attempts) + "/3...";
        updateOLED();
        delay(500);
      }
    }

    // ---- All retries exhausted → go BACKWARD (K2) ----
    if (!routeFound) {
      backward();   // K2
      oledStatus1 = "STUCK! Backing up";
      oledStatus2 = "Mode: BACKWARD";
      updateOLED();
      delay(1000);
      stopMotors();
      lastSentMode = "";
      delay(500);
    }
  }
}
