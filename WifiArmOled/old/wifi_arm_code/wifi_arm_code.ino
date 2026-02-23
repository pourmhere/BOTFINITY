#include <WiFiS3.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_PWMServoDriver.h>
#include <Adafruit_NeoPixel.h>
// ======================================================
//                    LED CONFIG
// ======================================================
#define LED_PIN    7
#define LED_COUNT  28
#define BRIGHTNESS 80

#define FRONT_START 0
#define LEFT_START  7
#define BACK_START  14
#define RIGHT_START 21
#define SEG_COUNT   7

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ======================================================
//                USER CONTROL VARIABLES
// ======================================================

// Motor speed (0–255)
int MOTOR_SPEED = 200;

// Step movement time (milliseconds) – controls distance
int STEP_TIME = 300;   // 5 cm example

// Delay after stopping (ms) – optional
int STOP_DELAY = 50;


// ======================================================
//                WiFi Config
// ======================================================
const char* ssid = "UNO_R4_WIFI_with_ARM";
const char* password = "12345678";

WiFiServer server(80);

// LCD setup
LiquidCrystal_I2C lcd(0x27, 16, 2);

String currentMode = "IDLE";

// ====== PCA9685 ======
Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x40);

// ====== MG90S PULSE LIMITS ======
#define SERVOMIN 102   // 0.5ms pulse
#define SERVOMAX 512   // 2.5ms pulse

// Convert angle (0–180°) → PCA9685 pulse
int angleToPulse(int ang) {
  return map(ang, 0, 180, SERVOMIN, SERVOMAX);
}

// ====== Smooth movement variables ======
int targetX = 90, currentX = 90;
int targetY = 90, currentY = 90;
int targetZ = 90, currentZ = 90;
int targetW = 90, currentW = 90;

unsigned long lastMove = 0;

const int moveInterval = 5;  // smooth + fast
const int servoStep = 3;     // 3-degree step each 5ms

// =====================================================
// Smooth Movement
// =====================================================
void smoothMove() {
  unsigned long now = millis();
  if (now - lastMove < moveInterval) return;
  lastMove = now;

  // ---- X ----
  if (currentX < targetX) currentX += servoStep;
  else if (currentX > targetX) currentX -= servoStep;
  currentX = constrain(currentX, 0, 180);
  pwm.setPWM(0, 0, angleToPulse(currentX));

  // ---- Y ----
  if (currentY < targetY) currentY += servoStep;
  else if (currentY > targetY) currentY -= servoStep;
  currentY = constrain(currentY, 0, 180);
  pwm.setPWM(1, 0, angleToPulse(currentY));

  // ---- Z ----
  if (currentZ < targetZ) currentZ += servoStep;
  else if (currentZ > targetZ) currentZ -= servoStep;
  currentZ = constrain(currentZ, 0, 180);
  pwm.setPWM(2, 0, angleToPulse(currentZ));

  // ---- W ----
  if (currentW < targetW) currentW += servoStep;
  else if (currentW > targetW) currentW -= servoStep;
  currentW = constrain(currentW, 0, 180);
  pwm.setPWM(3, 0, angleToPulse(currentW));
}

// ======================================================
//                     MOTOR CONTROL
// ======================================================

// ----------------- ADDED: mecanum pinout from below code -----------------
// Front Left
#define EN_FL 5
#define IN1_FL 8
#define IN2_FL 9

// Front Right
#define EN_FR 6
#define IN1_FR 10
#define IN2_FR 11

// Rear Left
#define EN_RL 3
#define IN1_RL 12
#define IN2_RL 13

// Rear Right
#define EN_RR 4
#define IN1_RR A0
#define IN2_RR A1

int speedVal = 180; // will initialize from MOTOR_SPEED in setup


// ======================================================
//                STOP BLINK
// ======================================================
bool stopBlink = true;
bool blinkState = false;
unsigned long blinkTimer = 0;

//RGB LED
unsigned long ledTimer = 0;
uint8_t colorIndex = 0;

uint32_t rainbowColors[] = {
  strip.Color(255, 0, 0),    // Red
  strip.Color(0, 255, 0),    // Green
  strip.Color(0, 0, 255),    // Blue
  strip.Color(255, 255, 0),  // Yellow
  strip.Color(0, 255, 255),  // Cyan
  strip.Color(255, 0, 255),  // Magenta
  strip.Color(255, 255, 255) // White
};

// ======================================================
//                LCD HELPERS
// ======================================================
void scrollText(const char* text, int row, int delayTime) {
  int len = strlen(text);

  for (int pos = 16; pos >= -len; pos--) {
    lcd.clear();
    lcd.setCursor(pos, row);
    lcd.print(text);

    // 🌈 RGB BLINK WHILE SCROLLING
    blinkAllRainbow();

    delay(delayTime);
  }
}

void showBootScreen() {
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("SCHOOLNET PRESENTS");
  lcd.setCursor(0,1);
  lcd.print("   BOTFINITY");
}

void showStatus() {
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("IP:");
  lcd.print(WiFi.localIP());
  lcd.setCursor(0,1);
  lcd.print("MODE:");
  lcd.print(currentMode);
}

// ======================================================
//                LED HELPERS
// ======================================================
//RGB
void blinkAllRainbow() {
  if (millis() - ledTimer >= 200) {
    ledTimer = millis();

    for (int i = 0; i < LED_COUNT; i++) {
      strip.setPixelColor(i, rainbowColors[colorIndex]);
    }
    strip.show();

    colorIndex++;
    if (colorIndex >= 7) colorIndex = 0;
  }
}


//
void clearLED(){
  strip.clear();
  strip.show();
}


void glowSegment(int start,uint8_t r,uint8_t g,uint8_t b){
  stopBlink=false;
  clearLED();
  for(int i=start;i<start+SEG_COUNT;i++)
    strip.setPixelColor(i,strip.Color(r,g,b));
  strip.show();
}

void glowTwo(int s1,int s2,uint8_t r,uint8_t g,uint8_t b){
  stopBlink=false;
  clearLED();
  for(int i=s1;i<s1+SEG_COUNT;i++)
    strip.setPixelColor(i,strip.Color(r,g,b));
  for(int i=s2;i<s2+SEG_COUNT;i++)
    strip.setPixelColor(i,strip.Color(r,g,b));
  strip.show();
}

void blinkStopRed(){
  if(millis()-blinkTimer>=500){
    blinkTimer=millis();
    blinkState=!blinkState;
    for(int i=0;i<LED_COUNT;i++)
      strip.setPixelColor(i, blinkState ? strip.Color(255,0,0) : 0);
    strip.show();
  }
}


// -------- MOTOR DRIVER helper --------
void motor(int en, int in1, int in2, bool dir, int spd) {
  digitalWrite(in1, dir ? HIGH : LOW);
  digitalWrite(in2, dir ? LOW : HIGH);
  analogWrite(en, spd);
}

void stopMotor(int en, int in1, int in2) {
  digitalWrite(in1, LOW);
  digitalWrite(in2, LOW);
  analogWrite(en, 0);
}

// SHORTCUTS
void FL(bool d,int s){ motor(EN_FL,IN1_FL,IN2_FL,d,s); 
  
}
void FR(bool d,int s){ motor(EN_FR,IN1_FR,IN2_FR,d,s);
 
 }
void RL(bool d,int s){ motor(EN_RL,IN1_RL,IN2_RL,d,s);

   }
void RR(bool d,int s){ motor(EN_RR,IN1_RR,IN2_RR,d,s); 

}
// MOVEMENTS
void stopBot(){
  stopMotor(EN_FL,IN1_FL,IN2_FL);
  stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL);
  stopMotor(EN_RR,IN1_RR,IN2_RR);
  currentMode="STOP";
  stopBlink=true;
  showBootScreen();
}

void backward(){ FL(1,speedVal); FR(1,speedVal); RL(1,speedVal); RR(1,speedVal); 
 currentMode="BACKWARD";
  glowSegment(BACK_START,0,0,255);
  showStatus();
}
void forward(){ FL(0,speedVal); FR(0,speedVal); RL(0,speedVal); RR(0,speedVal);
currentMode="FORWARD";
  glowSegment(FRONT_START,0,255,0);
  showStatus();
 }

void rotateRight(){ FL(0,speedVal); FR(1,speedVal); RL(0,speedVal); RR(1,speedVal); 
currentMode="ROTATE R";
  glowTwo(LEFT_START,RIGHT_START,255,165,0);
  showStatus();
}
void rotateLeft(){ FL(1,speedVal); FR(0,speedVal); RL(1,speedVal); RR(0,speedVal);
currentMode="ROTATE L";
  glowTwo(LEFT_START,RIGHT_START,128,0,128);
  showStatus();
 }

// TRUE MECANUM STRAFE
void strafeRight(){ FL(0,speedVal); FR(1,speedVal); RL(1,speedVal); RR(0,speedVal);
currentMode="RIGHT";
  glowSegment(RIGHT_START,0,255,255);
  showStatus();
 }
void strafeLeft(){ FL(1,speedVal); FR(0,speedVal); RL(0,speedVal); RR(1,speedVal); 
 currentMode="LEFT";
  glowSegment(LEFT_START,255,255,0);
  showStatus();
}

// DIAGONALS
void diagBR(){ stopBot(); FR(1,speedVal); RL(1,speedVal); 
FR(1,speedVal); RL(1,speedVal);
  currentMode="DIAG BR";
  glowTwo(BACK_START,RIGHT_START,180,0,255);
  showStatus();
}//diagFL
void diagBL(){ stopBot(); FL(1,speedVal); RR(1,speedVal); 
 currentMode="DIAG BL";
  glowTwo(BACK_START,LEFT_START,0,255,200);
  showStatus();
}//diagFR
void diagFL(){ stopBot(); FR(0,speedVal); RL(0,speedVal); 
 currentMode="DIAG FL";
  glowTwo(FRONT_START,LEFT_START,255,20,147);
  showStatus();
}//diagBL
void diagFR(){ stopBot(); FL(0,speedVal); RR(0,speedVal);
  currentMode="DIAG FR";
  glowTwo(FRONT_START,RIGHT_START,255,255,255);
  showStatus();
 }//diagBR

// ----------------- END ADDED CODE -----------------

void stopMotors() {
  // use the new stopBot to stop all four motors
  stopBot();

  // delay(STOP_DELAY);

  // currentMode = "STOPPED";
  // lcd.clear();
  // lcd.setCursor(0, 0);
  // lcd.print("Status: asdas");
  // Serial.println("STOPPED");
}

// Raw motor movements (no stop inside)
// Re-use the mecanum movement functions (these are "raw" sets of motor outputs)
void forwardRaw() {
  forward();
  // lcd.clear();
  // lcd.setCursor(0, 0);
  // lcd.print("Moving: FORWARD");
  // Serial.println("FORWARD");
}

void backwardRaw() {
  backward();
  // lcd.clear();
  // lcd.setCursor(0, 0);
  // lcd.print("Moving: BACKWARD");
  // Serial.println("BACKWARD");
}

void leftRaw() {
  // map original LEFT to strafe left for mecanum
  strafeLeft();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Turning: LEFT");
  Serial.println("LEFT");
}

void rightRaw() {
  // map original RIGHT to strafe right for mecanum
  strafeRight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Turning: RIGHT");
  Serial.println("RIGHT");
}

// Additional raw functions for rotate & diagonals (not present earlier but added)
void rotateLeftRaw() {
  rotateLeft();
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Rotate: LEFT");
  Serial.println("ROTATE LEFT");
}

void rotateRightRaw() {
  rotateRight();
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Rotate: RIGHT");
  Serial.println("ROTATE RIGHT");
}

void diagFLRaw() { diagFL(); lcd.clear(); lcd.print("Diag: FL"); Serial.println("DIAG FL"); }
void diagFRRaw() { diagFR(); lcd.clear(); lcd.print("Diag: FR"); Serial.println("DIAG FR"); }
void diagBLRaw() { diagBL(); lcd.clear(); lcd.print("Diag: BL"); Serial.println("DIAG BL"); }
void diagBRRaw() { diagBR(); lcd.clear(); lcd.print("Diag: BR"); Serial.println("DIAG BR"); }

// ======================================================
//           MOVE ONE STEP (uses user variables)
// ======================================================
void moveStep(void (*direction)(), String label) {
  // ensure speedVal follows MOTOR_SPEED
  speedVal = MOTOR_SPEED;

  direction();        // run direction
  delay(STEP_TIME);   // movement time (5 cm or custom)
  stopMotors();       // auto stop

  currentMode = label;
}

// ======================================================
//                     SETUP
// (combined initialization for motors, LCD, WiFi, PCA9685)
// ======================================================
void setup() {
  Serial.begin(115200);

  // Motor pins - from added mecanum pinout
  pinMode(EN_FL, OUTPUT); pinMode(IN1_FL, OUTPUT); pinMode(IN2_FL, OUTPUT);
  pinMode(EN_FR, OUTPUT); pinMode(IN1_FR, OUTPUT); pinMode(IN2_FR, OUTPUT);
  pinMode(EN_RL, OUTPUT); pinMode(IN1_RL, OUTPUT); pinMode(IN2_RL, OUTPUT);
  pinMode(EN_RR, OUTPUT); pinMode(IN1_RR, OUTPUT); pinMode(IN2_RR, OUTPUT);

  // initialize motors stopped

  // initialize speedVal from MOTOR_SPEED
  speedVal = MOTOR_SPEED;


  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
  
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
    scrollText("SCHOOLNET PRESENTS", 0, 220);
     showBootScreen();
  // lcd.print("WiFi Robot Booting");

  if (!WiFi.beginAP(ssid, password)) {
    lcd.setCursor(0, 1);
    lcd.print("WiFi Error!");
    while (true);
  }

  IPAddress ip = WiFi.localIP();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Ready:");
  lcd.setCursor(0, 1);
  lcd.print(ip);

  server.begin();
  stopMotors();

  // PCA9685 Setup
  pwm.begin();
  pwm.setPWMFreq(50);  // MG90S works BEST at 50Hz
  delay(10);

  // Move all servos to center
  pwm.setPWM(0, 0, angleToPulse(90));
  pwm.setPWM(1, 0, angleToPulse(90));
  pwm.setPWM(2, 0, angleToPulse(90));
  pwm.setPWM(3, 0, angleToPulse(90));
  stopBot();

}

// ======================================================
//                 WEB PAGE (combined UI)
//  Motor buttons at top, servo sliders below (as requested)
//  --- UPDATED layout to the requested grid using same CSS ---
// ======================================================
String getWebPage() {
  String html = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>WiFi Robot & Servo Control</title><style>";
  html += "body{text-align:center;font-family:Arial;background:#f4f6f8;padding:10px;}";

  // buttons
  html += "button{width:120px;height:70px;margin:6px;font-size:18px;border:none;border-radius:10px;background:#2196F3;color:white;}";
  html += "button:active{background:#1976D2;}";

  // servo sliders box
  html += ".servoBox{margin-top:20px;padding:12px;border-radius:10px;background:#fff;box-shadow:0 0 6px rgba(0,0,0,0.08);}"; 
  html += "input[type=range]{width:85%;} label{font-weight:bold;} .val{font-weight:bold;margin-left:6px;}";

  html += ".mode{margin-top:12px;font-size:18px;font-weight:bold;color:#333;}";
  html += "</style>";
  html += "<script>";

  // JS functions: move and servo control
  // Note: we use single-letter endpoints and new mecanum endpoints as requested
  html += "function sendCmd(path,label){fetch(path); if(label) document.getElementById('mode').innerText='Last Step: '+label;}";
  html += "function sendServo(){";
  html += "  const x = document.getElementById('xSlider').value;";
  html += "  const y = document.getElementById('ySlider').value;";
  html += "  const z = document.getElementById('zSlider').value;";
  html += "  const w = document.getElementById('wSlider').value;";
  html += "  fetch(`/control?x=${x}&y=${y}&z=${z}&w=${w}`.replace('${x}',x).replace('${y}',y).replace('${z}',z).replace('${w}',w));";
  html += "  document.getElementById('xVal').innerText = x;";
  html += "  document.getElementById('yVal').innerText = y;";
  html += "  document.getElementById('zVal').innerText = z;";
  html += "  document.getElementById('wVal').innerText = w;";
  html += "}";
  html += "function adjust(axis,step){ let s = document.getElementById(axis+'Slider'); s.value = Math.min(180, Math.max(0, parseInt(s.value) + step)); sendServo(); }";
  html += "</script></head><body>";

  html += "<h2>WiFi Robot</h2>";

  // Layout per user's requested format:
  // Row1: diagFL, FORWARD, diagFR
  html += "<div>";
  html += "<div>";
  html += "<button onclick=\"sendCmd('/DFL','DIAG FL')\">DIAG FL</button>";
  html += "<button onclick=\"sendCmd('/F','FORWARD')\">FORWARD</button>";
  html += "<button onclick=\"sendCmd('/DFR','DIAG FR')\">DIAG FR</button>";
  html += "</div>";

  // Row2: LEFT (large spacing) RIGHT
  html += "<div style='margin-top:8px;'>";
  html += "<button onclick=\"sendCmd('/SL','STRAFE LEFT')\">LEFT</button>";
  html += "<span style='display:inline-block;width:120px;'></span>";
  html += "<button onclick=\"sendCmd('/SR','STRAFE RIGHT')\">RIGHT</button>";
  html += "</div>";

  // Row3: diagBL, BACKWARD, diagBR
  html += "<div style='margin-top:8px;'>";
  html += "<button onclick=\"sendCmd('/DBL','DIAG BL')\">DIAG BL</button>";
  html += "<button onclick=\"sendCmd('/B','BACKWARD')\">BACKWARD</button>";
  html += "<button onclick=\"sendCmd('/DBR','DIAG BR')\">DIAG BR</button>";
  html += "</div>";

  // Row4: rotate left, STOP, rotate right
  html += "<div style='margin-top:12px;'>";
  html += "<button onclick=\"sendCmd('/TL','ROTATE LEFT')\">Rotate L</button>";
  html += "<button onclick=\"sendCmd('/S','STOP')\">STOP</button>";
  html += "<button onclick=\"sendCmd('/TR','ROTATE RIGHT')\">Rotate R</button>";
  html += "</div>";

  html += "</div>";

  html += "<div id='mode' class='mode'>Last Step: " + currentMode + "</div>";

  // --- servo sliders (below buttons) ---
  html += "<div class='servoBox'>";
  html += "<h3>ARM Controller</h3>";

  html += "<div><label>CLAW</label><br>";
  html += "<input id='xSlider' type='range' min='0' max='180' value='" + String(targetX) + "' oninput='sendServo()'>";
  html += "<span class='val'>X: <span id='xVal'>" + String(targetX) + "</span></span>";
  html += " <button onclick=\"adjust('x',-5)\">-</button> <button onclick=\"adjust('x',5)\">+</button>";
  html += "</div><hr>";

  html += "<div><label>SECOND ARM</label><br>";
  html += "<input id='ySlider' type='range' min='0' max='180' value='" + String(targetY) + "' oninput='sendServo()'>";
  html += "<span class='val'>Y: <span id='yVal'>" + String(targetY) + "</span></span>";
  html += " <button onclick=\"adjust('y',-5)\">-</button> <button onclick=\"adjust('y',5)\">+</button>";
  html += "</div><hr>";

  html += "<div><label>FIRST ARM</label><br>";
  html += "<input id='zSlider' type='range' min='0' max='180' value='" + String(targetZ) + "' oninput='sendServo()'>";
  html += "<span class='val'>Z: <span id='zVal'>" + String(targetZ) + "</span></span>";
  html += " <button onclick=\"adjust('z',-5)\">-</button> <button onclick=\"adjust('z',5)\">+</button>";
  html += "</div><hr>";

  html += "<div><label>BASE</label><br>";
  html += "<input id='wSlider' type='range' min='0' max='180' value='" + String(targetW) + "' oninput='sendServo()'>";
  html += "<span class='val'>W: <span id='wVal'>" + String(targetW) + "</span></span>";
  html += " <button onclick=\"adjust('w',-5)\">-</button> <button onclick=\"adjust('w',5)\">+</button>";
  html += "</div>";

  html += "</div>"; // servoBox

  html += "</body></html>";
  return html;
}

// ======================================================
//              HANDLE HTTP REQUESTS
// ======================================================
void handleRequest(WiFiClient& client, String req) {

  // Support both style endpoints: original /move?dir= and new mecanum endpoints
  if (req.indexOf("/move?dir=f") != -1) moveStep(forwardRaw, "FORWARD");
  else if (req.indexOf("/move?dir=b") != -1) moveStep(backwardRaw, "BACKWARD");
  else if (req.indexOf("/move?dir=l") != -1) moveStep(leftRaw, "LEFT");
  else if (req.indexOf("/move?dir=r") != -1) moveStep(rightRaw, "RIGHT");
  else if (req.indexOf("/move?dir=s") != -1) stopMotors();

  // NEW: mecanum-style endpoints (will perform a single step using moveStep to keep behavior consistent)
  if (req.indexOf("/F") != -1) { moveStep(forwardRaw, "FORWARD"); }
  else if (req.indexOf("/B") != -1) { moveStep(backwardRaw, "BACKWARD"); }
  else if (req.indexOf("/SL") != -1) { moveStep(leftRaw, "STRAFE LEFT"); }   // leftRaw mapped to strafeLeft
  else if (req.indexOf("/SR") != -1) { moveStep(rightRaw, "STRAFE RIGHT"); } // rightRaw mapped to strafeRight
  else if (req.indexOf("/TL") != -1) { moveStep(rotateLeftRaw, "ROTATE LEFT"); }
  else if (req.indexOf("/TR") != -1) { moveStep(rotateRightRaw, "ROTATE RIGHT"); }
  else if (req.indexOf("/DFL")!= -1) { moveStep(diagFLRaw, "DIAG FL"); }
  else if (req.indexOf("/DFR")!= -1) { moveStep(diagFRRaw, "DIAG FR"); }
  else if (req.indexOf("/DBL")!= -1) { moveStep(diagBLRaw, "DIAG BL"); }
  else if (req.indexOf("/DBR")!= -1) { moveStep(diagBRRaw, "DIAG BR"); }
  else if (req.indexOf("/S") != -1) { stopMotors(); }

  // Serve main page
  if (req.indexOf("GET / ") >= 0 || req.indexOf("GET /HTTP") >= 0 || req.indexOf("GET /HTTP/1.1") >= 0) { // tolerate different request shapes
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println("Connection: close");
    client.println();
    client.println(getWebPage());
    return;
  }

  // Servo control endpoint (from PCA code)
  if (req.indexOf("GET /control") >= 0) {
    int xIndex = req.indexOf("x=");
    int yIndex = req.indexOf("y=");
    int zIndex = req.indexOf("z=");
    int wIndex = req.indexOf("w=");

    if (xIndex > 0) targetX = req.substring(xIndex + 2).toInt();
    if (yIndex > 0) targetY = req.substring(yIndex + 2).toInt();
    if (zIndex > 0) targetZ = req.substring(zIndex + 2).toInt();
    if (wIndex > 0) targetW = req.substring(wIndex + 2).toInt();

    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/plain");
    client.println("Connection: close");
    client.println();
    client.println("OK");
    return;
  }

  // fallback 404
  client.println("HTTP/1.1 404 Not Found");
  client.println("Connection: close");
  client.println();
}

// ======================================================
//                      LOOP
// (combined loop: handle client requests + smoothMove)
// ======================================================
void loop() {
  WiFiClient client = server.available();
  if (client) {
    while (!client.available()) delay(1);

    String req = client.readStringUntil('\r');
    client.readStringUntil('\n'); // consume remaining
    client.flush();

    Serial.println(req);

    handleRequest(client, req);
    client.stop();
  }

  smoothMove();
}
