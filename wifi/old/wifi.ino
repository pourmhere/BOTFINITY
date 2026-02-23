#include <WiFiS3.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>

// ======================================================
//                    OLED CONFIG
// ======================================================
const char line2[] = "BOTFINITY";
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3D
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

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
//                    WiFi Config
// ======================================================
const char* ssid = "UNO_R4_WIFI_with_ARM";
const char* password = "12345678";
WiFiServer server(80);

String currentMode = "IDLE";

// ======================================================
//                MOTOR PIN DEFINITIONS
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

int speedVal = 200;

// ======================================================
//                STOP BLINK
// ======================================================
bool stopBlink = true;
bool blinkState = false;
unsigned long blinkTimer = 0;

// RGB LED
unsigned long ledTimer = 0;
uint8_t colorIndex = 0;

uint32_t rainbowColors[] = {
  strip.Color(255,0,0),
  strip.Color(0,255,0),
  strip.Color(0,0,255),
  strip.Color(255,255,0),
  strip.Color(0,255,255),
  strip.Color(255,0,255),
  strip.Color(255,255,255)
};

// ======================================================
//                OLED FUNCTIONS
// ======================================================
void scrollText(const char* text) {
  int16_t x1,y1;
  uint16_t w,h;
  display.setTextSize(1);
  display.getTextBounds(text,0,0,&x1,&y1,&w,&h);

  int centerX=(SCREEN_WIDTH-w)/2;
  int xPos=-w;

  while(xPos<centerX){
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(xPos,26);
    display.print(text);
    display.display();
    blinkAllRainbow();
    xPos++;
    delay(30);
  }
}

void showBootScreen(){
  int16_t x2,y2;
    uint16_t w2,h2;
    display.getTextBounds(line2,0,0,&x2,&y2,&w2,&h2);
    int cx = (SCREEN_WIDTH - w2) / 2;
    // CENTER
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(10,20);
  display.print("SCHOOLNET PRESENTS");
  display.setTextSize(1);
  // display.setCursor(22,38);
   display.setCursor(cx, 36);
  display.print("BOTFINITY");
  display.display();
}

void showStatus(){
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0,0);
  display.print("IP:");
  display.print(WiFi.localIP());
  display.setCursor(0,16);
  display.print("MODE:");
  display.setTextSize(1);
  display.setCursor(0,32);
  display.print(currentMode);
  display.display();
}

// ======================================================
//                LED HELPERS
// ======================================================
void blinkAllRainbow(){
  if(millis()-ledTimer>=200){
    ledTimer=millis();
    for(int i=0;i<LED_COUNT;i++)
      strip.setPixelColor(i,rainbowColors[colorIndex]);
    strip.show();
    colorIndex=(colorIndex+1)%7;
  }
}

void clearLED(){ strip.clear(); strip.show(); }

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
      strip.setPixelColor(i,blinkState?strip.Color(255,0,0):0);
    strip.show();
  }
}

// ======================================================
//          MOTOR HELPERS
// ======================================================
void motor(int en,int in1,int in2,bool dir,int spd){
  digitalWrite(in1,dir?HIGH:LOW);
  digitalWrite(in2,dir?LOW:HIGH);
  analogWrite(en,spd);
}

void stopMotor(int en,int in1,int in2){
  digitalWrite(in1,LOW);
  digitalWrite(in2,LOW);
  analogWrite(en,0);
}

void FL(bool d,int s){ motor(EN_FL,IN1_FL,IN2_FL,d,s); }
void FR(bool d,int s){ motor(EN_FR,IN1_FR,IN2_FR,d,s); }
void RL(bool d,int s){ motor(EN_RL,IN1_RL,IN2_RL,d,s); }
void RR(bool d,int s){ motor(EN_RR,IN1_RR,IN2_RR,d,s); }

// ======================================================
//          MOVEMENTS
// ======================================================
void stopBot(){
  stopMotor(EN_FL,IN1_FL,IN2_FL);
  stopMotor(EN_FR,IN1_FR,IN2_FR);
  stopMotor(EN_RL,IN1_RL,IN2_RL);
  stopMotor(EN_RR,IN1_RR,IN2_RR);
  currentMode="STOP";
  stopBlink=true;
  showBootScreen();
}

void forward(){ FL(0,speedVal);FR(0,speedVal);RL(0,speedVal);RR(0,speedVal);
  currentMode="FORWARD";glowSegment(BACK_START,0,0,255);showStatus();}

void backward(){ FL(1,speedVal);FR(1,speedVal);RL(1,speedVal);RR(1,speedVal);
  currentMode="BACKWARD";glowSegment(FRONT_START,0,255,0);showStatus();}

void rotateLeft(){ FL(1,speedVal);FR(0,speedVal);RL(1,speedVal);RR(0,speedVal);
  currentMode="ROTATE L";glowTwo(LEFT_START,RIGHT_START,128,0,128);showStatus();}

void rotateRight(){ FL(0,speedVal);FR(1,speedVal);RL(0,speedVal);RR(1,speedVal);
  currentMode="ROTATE R";glowTwo(LEFT_START,RIGHT_START,128,0,128);showStatus();}

void strafeRight(){ FL(1,speedVal);FR(0,speedVal);RL(0,speedVal);RR(1,speedVal);
  currentMode="LEFT";glowSegment(LEFT_START,255,255,0);showStatus();}

void  strafeLeft(){ FL(0,speedVal);FR(1,speedVal);RL(1,speedVal);RR(0,speedVal);
  currentMode="RIGHT";glowSegment(RIGHT_START,0,255,255);showStatus();}

void diagFR(){ stopBot();FR(0,speedVal);RL(0,speedVal);currentMode="DIAG FL";glowTwo(BACK_START,LEFT_START,0,255,200);  showStatus();}
void diagFL(){ stopBot();FL(0,speedVal);RR(0,speedVal);currentMode="DIAG FR";glowTwo(BACK_START,RIGHT_START,180,0,255); showStatus();}
void diagBR(){ stopBot();FL(1,speedVal);RR(1,speedVal);currentMode="DIAG BL";glowTwo(FRONT_START,LEFT_START,255,20,147);showStatus();}
void diagBL(){ stopBot();FR(1,speedVal);RL(1,speedVal);currentMode="DIAG BR";glowTwo(FRONT_START,RIGHT_START,255,255,255);showStatus();}

// ======================================================
//                WEB PAGE
// ======================================================
String getWebPage(){
return R"rawliteral(
<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{text-align:center;font-family:Arial;background:#f4f6f8;}
button{width:120px;height:70px;margin:6px;font-size:18px;
border-radius:10px;background:#2196F3;color:white;border:none;}
.stop{background:#f44336;}
</style>
<script>function cmd(c){fetch('/'+c);}</script>
</head><body>
<h2>Mecanum WiFi Robot</h2>
<button onclick="cmd('DFL')">DIAG FL</button>
<button onclick="cmd('F')">FORWARD</button>
<button onclick="cmd('DFR')">DIAG FR</button><br>
<button onclick="cmd('SL')">LEFT</button>
<button class="stop" onclick="cmd('S')">STOP</button>
<button onclick="cmd('SR')">RIGHT</button><br>
<button onclick="cmd('DBL')">DIAG BL</button>
<button onclick="cmd('B')">BACKWARD</button>
<button onclick="cmd('DBR')">DIAG BR</button><br>
<button onclick="cmd('TL')">ROTATE L</button>
<button onclick="cmd('TR')">ROTATE R</button>
</body></html>
)rawliteral";
}

// ======================================================
//                SETUP
// ======================================================
void setup(){
  pinMode(EN_FL,OUTPUT);pinMode(IN1_FL,OUTPUT);pinMode(IN2_FL,OUTPUT);
  pinMode(EN_FR,OUTPUT);pinMode(IN1_FR,OUTPUT);pinMode(IN2_FR,OUTPUT);
  pinMode(EN_RL,OUTPUT);pinMode(IN1_RL,OUTPUT);pinMode(IN2_RL,OUTPUT);
  pinMode(EN_RR,OUTPUT);pinMode(IN1_RR,OUTPUT);pinMode(IN2_RR,OUTPUT);

  strip.begin();strip.setBrightness(BRIGHTNESS);strip.show();

  Wire.begin();
  display.begin(SSD1306_SWITCHCAPVCC,OLED_ADDR);

  scrollText("SCHOOLNET PRESENTS");
  showBootScreen();

  WiFi.beginAP(ssid,password);
  server.begin();
  stopBot();
}

// ======================================================
//                LOOP
// ======================================================
void loop(){
  if(stopBlink) blinkStopRed();
  WiFiClient client=server.available();
  if(!client) return;

  String req=client.readStringUntil('\r');
  client.flush();

  if(req.indexOf("/F")!=-1) forward();
  else if(req.indexOf("/B")!=-1) backward();
  else if(req.indexOf("/SL")!=-1) strafeLeft();
  else if(req.indexOf("/SR")!=-1) strafeRight();
  else if(req.indexOf("/TL")!=-1) rotateLeft();
  else if(req.indexOf("/TR")!=-1) rotateRight();
  else if(req.indexOf("/DFL")!=-1) diagFL();
  else if(req.indexOf("/DFR")!=-1) diagFR();
  else if(req.indexOf("/DBL")!=-1) diagBL();
  else if(req.indexOf("/DBR")!=-1) diagBR();
  else if(req.indexOf("/S")!=-1) stopBot();

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html");
  client.println("Connection: close");
  client.println();
  client.println(getWebPage());
  client.stop();
}
