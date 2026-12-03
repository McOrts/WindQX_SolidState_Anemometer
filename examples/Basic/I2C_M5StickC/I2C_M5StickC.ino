/*******************************************************************
  WindQX SA.01 - I2C example for M5StickC (ESP32)

  Requires:
  - WindQX library: https://github.com/McOrts/WindQX_SolidState_Anemometer
  - M5StickC library (M5Stack)

  WindQX SA.01 pin | M5StickC pin
    - (black)      | GND
    + (red)        | 5V   (SA.01 needs 3.5–5.5V)
   SCL (white)     | GPIO33
   SDA (yellow)    | GPIO32

  Author: McOrts (Carlos Orts)
  Date : February 2026
*******************************************************************/
#include <M5StickC.h>
#include <Wire.h>
#include "WindQX.h"

// Create a sensor object
WindQX SA01;

// M5StickC I2C pins
static const int I2C_SDA = 32;
static const int I2C_SCL = 33;

void setup() {
  M5.begin();
  Serial.begin(115200);

  // Init I2C bus on the M5StickC pins
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000); // 400 kHz is a good default

  // Init WindQX SA01 sensor (I2C mode)
  SA01.Initialize("I2C");

  // UI
  M5.Lcd.setRotation(3);
  M5.Lcd.fillScreen(BLACK);
  M5.Lcd.setTextSize(2);
  M5.Lcd.setCursor(0, 0);
  M5.Lcd.println("WindQX SA.01");
  M5.Lcd.setTextSize(1);

  Serial.println(SA01.getStatus());
  M5.Lcd.println(SA01.getStatus());
}

void loop() {
  // Keep button state updated (optional)
  M5.update();

  if (SA01.getData() == "OK") {
    float temperature = SA01.getTemperature();  // °C
    float wind = SA01.getWind();                // km/h

    // Serial output
    Serial.print(wind, 1);
    Serial.print(" km/h, ");
    Serial.print(temperature, 2);
    Serial.println(" °C");

    // Screen output
    M5.Lcd.fillRect(0, 30, 160, 80, BLACK);
    M5.Lcd.setCursor(0, 30);
    M5.Lcd.setTextSize(2);
    M5.Lcd.printf("Wind: %.1f\n", wind);
    M5.Lcd.printf("Temp: %.2f\n", temperature);
  } else {
    // Error/status
    Serial.println(SA01.getStatus());

    M5.Lcd.fillRect(0, 30, 160, 80, BLACK);
    M5.Lcd.setCursor(0, 30);
    M5.Lcd.setTextSize(1);
    M5.Lcd.println("Status:");
    M5.Lcd.println(SA01.getStatus());
  }

  delay(500);
}
