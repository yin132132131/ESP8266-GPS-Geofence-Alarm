# ESP8266-Based GPS Geofencing and Voice Alert System

基於 ESP8266 之 GPS 電子圍籬與語音警報系統

## 📌 Project Overview

This project implements a GPS-based geofencing and voice alert system using the ESP8266 microcontroller.

The system is designed for elderly safety monitoring. It continuously receives GPS coordinates, calculates the distance from a predefined safety zone, and triggers an audible alert when the device moves outside the configured boundary.

Users can configure the geofence center and radius through a mobile application. The system also supports manual alarm acknowledgment using a physical button.

本專題開發一套基於 ESP8266 的 GPS 電子圍籬與語音警報系統，主要應用於長者外出安全監測。

系統透過 GPS 模組取得即時定位資訊，並計算目前位置與電子圍籬中心點的距離。使用者可透過手機 APP 設定安全範圍，當裝置超出設定範圍時，系統會觸發語音警報，並可透過實體按鈕停止警報。

## 🚀 Features

- Real-time GPS location tracking
- Configurable geofence center and radius
- Distance calculation using GPS coordinates
- Automatic geofence violation detection
- DFPlayer Mini voice alert
- Physical button for alarm acknowledgment
- EEPROM storage for geofence settings
- Wi-Fi HTTP API communication
- Mobile application integration

## 🔧 Hardware Components

| Component | Function |
|---|---|
| ESP8266 | Main microcontroller |
| RYS352A GPS | GPS location tracking |
| DFPlayer Mini | MP3 voice alert |
| Speaker | Audio output |
| Push Button | Alarm acknowledgment |
| MicroSD Card | MP3 file storage |

## ⚙️ System Architecture

```text
          Mobile APP
              |
    Configure Geofence
      (Center / Radius)
              |
              v
           ESP8266
              ^
              |
          GPS Module
              |
       GPS Coordinates
              |
              v
     Geofence Calculation
              |
       +------+------+
       |             |
     Inside        Outside
       |             |
    No Alert      DFPlayer
                     |
                   Speaker
                     |
                 Push Button
                     |
                 Stop Alarm
```

## 📡 Geofence Detection Logic

The system calculates the distance between the current GPS location and the configured geofence center.

- Inside the safety zone: No alarm.
- Outside the safety zone: Trigger voice alert.
- Button pressed: Stop and acknowledge the alarm.
- Return to the safety zone: Reset alarm acknowledgment.

A 5-meter return margin is used to reduce repeated alarm triggering caused by GPS fluctuations.

## 🧪 Experimental Results

The following functions have been tested:

| Test Item | Result |
|---|---|
| ESP8266 Wi-Fi connection | Passed |
| HTTP API communication | Passed |
| GPS positioning | Passed |
| Geofence distance calculation | Passed |
| Geofence violation detection | Passed |
| DFPlayer Mini audio playback | Passed |
| Physical button alarm stop | Passed |
| Automatic alert triggered by geofence exit | Pending full validation |

### GPS Geofence Test

| Parameter | Value |
|---|---|
| Geofence radius | 50 m |
| Measured distance | 409.79 m |
| GPS valid | True |
| Outside geofence | True |

The GPS positioning and geofence violation detection were successfully verified.

## 🔮 Future Improvements

- Improve the mobile application interface
- Add GPS signal-loss detection
- Reduce DFPlayer Mini standby noise
- Complete outdoor automatic alarm validation
- Optimize power supply and hardware integration

## 🛠️ Development Environment

- Arduino IDE
- ESP8266 Arduino Core
- TinyGPSPlus
- ESP8266WiFi
- ESP8266WebServer
- SoftwareSerial
- EEPROM
- MIT App Inventor
