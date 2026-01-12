# WindQX Arduino Library for solid state anemometer
[![GitHub release (latest by date including pre-releases)](https://img.shields.io/github/v/release/McOrts/WindQX_SolidState_Anemometer?include_prereleases)](https://github.com/McOrts/WindQX_SolidState_Anemometer/releases) [![Arduino Registry](https://www.ardu-badge.com/badge/WindQX_SolidState_Anemometer.svg)](https://www.arduinolibraries.info/libraries/wind-qx_solid-state_anemometer) [![Framework](https://img.shields.io/badge/Framework-Arduino-blue)](https://www.arduino.cc/) ![GitHub](https://img.shields.io/github/license/McOrts/WindQX_SolidState_Anemometer) ![GitHub last commit](https://img.shields.io/github/last-commit/McOrts/WindQX_SolidState_Anemometer)

It measures the wind speed and the temperature from IoT devices made by [ECD (e.g. SA.01)](https://ecdsl.com/en/producto/sa-01-2/). The library is designed to be used with the Arduino IDE. Compatible with most Arduino and ESP boards.

## List of response statuses
| Message | Description |
|-----------|-----------|
| OK | Correct reading |
| Reading error | Incorrect reading due to corrupt or incomplete data frame |
| Wet sensor | The internal sensor of the anemometer is wet |
| Not connected | Sensor not connected |

## Sample sensor device
<img src="https://github.com/ElectronicCircuitDesing/solid_state_anemometer_wifi/blob/main/img/IMG_7342.png" width="300" align="center"/>
