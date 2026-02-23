#include <Wire.h>
#include <DHT.h>

#define SLAVE_ADDR 8

#define DHTPIN 7
#define DHTTYPE DHT11

#define LDR_PIN A0
#define MQ135_PIN A1

#define K1 2
#define K2 3
#define K3 4
#define K4 5
#define K5 6

DHT dht(DHTPIN, DHTTYPE);

volatile int audioCommand = 0;
volatile bool newAudio = false;

unsigned long gasStartTime;
bool gasReady = false;

void receiveEvent(int bytes) {
  audioCommand = Wire.read();
  newAudio = true;
}

void triggerPin(int pin) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  delay(200);
  pinMode(pin, INPUT);
}

void setup() {

  Wire.begin(SLAVE_ADDR);
  Wire.onReceive(receiveEvent);

  dht.begin();
  gasStartTime = millis();

  pinMode(K1, INPUT);
  pinMode(K2, INPUT);
  pinMode(K3, INPUT);
  pinMode(K4, INPUT);
  pinMode(K5, INPUT);

  Serial.begin(9600); // Optional: monitor sensors
}

void loop() {

  // 15 sec gas warmup
  if (!gasReady && millis() - gasStartTime >= 15000)
    gasReady = true;

  // Read sensors
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();
  int ldrValue = analogRead(LDR_PIN);
  int gasValue = gasReady ? analogRead(MQ135_PIN) : 0;

  // Optional: Print on Nano serial
  Serial.print("Temp: ");
  Serial.print(temperature);
  Serial.print("  Hum: ");
  Serial.print(humidity);
  Serial.print("  LDR: ");
  Serial.print(ldrValue);
  Serial.print("  Gas: ");
  Serial.println(gasValue);

  // Handle audio command
  if (newAudio) {
    newAudio = false;

    switch (audioCommand) {
      case 1: triggerPin(K1); break;
      case 2: triggerPin(K2); break;
      case 3: triggerPin(K3); break;
      case 4: triggerPin(K4); break;
      case 5: triggerPin(K5); break;
    }
  }

  delay(1000);
}
