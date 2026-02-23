#include <Wire.h>
#include <DHT.h>

// ======================================================
//                    I2C SLAVE
// ======================================================
#define SLAVE_ADDR 8

// ======================================================
//                    SENSOR PINS
// ======================================================
#define DHTPIN    7
#define DHTTYPE   DHT11
#define LDR_PIN   A0
#define MQ135_PIN A1

// ======================================================
//                    OUTPUT PINS (K1-K5)
//   K1 = Forward  K2 = Backward  K3 = Left
//   K4 = Right    K5 = Diagonal
// ======================================================
#define K1 2
#define K2 3
#define K3 4
#define K4 5
#define K5 6

DHT dht(DHTPIN, DHTTYPE);

// ======================================================
//                    SENSOR DATA (shared with I2C)
// ======================================================
volatile float temperature = 0;
volatile float humidity    = 0;
volatile int   ldrValue    = 0;
volatile int   gasValue    = 0;

// ======================================================
//                    COMMAND FROM R4
// ======================================================
volatile int  audioCommand = 0;
volatile bool newCommand   = false;

// ======================================================
//                    GAS WARMUP
// ======================================================
unsigned long gasStartTime;
bool gasReady = false;

// ======================================================
//        I2C RECEIVE - command FROM R4 to Nano
// ======================================================
void receiveEvent(int bytes) {
  audioCommand = Wire.read();
  newCommand   = true;
}

// ======================================================
//        I2C REQUEST - R4 requests sensor data from Nano
//        Sends: temp(4) + hum(4) + ldr(2) + gas(2) = 12 bytes
// ======================================================
void requestEvent() {
  byte buf[12];

  float t = temperature;
  float h = humidity;
  int16_t ldr = (int16_t)ldrValue;
  int16_t gas = (int16_t)gasValue;

  memcpy(&buf[0],  &t,   4);
  memcpy(&buf[4],  &h,   4);
  memcpy(&buf[8],  &ldr, 2);
  memcpy(&buf[10], &gas, 2);

  Wire.write(buf, 12);
}

// ======================================================
//        TRIGGER PIN (pulse LOW briefly)
// ======================================================
void triggerPin(int pin) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  delay(200);
  pinMode(pin, INPUT);
}

// ======================================================
//                    SETUP
// ======================================================
void setup() {
  Serial.begin(9600);

  Wire.begin(SLAVE_ADDR);
  Wire.onReceive(receiveEvent);
  Wire.onRequest(requestEvent);

  dht.begin();
  gasStartTime = millis();

  // K pins start as INPUT (triggerPin handles switching)
  pinMode(K1, INPUT);
  pinMode(K2, INPUT);
  pinMode(K3, INPUT);
  pinMode(K4, INPUT);
  pinMode(K5, INPUT);
}

// ======================================================
//                    LOOP
// ======================================================
void loop() {

  // MQ135 warmup (15 sec)
  if (!gasReady && millis() - gasStartTime >= 15000)
    gasReady = true;

  // Read sensors and store in volatile globals
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (!isnan(t)) temperature = t;
  if (!isnan(h)) humidity    = h;

  ldrValue = analogRead(LDR_PIN);
  gasValue = gasReady ? analogRead(MQ135_PIN) : 0;

  // Debug print
  Serial.print("T:"); Serial.print(temperature);
  Serial.print(" H:"); Serial.print(humidity);
  Serial.print(" LDR:"); Serial.print(ldrValue);
  Serial.print(" Gas:"); Serial.println(gasValue);

  // Handle movement command from R4
  if (newCommand) {
    newCommand = false;

    Serial.print("CMD: "); Serial.println(audioCommand);

    switch (audioCommand) {
      case 1: triggerPin(K1); Serial.println("K1 - FORWARD");   break;
      case 2: triggerPin(K2); Serial.println("K2 - BACKWARD");  break;
      case 3: triggerPin(K3); Serial.println("K3 - LEFT");      break;
      case 4: triggerPin(K4); Serial.println("K4 - RIGHT");     break;
      case 5: triggerPin(K5); Serial.println("K5 - DIAGONAL");  break;
    }
  }

  delay(1000);
}
