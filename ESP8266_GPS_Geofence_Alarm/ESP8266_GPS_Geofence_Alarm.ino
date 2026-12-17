/*
 * ============================================================
 * ESP8266 GPS Geofencing and Voice Alert System
 * ============================================================
 *
 * Hardware:
 * - ESP8266 (Wemos D1 Mini / NodeMCU)
 * - RYS352A GPS Module
 * - DFPlayer Mini
 * - Speaker
 * - Push Button
 *
 * Features:
 * - Real-time GPS positioning
 * - Configurable geofence via mobile APP
 * - Automatic geofence violation detection
 * - DFPlayer Mini voice alert
 * - Physical button alarm acknowledgment
 * - EEPROM geofence storage
 * - Wi-Fi HTTP API
 *
 * ============================================================
 */

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <TinyGPS++.h>
#include <EEPROM.h>
#include <SoftwareSerial.h>
#include <math.h>
#include <stdlib.h>

// ============================================================
// 1. Wi-Fi Configuration
// ============================================================

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

ESP8266WebServer server(80);

// ============================================================
// 2. GPS Configuration
// ============================================================

// GPS TX -> ESP8266 RX (GPIO3)
// GPS VCC -> 3.3V
// GPS GND -> GND

TinyGPSPlus gps;

const unsigned long GPS_MAX_AGE = 10000;

// ============================================================
// 3. DFPlayer Mini Configuration
// ============================================================

// ESP8266 D1(GPIO5) <- DFPlayer TX
// ESP8266 D2(GPIO4) -> DFPlayer RX
// DFPlayer VCC -> 5V
// DFPlayer GND -> GND

const uint8_t MP3_RX_PIN = D1;
const uint8_t MP3_TX_PIN = D2;

SoftwareSerial mp3Serial(
  MP3_RX_PIN,
  MP3_TX_PIN
);

const uint8_t MP3_VOLUME = 5;

// Tested working SD card file index
const uint16_t TRACK_INDEX = 2;

bool mp3Initialized = false;
bool alarmPlaying = false;
bool alarmAcknowledged = false;

unsigned long lastAlarmPlay = 0;

const unsigned long ALARM_REPEAT_MS = 15000;

// ============================================================
// 4. Button Configuration
// ============================================================

// Button -> D5(GPIO14)
// Active LOW

const uint8_t BUTTON_PIN = D5;

bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;

unsigned long lastDebounceTime = 0;

const unsigned long DEBOUNCE_MS = 50;

// ============================================================
// 5. Geofence Configuration
// ============================================================

const uint32_t EEPROM_MAGIC = 0x47505331;
const int EEPROM_SIZE = 128;

struct FenceConfig {
  uint32_t magic;
  double lat;
  double lon;
  float radius;
};

FenceConfig fence;

bool fenceConfigured = false;
bool fenceStatusValid = false;
bool outside = false;

double distanceMeters = 0;

const float RETURN_MARGIN = 5.0;

// ============================================================
// 6. Timing Configuration
// ============================================================

unsigned long lastFenceUpdate = 0;
unsigned long lastWiFiAttempt = 0;

const unsigned long FENCE_UPDATE_MS = 1000;
const unsigned long WIFI_RETRY_MS = 10000;

// ============================================================
// 7. DFPlayer UART Command
// ============================================================

void sendMp3Command(
  uint8_t command,
  uint16_t parameter
) {

  uint8_t paramHigh = parameter >> 8;
  uint8_t paramLow = parameter & 0xFF;

  uint16_t checksum = (uint16_t)(
    0 - (
      0xFF +
      0x06 +
      command +
      paramHigh +
      paramLow
    )
  );

  uint8_t frame[10] = {
    0x7E,
    0xFF,
    0x06,
    command,
    0x00,
    paramHigh,
    paramLow,
    (uint8_t)(checksum >> 8),
    (uint8_t)(checksum & 0xFF),
    0xEF
  };

  mp3Serial.write(frame, sizeof(frame));
  mp3Serial.flush();
}

// ============================================================
// 8. Initialize DFPlayer
// ============================================================

void initializeMP3() {

  mp3Serial.begin(9600);

  delay(3000);

  // Select SD card
  sendMp3Command(0x09, 2);

  delay(1000);

  // Set volume
  sendMp3Command(0x06, MP3_VOLUME);

  delay(300);

  mp3Initialized = true;

  Serial.println("[MP3] Initialization commands sent");
}

// ============================================================
// 9. Play Audio
// ============================================================

void playTrack() {

  if (!mp3Initialized) return;

  // Working command confirmed during testing
  sendMp3Command(0x03, TRACK_INDEX);
}

// ============================================================
// 10. Stop Alarm
// ============================================================

void stopAlarm() {

  if (mp3Initialized && alarmPlaying) {

    sendMp3Command(0x16, 0);

    Serial.println("[MP3] Stop command sent");
  }

  alarmPlaying = false;
}

// ============================================================
// 11. Play Alarm
// ============================================================

void playAlarm() {

  if (!mp3Initialized) return;

  playTrack();

  alarmPlaying = true;

  lastAlarmPlay = millis();

  Serial.println("[ALARM] Geofence violation!");
}

// ============================================================
// 12. Button Handling
// ============================================================

void handleButton() {

  bool reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonReading) {

    lastDebounceTime = millis();
  }

  if (
    millis() - lastDebounceTime >=
    DEBOUNCE_MS
  ) {

    if (reading != stableButtonState) {

      stableButtonState = reading;

      if (stableButtonState == LOW) {

        Serial.println("[BUTTON] Pressed");

        // Only acknowledge an active alarm
        if (alarmPlaying && outside) {

          alarmAcknowledged = true;

          stopAlarm();

          Serial.println("[ALARM] Acknowledged");
        }
      }
    }
  }

  lastButtonReading = reading;
}

// ============================================================
// 13. EEPROM Save
// ============================================================

void saveFence() {

  fence.magic = EEPROM_MAGIC;

  EEPROM.put(0, fence);

  EEPROM.commit();
}

// ============================================================
// 14. EEPROM Load
// ============================================================

void loadFence() {

  EEPROM.get(0, fence);

  fenceConfigured =
    fence.magic == EEPROM_MAGIC &&
    isfinite(fence.lat) &&
    isfinite(fence.lon) &&
    isfinite(fence.radius) &&
    fence.lat >= -90 &&
    fence.lat <= 90 &&
    fence.lon >= -180 &&
    fence.lon <= 180 &&
    fence.radius >= 10 &&
    fence.radius <= 10000;

  if (!fenceConfigured) {

    fence.magic = EEPROM_MAGIC;
    fence.lat = 0;
    fence.lon = 0;
    fence.radius = 100;
  }
}

// ============================================================
// 15. GPS Validation
// ============================================================

bool gpsValid() {

  return gps.location.isValid() &&
         gps.location.age() < GPS_MAX_AGE;
}

// ============================================================
// 16. Geofence Detection
// ============================================================

void updateFenceStatus() {

  if (!fenceConfigured || !gpsValid()) {

    fenceStatusValid = false;

    outside = false;

    stopAlarm();

    return;
  }

  fenceStatusValid = true;

  distanceMeters =
    TinyGPSPlus::distanceBetween(
      gps.location.lat(),
      gps.location.lng(),
      fence.lat,
      fence.lon
    );

  // Outside geofence
  if (distanceMeters > fence.radius) {

    outside = true;
  }

  // Returned to safety zone
  else if (
    distanceMeters <
    fence.radius - RETURN_MARGIN
  ) {

    outside = false;

    alarmAcknowledged = false;

    stopAlarm();
  }
}

// ============================================================
// 17. Alarm Control
// ============================================================

void updateAlarm() {

  if (!fenceStatusValid) return;

  if (!outside) return;

  if (alarmAcknowledged) return;

  if (!alarmPlaying) {

    playAlarm();

    return;
  }

  // Repeat alarm every 15 seconds
  if (
    millis() - lastAlarmPlay >=
    ALARM_REPEAT_MS
  ) {

    playAlarm();
  }
}

// ============================================================
// 18. JSON Response
// ============================================================

void sendJson(
  int statusCode,
  const String& json
) {

  server.sendHeader(
    "Access-Control-Allow-Origin",
    "*"
  );

  server.send(
    statusCode,
    "application/json; charset=utf-8",
    json
  );
}

// ============================================================
// 19. GET /gps
// ============================================================

void handleGPS() {

  bool valid = gpsValid();

  String json = "{";

  json += "\"latitude\":";
  json += valid ?
    String(gps.location.lat(), 6) : "0";

  json += ",\"longitude\":";
  json += valid ?
    String(gps.location.lng(), 6) : "0";

  json += ",\"valid\":";
  json += valid ? "true" : "false";

  json += ",\"fenceConfigured\":";
  json += fenceConfigured ? "true" : "false";

  json += ",\"fenceStatusValid\":";
  json += fenceStatusValid ? "true" : "false";

  json += ",\"distance\":";
  json += String(distanceMeters, 2);

  json += ",\"outside\":";
  json += outside ? "true" : "false";

  json += ",\"radius\":";
  json += String(fence.radius, 2);

  json += ",\"alarmPlaying\":";
  json += alarmPlaying ? "true" : "false";

  json += ",\"alarmAcknowledged\":";
  json += alarmAcknowledged ? "true" : "false";

  json += "}";

  sendJson(200, json);
}

// ============================================================
// 20. GET /fence
// ============================================================

void handleFence() {

  String json = "{";

  json += "\"configured\":";
  json += fenceConfigured ? "true" : "false";

  json += ",\"homeLat\":";
  json += String(fence.lat, 6);

  json += ",\"homeLon\":";
  json += String(fence.lon, 6);

  json += ",\"radius\":";
  json += String(fence.radius, 2);

  json += "}";

  sendJson(200, json);
}

// ============================================================
// 21. POST /setFence
// ============================================================

void handleSetFence() {

  if (
    !server.hasArg("lat") ||
    !server.hasArg("lon") ||
    !server.hasArg("radius")
  ) {

    sendJson(
      400,
      "{\"success\":false,\"error\":\"missing_parameters\"}"
    );

    return;
  }

  char* endPtr;

  String latText = server.arg("lat");

  double newLat = strtod(
    latText.c_str(),
    &endPtr
  );

  bool latOK =
    endPtr != latText.c_str() &&
    *endPtr == '\0';

  String lonText = server.arg("lon");

  double newLon = strtod(
    lonText.c_str(),
    &endPtr
  );

  bool lonOK =
    endPtr != lonText.c_str() &&
    *endPtr == '\0';

  String radiusText = server.arg("radius");

  double newRadius = strtod(
    radiusText.c_str(),
    &endPtr
  );

  bool radiusOK =
    endPtr != radiusText.c_str() &&
    *endPtr == '\0';

  if (
    !latOK ||
    !lonOK ||
    !radiusOK ||
    !isfinite(newLat) ||
    !isfinite(newLon) ||
    !isfinite(newRadius) ||
    newLat < -90 ||
    newLat > 90 ||
    newLon < -180 ||
    newLon > 180 ||
    newRadius < 10 ||
    newRadius > 10000
  ) {

    sendJson(
      400,
      "{\"success\":false,\"error\":\"invalid_values\"}"
    );

    return;
  }

  // Stop previous alarm
  stopAlarm();

  fence.lat = newLat;
  fence.lon = newLon;
  fence.radius = (float)newRadius;

  fenceConfigured = true;
  fenceStatusValid = false;

  alarmAcknowledged = false;
  outside = false;
  distanceMeters = 0;

  saveFence();

  updateFenceStatus();

  String json = "{";

  json += "\"success\":true";
  json += ",\"configured\":true";

  json += ",\"homeLat\":";
  json += String(fence.lat, 6);

  json += ",\"homeLon\":";
  json += String(fence.lon, 6);

  json += ",\"radius\":";
  json += String(fence.radius, 2);

  json += "}";

  sendJson(200, json);
}

// ============================================================
// 22. HTTP Server
// ============================================================

void setupServer() {

  server.on(
    "/gps",
    HTTP_GET,
    handleGPS
  );

  server.on(
    "/fence",
    HTTP_GET,
    handleFence
  );

  server.on(
    "/setFence",
    HTTP_POST,
    handleSetFence
  );

  server.onNotFound([]() {

    server.send(
      404,
      "text/plain",
      "Not found"
    );
  });

  server.begin();

  Serial.println("[HTTP] Server started");
}

// ============================================================
// 23. Wi-Fi Connection
// ============================================================

void connectWiFi() {

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  Serial.println("[WiFi] Connecting...");

  unsigned long startedAt = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startedAt < 15000
  ) {

    delay(100);

    yield();
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.print("[WiFi] IP: ");
    Serial.println(WiFi.localIP());
  }
  else {

    Serial.println("[WiFi] Connection timeout");
  }
}

// ============================================================
// 24. SETUP
// ============================================================

void setup() {

  Serial.begin(115200);

  Serial.println();
  Serial.println("SYSTEM START");

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  EEPROM.begin(EEPROM_SIZE);

  loadFence();

  // Initialize DFPlayer
  initializeMP3();

  // No automatic audio playback at startup
  alarmPlaying = false;
  alarmAcknowledged = false;

  // Connect Wi-Fi
  connectWiFi();

  // Start HTTP server
  setupServer();

  lastFenceUpdate = millis();
  lastWiFiAttempt = millis();

  Serial.println("[SYSTEM] Ready");
}

// ============================================================
// 25. LOOP
// ============================================================

void loop() {

  // Receive GPS data
  while (Serial.available() > 0) {

    gps.encode(Serial.read());

    yield();
  }

  // Check button
  handleButton();

  // Update geofence
  if (
    millis() - lastFenceUpdate >=
    FENCE_UPDATE_MS
  ) {

    lastFenceUpdate = millis();

    updateFenceStatus();

    updateAlarm();
  }

  // Handle HTTP requests
  server.handleClient();

  // Reconnect Wi-Fi
  if (
    WiFi.status() != WL_CONNECTED &&
    millis() - lastWiFiAttempt >=
    WIFI_RETRY_MS
  ) {

    lastWiFiAttempt = millis();

    WiFi.reconnect();
  }

  yield();
}