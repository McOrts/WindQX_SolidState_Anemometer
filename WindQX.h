/*
  WindQX Library
  Author: McOrts (Carlos Orts)
  Date : Octover 2024
*/

#ifndef WINDQX_H
#define WINDQX_H

#include "Arduino.h"
#include <Wire.h>
#include <string.h>

// Default I2C 7-bit address for WindQX SA.01
#ifndef SA01_ADDR
#define SA01_ADDR 0x36
#endif

class WindQX {
  private:
    float _windKH;
    float _temperatureDeg;
    String _status;
    bool _useI2C;
  public:
    WindQX();
    // mode = "UART" (default) uses Serial frames, mode = "I2C" uses Wire.
    void Initialize(const char* mode = "UART");
    String getData();
  	float getWind();
  	float getTemperature();
    String getStatus();
};

#endif