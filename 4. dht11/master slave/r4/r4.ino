#include <Wire.h>

#define SLAVE_ADDR 8

void setup() {
  Serial.begin(9600);
  Wire.begin();
}

void loop() {

  if (Serial.available()) {

    int num = Serial.parseInt();

    if (num >= 1 && num <= 5) {

      Wire.beginTransmission(SLAVE_ADDR);
      Wire.write(num);
      Wire.endTransmission();

      Serial.print("Playing Sound: ");
      Serial.println(num);
    }
  }
}
