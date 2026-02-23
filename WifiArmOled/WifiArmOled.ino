#include <WiFiS3.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_PWMServoDriver.h>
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
#define LEFT_START  7
#define BACK_START  0
#define RIGHT_START 21
#define SEG_COUNT   7
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ======================================================
//                    WiFi (Access Point)
// ======================================================
const char* ssid     = "UNO_R4_WIFI_with_ARM";
const char* password = "12345678";
WiFiServer server(80);
String currentMode  = "IDLE";
String lastSentMode = "";

// ======================================================
//                    I2C - NANO (speaker only)
//   K1=Forward  K2=Backward  K3=Left  K4=Right  K5=Diagonal
// ======================================================
#define NANO_ADDR 8
void sendNanoCommand(int cmd) {
  Wire.beginTransmission(NANO_ADDR);
  Wire.write(cmd);
  Wire.endTransmission();
}
void speakerCmd(int cmd, String mode) {
  if (lastSentMode != mode) { sendNanoCommand(cmd); lastSentMode = mode; }
}

// ======================================================
//                    PCA9685 ARM SERVOS
// ======================================================
Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x40);
#define SERVOMIN 102
#define SERVOMAX 512
int angleToPulse(int ang) { return map(ang, 0, 180, SERVOMIN, SERVOMAX); }

// Per-axis targets and current positions
int targetX = 90, currentX = 90;   // CLAW       → channel 0
int targetY = 90, currentY = 90;   // SECOND ARM → channel 1
int targetZ = 90, currentZ = 90;   // FIRST ARM  → channel 2
int targetW = 105, currentW = 105;   // BASE       → channel 3

unsigned long lastServoStep = 0;
const unsigned long SERVO_INTERVAL = 5;   // ms between steps
const int           SERVO_STEP     = 2;   // degrees per step (smoother = 2)

// Non-blocking smooth servo interpolation — called every loop iteration
void smoothMove() {
  if (millis() - lastServoStep < SERVO_INTERVAL) return;
  lastServoStep = millis();

  auto step = [](int &cur, int tgt) {
    if      (cur < tgt) cur = min(cur + SERVO_STEP, tgt);
    else if (cur > tgt) cur = max(cur - SERVO_STEP, tgt);
    cur = constrain(cur, 0, 180);
  };
  step(currentX, targetX); pwm.setPWM(0, 0, angleToPulse(currentX));
  step(currentY, targetY); pwm.setPWM(1, 0, angleToPulse(currentY));
  step(currentZ, targetZ); pwm.setPWM(2, 0, angleToPulse(currentZ));
  step(currentW, targetW); pwm.setPWM(3, 0, angleToPulse(currentW));
}

// ======================================================
//                MOTOR PINS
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

int speedVal = 180;

// ======================================================
//                STOP BLINK & RGB
// ======================================================
bool stopBlink = true, blinkState = false;
unsigned long blinkTimer = 0, ledTimer = 0;
uint8_t colorIndex = 0;
uint32_t rainbowColors[7];

// ======================================================
//                OLED
// ======================================================
void blinkAllRainbow() {
  if (millis() - ledTimer >= 150) {
    ledTimer = millis();
    for (int i = 0; i < LED_COUNT; i++)
      strip.setPixelColor(i, rainbowColors[colorIndex]);
    strip.show();
    if (++colorIndex >= 7) colorIndex = 0;
  }
}

void scrollIntro() {
  const char* l1 = "SCHOOLNET PRESENTS";
  const char* l2 = "BOTFINITY";
  u8g2.setFont(u8g2_font_6x12_tf);
  int w1 = u8g2.getStrWidth(l1), w2 = u8g2.getStrWidth(l2);
  int cx1 = (128 - w1) / 2, cx2 = (128 - w2) / 2;
  for (int pos = -w1; pos <= cx1; pos++) {
    u8g2.clearBuffer();
    u8g2.drawStr(pos, 20, l1);
    u8g2.drawStr(pos - cx1 + cx2, 40, l2);
    u8g2.sendBuffer();
    blinkAllRainbow();
    delay(15);
  }
  delay(500);
}

void showBootScreen() {
  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(10, 20, "SCHOOLNET PRESENTS");
  u8g2.drawStr(37, 40, "BOTFINITY");
  u8g2.sendBuffer();
}

void showWiFiReady() {
  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(0, 13, "WiFi Ready!");
  u8g2.drawStr(0, 28, "SSID:");
  u8g2.drawStr(0, 43, ssid);
  u8g2.drawStr(0, 58, "IP: 192.168.4.1");
  u8g2.sendBuffer();
  delay(2500);
}

void showStatus() {
  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(0, 15, "IP: 192.168.4.1");
  u8g2.drawStr(0, 35, "MODE:");
  u8g2.drawStr(0, 52, currentMode.c_str());
  u8g2.sendBuffer();
}

// ======================================================
//                LED HELPERS
// ======================================================
void clearLED() { strip.clear(); strip.show(); }

void glowSegment(int start, uint8_t r, uint8_t g, uint8_t b) {
  stopBlink = false; clearLED();
  for (int i = start; i < start + SEG_COUNT; i++)
    strip.setPixelColor(i, strip.Color(r, g, b));
  strip.show();
}

void glowTwo(int s1, int s2, uint8_t r, uint8_t g, uint8_t b) {
  stopBlink = false; clearLED();
  for (int i = s1; i < s1 + SEG_COUNT; i++) strip.setPixelColor(i, strip.Color(r,g,b));
  for (int i = s2; i < s2 + SEG_COUNT; i++) strip.setPixelColor(i, strip.Color(r,g,b));
  strip.show();
}

void blinkStopRed() {
  if (millis() - blinkTimer >= 500) {
    blinkTimer = millis(); blinkState = !blinkState;
    for (int i = 0; i < LED_COUNT; i++)
      strip.setPixelColor(i, blinkState ? strip.Color(255,0,0) : 0);
    strip.show();
  }
}

// ======================================================
//                MOTOR HELPERS
// ======================================================
void motor(int en, int in1, int in2, bool dir, int spd) {
  digitalWrite(in1, dir ? HIGH : LOW);
  digitalWrite(in2, dir ? LOW  : HIGH);
  analogWrite(en, spd);
}
void stopMotor(int en, int in1, int in2) {
  digitalWrite(in1, LOW); digitalWrite(in2, LOW); analogWrite(en, 0);
}
void FL(bool d, int s) { motor(EN_FL,IN1_FL,IN2_FL,d,s); }
void FR(bool d, int s) { motor(EN_FR,IN1_FR,IN2_FR,d,s); }
void RL(bool d, int s) { motor(EN_RL,IN1_RL,IN2_RL,d,s); }
void RR(bool d, int s) { motor(EN_RR,IN1_RR,IN2_RR,d,s); }

// ======================================================
//   MOVEMENTS — hold-to-move, NO blocking delays anywhere
//   Press = start motors.  Release = /S = stop.
// ======================================================
void stopBot() {
  stopMotor(EN_FL,IN1_FL,IN2_FL); stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL); stopMotor(EN_RR,IN1_RR,IN2_RR);
  currentMode = "STOP"; lastSentMode = ""; stopBlink = true; showStatus();
}

void forward() {
  speakerCmd(1,"FORWARD");
  FL(0,speedVal); FR(0,speedVal); RL(0,speedVal); RR(0,speedVal);
  currentMode = "FORWARD"; glowSegment(FRONT_START,0,255,0); showStatus();
}
void backward() {
  speakerCmd(2,"BACKWARD");
  FL(1,speedVal); FR(1,speedVal); RL(1,speedVal); RR(1,speedVal);
  currentMode = "BACKWARD"; glowSegment(BACK_START,0,0,255); showStatus();
}
void rotateLeft() {
  speakerCmd(3,"ROTATE L");
  FL(1,speedVal); FR(0,speedVal); RL(1,speedVal); RR(0,speedVal);
  currentMode = "ROTATE L"; glowTwo(LEFT_START,RIGHT_START,128,0,128); showStatus();
}
void rotateRight() {
  speakerCmd(4,"ROTATE R");
  FL(0,speedVal); FR(1,speedVal); RL(0,speedVal); RR(1,speedVal);
  currentMode = "ROTATE R"; glowTwo(LEFT_START,RIGHT_START,255,165,0); showStatus();
}
void strafeRight() {
  speakerCmd(4,"RIGHT");
  FL(1,speedVal); FR(0,speedVal); RL(0,speedVal); RR(1,speedVal);
  currentMode = "RIGHT"; glowSegment(LEFT_START,255,255,0); showStatus();
}
void strafeLeft() {
  speakerCmd(3,"LEFT");
  FL(0,speedVal); FR(1,speedVal); RL(1,speedVal); RR(0,speedVal);
  currentMode = "LEFT"; glowSegment(RIGHT_START,0,255,255); showStatus();
}
void diagFR() {
  speakerCmd(5,"DIAG FR");
  stopMotor(EN_FL,IN1_FL,IN2_FL); stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL); stopMotor(EN_RR,IN1_RR,IN2_RR);
  FR(0,speedVal); RL(0,speedVal);
  currentMode = "DIAG FR"; glowTwo(FRONT_START,LEFT_START,255,20,147); showStatus();
}
void diagFL() {
  speakerCmd(5,"DIAG FL");
  stopMotor(EN_FL,IN1_FL,IN2_FL); stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL); stopMotor(EN_RR,IN1_RR,IN2_RR);
  FL(0,speedVal); RR(0,speedVal);
  currentMode = "DIAG FL"; glowTwo(FRONT_START,RIGHT_START,255,255,255); showStatus();
}
void diagBR() {
  speakerCmd(5,"DIAG BR");
  stopMotor(EN_FL,IN1_FL,IN2_FL); stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL); stopMotor(EN_RR,IN1_RR,IN2_RR);
  FL(1,speedVal); RR(1,speedVal);
  currentMode = "DIAG BR"; glowTwo(BACK_START,LEFT_START,0,255,200); showStatus();
}
void diagBL() {
  speakerCmd(5,"DIAG BL");
  stopMotor(EN_FL,IN1_FL,IN2_FL); stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL); stopMotor(EN_RR,IN1_RR,IN2_RR);
  FR(1,speedVal); RL(1,speedVal);
  currentMode = "DIAG BL"; glowTwo(BACK_START,RIGHT_START,180,0,255); showStatus();
}

// ======================================================
//                WEB PAGE
// ======================================================
String getWebPage() {
  // __X__ __Y__ __Z__ __W__ placeholders replaced with live servo positions
  String page = R"rawliteral(<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<meta name="apple-mobile-web-app-capable" content="yes">
<title>BOTFINITY</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;
  user-select:none;margin:0;padding:0;}
body{font-family:Arial,sans-serif;background:#0d0d1a;color:#eee;
  padding:8px 8px 20px;text-align:center;}

/* ── HEADER ── */
h2{color:#00d4ff;font-size:17px;letter-spacing:2px;margin:6px 0 2px;}
#badge{display:inline-block;padding:3px 18px;border-radius:20px;
  background:#0f3460;color:#00d4ff;font-size:13px;font-weight:bold;
  border:1px solid #00d4ff;margin:4px 0 8px;min-width:130px;
  transition:background .15s;}

/* ── D-PAD ── */
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;
  max-width:310px;margin:0 auto 6px;}
.btn{height:70px;border-radius:12px;border:none;font-weight:bold;
  color:#fff;cursor:pointer;touch-action:none;
  display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;
  transition:filter .07s,transform .05s;}
.ico{font-size:20px;line-height:1;}
.lbl{font-size:10px;opacity:.7;}
.btn.act{filter:brightness(2);transform:scale(.91);}
.mov{background:#163a5f;border:1px solid #1e5080;}
.stp{background:#700000;border:1px solid #cc2200;}
.dia{background:#1b3b1b;border:1px solid #2a6a2a;}
.rot{background:#3b1b3b;border:1px solid #8a2a8a;}

.rotrow{display:grid;grid-template-columns:1fr 1fr;gap:6px;
  max-width:310px;margin:0 auto 12px;}

/* ── ARM PANEL ── */
.arm{background:#111827;border:1px solid #1e3a5f;border-radius:14px;
  padding:10px 12px;max-width:370px;margin:0 auto;}
.arm-title{color:#00d4ff;font-size:13px;letter-spacing:1px;
  display:block;margin-bottom:9px;}
.sr{display:flex;align-items:center;gap:5px;margin-bottom:8px;}
.sr label{width:80px;text-align:right;font-size:11px;color:#aaa;flex-shrink:0;}
.sr input[type=range]{
  flex:1;height:22px;accent-color:#00d4ff;cursor:pointer;
  -webkit-appearance:none;background:transparent;}
.sr input[type=range]::-webkit-slider-runnable-track{
  height:5px;border-radius:3px;background:#1e3a5f;}
.sr input[type=range]::-webkit-slider-thumb{
  -webkit-appearance:none;width:20px;height:20px;
  border-radius:50%;background:#00d4ff;margin-top:-7px;cursor:pointer;}
.vb{width:30px;text-align:center;font-size:12px;
  color:#00d4ff;font-weight:bold;flex-shrink:0;}
.adj{width:32px;height:32px;border-radius:7px;border:none;
  background:#1e3a5f;color:#fff;font-size:20px;line-height:1;
  cursor:pointer;flex-shrink:0;touch-action:none;
  display:flex;align-items:center;justify-content:center;}
.adj:active,.adj.act{background:#00d4ff;color:#000;}
.div{border:none;border-top:1px solid #1e3a5f;margin:5px 0;}
</style>
</head>
<body>
<h2>&#129302; BOTFINITY</h2>
<div id="badge">STOP</div>

<!-- D-PAD: 3×3 grid -->
<div class="grid">
  <button class="btn dia" id="DFL"
    ontouchstart="ev(event,'DFL')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'DFL')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8598;</span><span class="lbl">DIAG FL</span></button>

  <button class="btn mov" id="F"
    ontouchstart="ev(event,'F')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'F')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#9650;</span><span class="lbl">FORWARD</span></button>

  <button class="btn dia" id="DFR"
    ontouchstart="ev(event,'DFR')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'DFR')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8599;</span><span class="lbl">DIAG FR</span></button>

  <button class="btn mov" id="SL"
    ontouchstart="ev(event,'SL')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'SL')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#9668;</span><span class="lbl">LEFT</span></button>

  <button class="btn stp" id="S"
    ontouchstart="ev(event,'S')" onmousedown="ev(event,'S')">
    <span class="ico">&#9632;</span><span class="lbl">STOP</span></button>

  <button class="btn mov" id="SR"
    ontouchstart="ev(event,'SR')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'SR')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#9658;</span><span class="lbl">RIGHT</span></button>

  <button class="btn dia" id="DBL"
    ontouchstart="ev(event,'DBL')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'DBL')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8601;</span><span class="lbl">DIAG BL</span></button>

  <button class="btn mov" id="B"
    ontouchstart="ev(event,'B')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'B')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#9660;</span><span class="lbl">BACKWARD</span></button>

  <button class="btn dia" id="DBR"
    ontouchstart="ev(event,'DBR')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'DBR')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8600;</span><span class="lbl">DIAG BR</span></button>
</div>

<!-- ROTATE ROW -->
<div class="rotrow">
  <button class="btn rot" id="TL"
    ontouchstart="ev(event,'TL')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'TL')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8634;</span><span class="lbl">ROTATE L</span></button>
  <button class="btn rot" id="TR"
    ontouchstart="ev(event,'TR')" ontouchend="ev(event,'S')"
    onmousedown="ev(event,'TR')" onmouseup="ev(event,'S')" onmouseleave="ev(event,'S')">
    <span class="ico">&#8635;</span><span class="lbl">ROTATE R</span></button>
</div>

<!-- ARM CONTROLLER -->
<div class="arm">
  <span class="arm-title">&#129470; ARM CONTROLLER</span>

  <div class="sr">
    <label>BASE</label>
    <button class="adj" id="wm" ontouchstart="adj(event,'w',-5)" onmousedown="adj(event,'w',-5)">&#8722;</button>
    <input id="wS" type="range" min="0" max="180" value="__W__"
      oninput="slid('w',this.value)" ontouchend="flush('w')" onchange="flush('w')">
    <span class="vb" id="wV">__W__</span>
    <button class="adj" id="wp" ontouchstart="adj(event,'w',5)" onmousedown="adj(event,'w',5)">+</button>
  </div>
  <hr class="div">

  <div class="sr">
    <label>FIRST ARM</label>
    <button class="adj" id="zm" ontouchstart="adj(event,'z',-5)" onmousedown="adj(event,'z',-5)">&#8722;</button>
    <input id="zS" type="range" min="0" max="180" value="__Z__"
      oninput="slid('z',this.value)" ontouchend="flush('z')" onchange="flush('z')">
    <span class="vb" id="zV">__Z__</span>
    <button class="adj" id="zp" ontouchstart="adj(event,'z',5)" onmousedown="adj(event,'z',5)">+</button>
  </div>
  <hr class="div">

  <div class="sr">
    <label>SECOND ARM</label>
    <button class="adj" id="ym" ontouchstart="adj(event,'y',-5)" onmousedown="adj(event,'y',-5)">&#8722;</button>
    <input id="yS" type="range" min="0" max="180" value="__Y__"
      oninput="slid('y',this.value)" ontouchend="flush('y')" onchange="flush('y')">
    <span class="vb" id="yV">__Y__</span>
    <button class="adj" id="yp" ontouchstart="adj(event,'y',5)" onmousedown="adj(event,'y',5)">+</button>
  </div>
  <hr class="div">

  <div class="sr">
    <label>CLAW</label>
    <button class="adj" id="xm" ontouchstart="adj(event,'x',-5)" onmousedown="adj(event,'x',-5)">&#8722;</button>
    <input id="xS" type="range" min="0" max="180" value="__X__"
      oninput="slid('x',this.value)" ontouchend="flush('x')" onchange="flush('x')">
    <span class="vb" id="xV">__X__</span>
    <button class="adj" id="xp" ontouchstart="adj(event,'x',5)" onmousedown="adj(event,'x',5)">+</button>
  </div>
</div>

<script>
// ── D-PAD ────────────────────────────────────────────
var lastCmd='', activeBtn=null;
var NAMES={F:'FORWARD',B:'BACKWARD',SL:'LEFT',SR:'RIGHT',
  TL:'ROTATE L',TR:'ROTATE R',DFL:'DIAG FL',DFR:'DIAG FR',
  DBL:'DIAG BL',DBR:'DIAG BR',S:'STOP'};

function ev(e,c){
  e.preventDefault();          // stop ghost mouse events on touch devices
  if(c===lastCmd) return;      // debounce same command
  lastCmd=c;
  if(activeBtn) activeBtn.classList.remove('act');
  var el=document.getElementById(c);
  if(el){el.classList.add('act');activeBtn=el;}
  document.getElementById('badge').innerText=NAMES[c]||c;
  fetch('/'+c).catch(function(){});
}

// ── ARM ──────────────────────────────────────────────
// Each axis is sent individually — only the changed axis is sent.
// Slider: update display live during drag, send only on release (ontouchend/onchange).
// Adj buttons: send immediately on press.
var sv={x:__X__,y:__Y__,z:__Z__,w:__W__};

function slid(a,v){
  // Update display while dragging — NO fetch yet (called by oninput)
  sv[a]=parseInt(v);
  document.getElementById(a+'V').innerText=sv[a];
}

function flush(a){
  // Send only this axis on release
  fetch('/servo?a='+a+'&v='+sv[a]).catch(function(){});
}

function adj(e,a,d){
  e.preventDefault();
  var s=document.getElementById(a+'S');
  var v=Math.min(180,Math.max(0,(parseInt(s.value)||90)+d));
  s.value=v; sv[a]=v;
  document.getElementById(a+'V').innerText=v;
  // Adj buttons send immediately
  fetch('/servo?a='+a+'&v='+v).catch(function(){});
}

// Safety: auto-stop if page hidden (phone sleeps / app switch)
document.addEventListener('visibilitychange',function(){
  if(document.hidden){lastCmd='';fetch('/S').catch(function(){});}
});
</script>
</body>
</html>)rawliteral";

  // Inject current servo positions so sliders are always in sync on load
  page.replace("__X__", String(targetX));
  page.replace("__Y__", String(targetY));
  page.replace("__Z__", String(targetZ));
  page.replace("__W__", String(targetW));
  return page;
}

// ======================================================
//              HANDLE HTTP REQUESTS
// ======================================================
void handleRequest(WiFiClient& client, String& req) {

  // ── Per-axis servo control  /servo?a=x&v=90 ──
  // One axis per request — fast, lightweight, no flooding
  if (req.indexOf("/servo") != -1) {
    int ai = req.indexOf("a=");
    int vi = req.indexOf("v=");
    if (ai >= 0 && vi >= 0) {
      char axis = req.charAt(ai + 2);
      int  val  = constrain(req.substring(vi + 2).toInt(), 0, 180);
      if      (axis == 'x') targetX = val;
      else if (axis == 'y') targetY = val;
      else if (axis == 'z') targetZ = val;
      else if (axis == 'w') targetW = val;
    }
    client.println("HTTP/1.1 204 No Content");
    client.println("Connection: close");
    client.println();
    return;
  }

  // ── Motion commands — execute FIRST, respond after ──
  bool isCmd = true;
  if      (req.indexOf("/DFL") != -1) diagFL();
  else if (req.indexOf("/DFR") != -1) diagFR();
  else if (req.indexOf("/DBL") != -1) diagBL();
  else if (req.indexOf("/DBR") != -1) diagBR();
  else if (req.indexOf("/F")   != -1) forward();
  else if (req.indexOf("/B")   != -1) backward();
  else if (req.indexOf("/SL")  != -1) strafeLeft();
  else if (req.indexOf("/SR")  != -1) strafeRight();
  else if (req.indexOf("/TL")  != -1) rotateLeft();
  else if (req.indexOf("/TR")  != -1) rotateRight();
  else if (req.indexOf("/S")   != -1) stopBot();
  else isCmd = false;

  if (isCmd) {
    client.println("HTTP/1.1 204 No Content");
    client.println("Connection: close");
    client.println();
  } else {
    // Serve the main page with live servo positions baked in
    String page = getWebPage();
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println("Content-Length: " + String(page.length()));
    client.println("Connection: close");
    client.println();
    client.print(page);
  }
}

// ======================================================
//                     SETUP
// ======================================================
void setup() {
  Serial.begin(115200);

  pinMode(EN_FL,OUTPUT); pinMode(IN1_FL,OUTPUT); pinMode(IN2_FL,OUTPUT);
  pinMode(EN_FR,OUTPUT); pinMode(IN1_FR,OUTPUT); pinMode(IN2_FR,OUTPUT);
  pinMode(EN_RL,OUTPUT); pinMode(IN1_RL,OUTPUT); pinMode(IN2_RL,OUTPUT);
  pinMode(EN_RR,OUTPUT); pinMode(IN1_RR,OUTPUT); pinMode(IN2_RR,OUTPUT);

  strip.begin(); strip.setBrightness(BRIGHTNESS); strip.show();
  rainbowColors[0]=strip.Color(255,0,0);   rainbowColors[1]=strip.Color(0,255,0);
  rainbowColors[2]=strip.Color(0,0,255);   rainbowColors[3]=strip.Color(255,255,0);
  rainbowColors[4]=strip.Color(0,255,255); rainbowColors[5]=strip.Color(255,0,255);
  rainbowColors[6]=strip.Color(255,255,255);

  Wire.begin(); Wire.setClock(100000);
  u8g2.setI2CAddress(OLED_ADDR << 1); u8g2.begin();

  scrollIntro(); showBootScreen(); delay(1500);

  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(10, 32, "Starting WiFi..."); u8g2.sendBuffer();

  if (!WiFi.beginAP(ssid, password)) {
    u8g2.clearBuffer(); u8g2.drawStr(0, 32, "WiFi Error!"); u8g2.sendBuffer();
    while (true);
  }
  server.begin();
  showWiFiReady();

  pwm.begin(); pwm.setPWMFreq(50); delay(10);
  pwm.setPWM(0, 0, angleToPulse(90));
  pwm.setPWM(1, 0, angleToPulse(90));
  pwm.setPWM(2, 0, angleToPulse(90));
  pwm.setPWM(3, 0, angleToPulse(105));

  stopBot();
}

// ======================================================
//                      LOOP
// ======================================================
void loop() {
  smoothMove();                         // always runs — no delays block this
  if (stopBlink) blinkStopRed();

  WiFiClient client = server.available();
  if (!client) return;

  unsigned long t = millis();
  // Keep calling smoothMove() while waiting for client data
  while (!client.available() && millis() - t < 200) smoothMove();

  if (client.available()) {
    String req = client.readStringUntil('\r');
    client.flush();
    handleRequest(client, req);
  }
  client.stop();
}
