/*******************************************************************
  WindQX SA.01 - I2C example for M5StickC (ESP32)

  Requires:
  - WindQX library: https://github.com/McOrts/WindQX_SolidState_Anemometer
  - M5Unified (M5Stack)

  WindQX SA.01 pin | M5StackDial pin (PORT A)
    - (black)      | GND
    + (red)        | 5V   (SA.01 needs 3.5–5.5V)
   SCL (white)     | GPIO15
   SDA (yellow)    | GPIO13

  Author: McOrts (Carlos Orts)
  Date : February 2026
*******************************************************************/
#include <M5Unified.h>
#include <Wire.h>
#include "WindQX.h"

WindQX SA01;

// M5Dial PORT.A I2C pins (external)
static const int I2C_SDA = 13;  // G13
static const int I2C_SCL = 15;  // G15

// Power hold pin for M5Dial
static const int HOLD_PIN = 46; // keep device on after wake

void setup() {
  // Keep power on (important on M5Dial)
  pinMode(HOLD_PIN, OUTPUT);
  digitalWrite(HOLD_PIN, HIGH);

  // Init M5 (display, touch, etc.)
  auto cfg = M5.config();
  M5.begin(cfg);

  // Init I2C on PORT.A
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000);

  // Init sensor in I2C mode
  SA01.Initialize("I2C");

  // UI
  M5.Display.setRotation(0);
  M5.Display.clear(BLACK);
  M5.Display.setTextSize(2);
  M5.Display.setCursor(10, 10);
  M5.Display.println("WindQX SA.01");

  M5.Display.setTextSize(1);
  M5.Display.setCursor(10, 40);
  M5.Display.println(SA01.getStatus());

  Serial.println(SA01.getStatus());
}

void loop() {
  M5.update();

  if (SA01.getData() == "OK") {
    float wind = SA01.getWind();               // km/h
    float temperature = SA01.getTemperature(); // °C

    // Serial
    Serial.printf("Wind: %.1f km/h, Temp: %.2f C\n", wind, temperature);

    // Screen
    M5.Display.fillRect(0, 70, 240, 170, BLACK);
    M5.Display.setTextSize(2);
    M5.Display.setCursor(10, 80);
    M5.Display.printf("Wind: %.1f", wind);
    M5.Display.setCursor(10, 120);
    M5.Display.printf("Temp: %.2f", temperature);
  } else {
    Serial.println(SA01.getStatus());

    M5.Display.fillRect(0, 70, 240, 170, BLACK);
    M5.Display.setTextSize(1);
    M5.Display.setCursor(10, 80);
    M5.Display.println("Status:");
    M5.Display.setCursor(10, 95);
    M5.Display.println(SA01.getStatus());
  }

  delay(500);
}