#include <Wire.h>
#include <U8g2lib.h>
#include <WiFiS3.h>
#include <Adafruit_NeoPixel.h>

// ======================================================
// OLED CONFIG (SSD1309 I2C)
// ======================================================
U8G2_SSD1309_128X64_NONAME2_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#define OLED_ADDR 0x3D

String currentMode = "IDLE";

// ======================================================
// STARTUP RGB ANIMATION
// ======================================================
unsigned long ledTimer = 0;
uint8_t colorIndex = 0;

uint32_t rainbowColors[7];

// ======================================================
// LED CONFIG
// ======================================================
#define LED_PIN 7
#define LED_COUNT 28
#define BRIGHTNESS 80

#define FRONT_START 0
#define LEFT_START 7
#define BACK_START 14
#define RIGHT_START 21
#define SEG_COUNT 7

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ======================================================
// WiFi Server (KEPT)
// ======================================================
WiFiServer server(80);

// ======================================================
// MOTOR PINS
// ======================================================
#define EN_FL 5
#define IN1_FL 8
#define IN2_FL 9

#define EN_FR 6
#define IN1_FR 10
#define IN2_FR 11

#define EN_RL 3
#define IN1_RL 12
#define IN2_RL 13

#define EN_RR 4
#define IN1_RR A0
#define IN2_RR A1

// ======================================================
// ULTRASONIC
// ======================================================
#define TRIG_PIN 2
#define ECHO_PIN 1

long duration;
int distance;
int rightDist, leftDist;

// ======================================================
// OLED HELPERS (STRUCTURE PRESERVED)
// ======================================================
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

    blinkAllRainbow();   // 🔥 RGB active during scroll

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

    blinkAllRainbow();   // 🔥 RGB active during boot screen
  }
}

void showStatus() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(35, 20, "BOTFINITY");

  String modeLine = "MODE: " + currentMode;
  u8g2.drawStr(10, 40, modeLine.c_str());
  u8g2.sendBuffer();
}

// ======================================================
// LED HELPERS (UNCHANGED)
// ======================================================
void clearLED(){ strip.clear(); strip.show(); }

void glowSegment(int start,uint8_t r,uint8_t g,uint8_t b){
  clearLED();
  for(int i=start;i<start+SEG_COUNT;i++)
    strip.setPixelColor(i,strip.Color(r,g,b));
  strip.show();
}
void blinkAllRainbow() {

  if (millis() - ledTimer >= 150) {
    ledTimer = millis();

    for (int i = 0; i < LED_COUNT; i++) {
      strip.setPixelColor(i, rainbowColors[colorIndex]);
    }

    strip.show();

    colorIndex++;
    if (colorIndex >= 7) colorIndex = 0;
  }
}

// ======================================================
// MOTOR FUNCTIONS (ALL KEPT INCLUDING backward())
// ======================================================
void stopMotors() {
  digitalWrite(IN1_FL, LOW); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_FR, LOW); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RL, LOW); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_RR, LOW); digitalWrite(IN2_RR, LOW);
}

void setSpeed(int spd) {
  analogWrite(EN_FL, spd);
  analogWrite(EN_FR, spd);
  analogWrite(EN_RL, spd);
  analogWrite(EN_RR, spd);
}

void forward() {
  setSpeed(150);
  digitalWrite(IN1_FL, LOW); digitalWrite(IN2_FL, HIGH);
  digitalWrite(IN1_FR, LOW); digitalWrite(IN2_FR, HIGH);
  digitalWrite(IN1_RL, LOW); digitalWrite(IN2_RL, HIGH);
  digitalWrite(IN1_RR, LOW); digitalWrite(IN2_RR, HIGH);
  currentMode="FORWARD";
  glowSegment(FRONT_START,0,255,0);
}

void backward() {   // KEPT FOR WIFI
  setSpeed(150);
  digitalWrite(IN1_FL, HIGH); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_FR, HIGH); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RL, HIGH); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_RR, HIGH); digitalWrite(IN2_RR, LOW);
  currentMode="BACKWARD";
  glowSegment(BACK_START,0,0,255);
}

void left() {
  setSpeed(200);
  digitalWrite(IN1_FL, LOW); digitalWrite(IN2_FL, HIGH);
  digitalWrite(IN1_RL, LOW); digitalWrite(IN2_RL, HIGH);
  digitalWrite(IN1_FR, HIGH); digitalWrite(IN2_FR, LOW);
  digitalWrite(IN1_RR, HIGH); digitalWrite(IN2_RR, LOW);
  currentMode="LEFT";
  glowSegment(LEFT_START,255,255,0);
}

void right() {
  setSpeed(200);
  digitalWrite(IN1_FL, HIGH); digitalWrite(IN2_FL, LOW);
  digitalWrite(IN1_RL, HIGH); digitalWrite(IN2_RL, LOW);
  digitalWrite(IN1_FR, LOW); digitalWrite(IN2_FR, HIGH);
  digitalWrite(IN1_RR, LOW); digitalWrite(IN2_RR, HIGH);
  currentMode="RIGHT";
  glowSegment(RIGHT_START,0,255,255);
}

// ======================================================
// DISTANCE FUNCTIONS (UNCHANGED)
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
// SETUP
// ======================================================
void setup() {
  Serial.begin(115200);

  pinMode(EN_FL, OUTPUT); pinMode(IN1_FL, OUTPUT); pinMode(IN2_FL, OUTPUT);
  pinMode(EN_FR, OUTPUT); pinMode(IN1_FR, OUTPUT); pinMode(IN2_FR, OUTPUT);
  pinMode(EN_RL, OUTPUT); pinMode(IN1_RL, OUTPUT); pinMode(IN2_RL, OUTPUT);
  pinMode(EN_RR, OUTPUT); pinMode(IN1_RR, OUTPUT); pinMode(IN2_RR, OUTPUT);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
  // Initialize rainbow colors
  rainbowColors[0] = strip.Color(255,0,0);
  rainbowColors[1] = strip.Color(0,255,0);
  rainbowColors[2] = strip.Color(0,0,255);
  rainbowColors[3] = strip.Color(255,255,0);
  rainbowColors[4] = strip.Color(0,255,255);
  rainbowColors[5] = strip.Color(255,0,255);
  rainbowColors[6] = strip.Color(255,255,255);

  // ---- OLED INIT ----
  Wire.begin();
  Wire.setClock(100000);
  u8g2.setI2CAddress(0x3D << 1);
  u8g2.begin();

  // ---- ORIGINAL ANIMATION ----
  scrollIntro();
  showBootScreen();
}

// ======================================================
// LOOP (STRUCTURE SAME AS ORIGINAL)
// ======================================================
void loop() {

  distance = getDistance();

  if (distance > 30 || distance == 0) {
    forward();
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x12_tf);
    u8g2.drawStr(0,15,("Dist: "+String(distance)+" cm").c_str());
    u8g2.drawStr(0,35,"Moving Forward");
    u8g2.sendBuffer();
  }

  else {
    stopMotors();
    u8g2.clearBuffer();
    u8g2.drawStr(0,15,("Dist: "+String(distance)+" cm").c_str());
    u8g2.drawStr(0,35,"Checking Path");
    u8g2.sendBuffer();
    delay(600);

    rightDist = checkRightDistance();
    u8g2.clearBuffer();
    u8g2.drawStr(0,25,("Right: "+String(rightDist)).c_str());
    u8g2.sendBuffer();
    delay(600);

    leftDist = checkLeftDistance();
    u8g2.clearBuffer();
    u8g2.drawStr(0,25,("Left: "+String(leftDist)).c_str());
    u8g2.sendBuffer();
    delay(600);

    if (rightDist > leftDist) {
      right();
      u8g2.clearBuffer();
      u8g2.drawStr(0,25,"Going Right");
    } else {
      left();
      u8g2.clearBuffer();
      u8g2.drawStr(0,25,"Going Left");
    }

    u8g2.sendBuffer();
    delay(600);
  }
}