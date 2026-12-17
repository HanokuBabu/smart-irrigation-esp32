#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include "config.h"

// ============ SENSOR SETUP ============
DHT dht(PIN_DHT, DHT_TYPE);

// ============ THRESHOLDS & SETTINGS ============
struct Settings {
  int soilMoistureThreshold = DEFAULT_SOIL_THRESHOLD;
  int soilMoistureMax = DEFAULT_SOIL_MAX;
  int irrigationDuration = DEFAULT_IRRIGATION_DURATION;
  int checkInterval = DEFAULT_CHECK_INTERVAL;
  bool autoMode = DEFAULT_AUTO_MODE;
  bool motorEnabled = false;
  float tempThreshold = DEFAULT_TEMP_THRESHOLD;
  int humidityThreshold = DEFAULT_HUMIDITY_THRESHOLD;
} settings;

// ============ STATE VARIABLES ============
struct SensorData {
  int soilMoisture = 0;                // 0-100%
  float temperature = 0.0;             // °C
  float humidity = 0.0;                // %
  bool irSensor1 = false;              // IR sensor 1 state
  bool irSensor2 = false;              // IR sensor 2 state
  bool motorRunning = false;           // Motor state
  unsigned long lastIrrigation = 0;    // Timestamp of last irrigation
  unsigned long motorStartTime = 0;    // When motor started
  String lastError = "";               // Last error message
} sensorData;

// ============ WEB SERVER ============
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// ============ TIMING ============
unsigned long lastSensorRead = 0;
unsigned long lastAutoCheck = 0;
unsigned long lastStatusBroadcast = 0;
const unsigned long SENSOR_READ_INTERVAL_MS_MS = 2000;
const unsigned long STATUS_BROADCAST_INTERVAL_MS_MS = 1000;

// ============ FUNCTION PROTOTYPES ============
void initWiFi();
void initWebServer();
void handleWebSocketMessage(void* arg, uint8_t* data, size_t len);
void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len);
void readSensors();
void checkAutoIrrigation();
void controlMotor(bool enable);
void broadcastStatus();
String getSensorJSON();
void handleRoot(AsyncWebServerRequest* request);
void handleSettings(AsyncWebServerRequest* request);
void handleControl(AsyncWebServerRequest* request);
void handleData(AsyncWebServerRequest* request);

// ============ SETUP ============
void setup() {
  Serial.begin(115200);
  delay(1000);

  // Initialize pins
  pinMode(PIN_SOIL_MOISTURE, INPUT);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_MOTOR, OUTPUT);
  pinMode(PIN_IR_1, INPUT_PULLUP);
  pinMode(PIN_IR_2, INPUT_PULLUP);
  pinMode(PIN_LED_STATUS, OUTPUT);

  // Initial states
  digitalWrite(PIN_RELAY, HIGH);      // Relay active LOW
  digitalWrite(PIN_MOTOR, LOW);
  digitalWrite(PIN_LED_STATUS, LOW);

  // Initialize DHT
  dht.begin();

  // Connect to WiFi
  initWiFi();

  // Setup web server
  initWebServer();

  // Start server
  server.begin();
  Serial.println("Server started");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// ============ LOOP ============
void loop() {
  unsigned long now = millis();

  // Read sensors periodically
  if (now - lastSensorRead >= SENSOR_READ_INTERVAL_MS) {
    readSensors();
    lastSensorRead = now;
  }

  // Check auto irrigation
  if (settings.autoMode && (now - lastAutoCheck >= settings.checkInterval)) {
    checkAutoIrrigation();
    lastAutoCheck = now;
  }

  // Handle motor timeout
  if (sensorData.motorRunning && (now - sensorData.motorStartTime >= settings.irrigationDuration * 1000)) {
    controlMotor(false);
    sensorData.lastError = "Irrigation completed - motor auto-stopped";
  }

  // Broadcast status via WebSocket
  if (now - lastStatusBroadcast >= STATUS_BROADCAST_INTERVAL_MS) {
    broadcastStatus();
    lastStatusBroadcast = now;
  }

  // Blink LED for status
  digitalWrite(PIN_LED_STATUS, sensorData.motorRunning ? HIGH : (WiFi.isConnected() ? HIGH : (now / 500) % 2));
}

// ============ WIFI INITIALIZATION ============
void initWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to WiFi");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("Connected! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println();
    Serial.println("WiFi connection failed - starting AP mode");
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());
  }
}

// ============ WEB SERVER SETUP ============
void initWebServer() {
  // WebSocket
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);

  // Serve static files from SPIFFS (if available)
  // For now, serve HTML directly

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/settings", HTTP_GET, handleSettings);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/control", HTTP_POST, handleControl);
  server.on("/api/data", HTTP_GET, handleData);
  server.on("/api/history", HTTP_GET, [](AsyncWebServerRequest* request) {
    // Return irrigation history (simplified)
    StaticJsonDocument<512> doc;
    JsonArray history = doc.createNestedArray("history");
    JsonObject entry = history.createNestedObject();
    entry["timestamp"] = sensorData.lastIrrigation;
    entry["duration"] = settings.irrigationDuration;
    entry["soilMoistureBefore"] = sensorData.soilMoisture;
    entry["trigger"] = "auto";
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });

  // CORS headers
  server.onNotFound([](AsyncWebServerRequest* request) {
    if (request->method() == HTTP_OPTIONS) {
      request->send(200);
    } else {
      request->send(404, "text/plain", "Not found");
    }
  });
}

// ============ WEBSOCKET HANDLER ============
void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      Serial.printf("WebSocket client #%u connected\n", client->id());
      client->text(getSensorJSON());
      break;
    case WS_EVT_DISCONNECT:
      Serial.printf("WebSocket client #%u disconnected\n", client->id());
      break;
    case WS_EVT_DATA:
      handleWebSocketMessage(arg, data, len);
      break;
    default:
      break;
  }
}

void handleWebSocketMessage(void* arg, uint8_t* data, size_t len) {
  AwsFrameInfo* info = (AwsFrameInfo*)arg;
  if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
    data[len] = 0;
    String message = (char*)data;

    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, message);
    if (!error) {
      String cmd = doc["command"];
      if (cmd == "getSettings") {
        ws.textAll(getSensorJSON());
      } else if (cmd == "updateSettings") {
        if (doc.containsKey("soilMoistureThreshold")) settings.soilMoistureThreshold = doc["soilMoistureThreshold"];
        if (doc.containsKey("soilMoistureMax")) settings.soilMoistureMax = doc["soilMoistureMax"];
        if (doc.containsKey("irrigationDuration")) settings.irrigationDuration = doc["irrigationDuration"];
        if (doc.containsKey("checkInterval")) settings.checkInterval = doc["checkInterval"] * 1000;
        if (doc.containsKey("autoMode")) settings.autoMode = doc["autoMode"];
        if (doc.containsKey("tempThreshold")) settings.tempThreshold = doc["tempThreshold"];
        if (doc.containsKey("humidityThreshold")) settings.humidityThreshold = doc["humidityThreshold"];
        broadcastStatus();
      } else if (cmd == "motorControl") {
        bool enable = doc["enable"];
        controlMotor(enable);
      } else if (cmd == "toggleAuto") {
        settings.autoMode = !settings.autoMode;
        broadcastStatus();
      }
    }
  }
}

// ============ HTTP HANDLERS ============
void handleRoot(AsyncWebServerRequest* request) {
  String html = getDashboardHTML();
  request->send(200, "text/html", html);
}

void handleSettings(AsyncWebServerRequest* request) {
  if (request->method() == HTTP_GET) {
    StaticJsonDocument<512> doc;
    doc["soilMoistureThreshold"] = settings.soilMoistureThreshold;
    doc["soilMoistureMax"] = settings.soilMoistureMax;
    doc["irrigationDuration"] = settings.irrigationDuration;
    doc["checkInterval"] = settings.checkInterval / 1000;
    doc["autoMode"] = settings.autoMode;
    doc["tempThreshold"] = settings.tempThreshold;
    doc["humidityThreshold"] = settings.humidityThreshold;
    doc["wifiConnected"] = (WiFi.status() == WL_CONNECTED);
    doc["ipAddress"] = WiFi.localIP().toString();
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  } else if (request->method() == HTTP_POST) {
    // Handle JSON body
    request->send(200, "application/json", "{\"status\":\"ok\"}");
  }
}

void handleControl(AsyncWebServerRequest* request) {
  if (request->hasParam("action", true)) {
    String action = request->getParam("action", true)->value();
    if (action == "motorOn") {
      controlMotor(true);
      request->send(200, "application/json", "{\"status\":\"motor on\"}");
    } else if (action == "motorOff") {
      controlMotor(false);
      request->send(200, "application/json", "{\"status\":\"motor off\"}");
    } else if (action == "toggleAuto") {
      settings.autoMode = !settings.autoMode;
      request->send(200, "application/json", "{\"autoMode\":" + String(settings.autoMode) + "}");
    } else {
      request->send(400, "application/json", "{\"error\":\"invalid action\"}");
    }
  } else {
    request->send(400, "application/json", "{\"error\":\"missing action\"}");
  }
}

void handleData(AsyncWebServerRequest* request) {
  request->send(200, "application/json", getSensorJSON());
}

// ============ SENSOR READING ============
void readSensors() {
  // Read soil moisture (analog 0-4095 -> 0-100%)
  int rawMoisture = analogRead(PIN_SOIL_MOISTURE);
  // Calibrate using config values
  sensorData.soilMoisture = map(rawMoisture, SOIL_DRY_VALUE, SOIL_WET_VALUE, 0, 100);
  sensorData.soilMoisture = constrain(sensorData.soilMoisture, 0, 100);

  // Read DHT11
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (!isnan(t)) sensorData.temperature = t;
  if (!isnan(h)) sensorData.humidity = h;

  // Read IR sensors (active LOW typically)
  sensorData.irSensor1 = !digitalRead(PIN_IR_1);
  sensorData.irSensor2 = !digitalRead(PIN_IR_2);

  // Log readings
  Serial.printf("Soil: %d%% | Temp: %.1f°C | Hum: %.1f%% | IR1: %d | IR2: %d | Motor: %s\n",
    sensorData.soilMoisture, sensorData.temperature, sensorData.humidity,
    sensorData.irSensor1, sensorData.irSensor2,
    sensorData.motorRunning ? "ON" : "OFF");
}

// ============ AUTO IRRIGATION LOGIC ============
void checkAutoIrrigation() {
  if (!settings.autoMode) return;

  // Check if irrigation needed
  bool needWater = sensorData.soilMoisture < settings.soilMoistureThreshold;
  bool waterLevelOK = sensorData.irSensor1 || sensorData.irSensor2; // At least one IR detects water
  bool notRecentlyWatered = (millis() - sensorData.lastIrrigation) > (settings.checkInterval * 2);

  if (needWater && waterLevelOK && notRecentlyWatered && !sensorData.motorRunning) {
    Serial.println("Auto irrigation triggered");
    sensorData.lastError = "";
    controlMotor(true);
    sensorData.lastIrrigation = millis();
  } else if (sensorData.soilMoisture >= settings.soilMoistureMax && sensorData.motorRunning) {
    Serial.println("Soil moisture reached max - stopping motor");
    controlMotor(false);
  } else if (!waterLevelOK && sensorData.motorRunning) {
    Serial.println("Water level low - stopping motor");
    controlMotor(false);
    sensorData.lastError = "Water level low - irrigation stopped";
  }
}

// ============ MOTOR CONTROL ============
void controlMotor(bool enable) {
  sensorData.motorRunning = enable;
  sensorData.motorStartTime = millis();

  if (enable) {
    digitalWrite(PIN_RELAY, LOW);      // Relay active LOW
    digitalWrite(PIN_MOTOR, HIGH);
    settings.motorEnabled = true;
    Serial.println("Motor ON");
  } else {
    digitalWrite(PIN_RELAY, HIGH);
    digitalWrite(PIN_MOTOR, LOW);
    settings.motorEnabled = false;
    Serial.println("Motor OFF");
  }

  broadcastStatus();
}

// ============ STATUS BROADCAST ============
void broadcastStatus() {
  if (ws.count() > 0) {
    ws.textAll(getSensorJSON());
  }
}

String getSensorJSON() {
  StaticJsonDocument<1024> doc;
  doc["soilMoisture"] = sensorData.soilMoisture;
  doc["temperature"] = sensorData.temperature;
  doc["humidity"] = sensorData.humidity;
  doc["irSensor1"] = sensorData.irSensor1;
  doc["irSensor2"] = sensorData.irSensor2;
  doc["motorRunning"] = sensorData.motorRunning;
  doc["lastIrrigation"] = sensorData.lastIrrigation;
  doc["lastError"] = sensorData.lastError;
  doc["autoMode"] = settings.autoMode;
  doc["settings"] = JsonObject();
  doc["settings"]["soilMoistureThreshold"] = settings.soilMoistureThreshold;
  doc["settings"]["soilMoistureMax"] = settings.soilMoistureMax;
  doc["settings"]["irrigationDuration"] = settings.irrigationDuration;
  doc["settings"]["checkInterval"] = settings.checkInterval / 1000;
  doc["settings"]["tempThreshold"] = settings.tempThreshold;
  doc["settings"]["humidityThreshold"] = settings.humidityThreshold;
  doc["wifi"] = (WiFi.status() == WL_CONNECTED);
  doc["ip"] = WiFi.localIP().toString();
  doc["uptime"] = millis();

  String output;
  serializeJson(doc, output);
  return output;
}

// ============ DASHBOARD HTML ============
String getDashboardHTML() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Smart Irrigation Dashboard</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; background: #f5f7fa; min-height: 100vh; padding: 20px; }
    .container { max-width: 1200px; margin: 0 auto; }
    header { text-align: center; margin-bottom: 30px; }
    h1 { color: #2c3e50; font-size: 2rem; font-weight: 600; }
    .subtitle { color: #7f8c8d; margin-top: 8px; }

    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 20px; margin-bottom: 20px; }
    .card { background: white; border-radius: 12px; padding: 20px; box-shadow: 0 2px 8px rgba(0,0,0,0.08); transition: transform 0.2s, box-shadow 0.2s; }
    .card:hover { transform: translateY(-2px); box-shadow: 0 4px 16px rgba(0,0,0,0.12); }
    .card h3 { color: #2c3e50; font-size: 1rem; font-weight: 600; margin-bottom: 12px; display: flex; align-items: center; gap: 8px; }
    .card h3::before { content: ''; width: 8px; height: 8px; border-radius: 50%; background: var(--accent); }
    .card.soil { --accent: #27ae60; }
    .card.temp { --accent: #e74c3c; }
    .card.humidity { --accent: #3498db; }
    .card.motor { --accent: #f39c12; }
    .card.settings { --accent: #9b59b6; grid-column: 1 / -1; }
    .card.irrigation { --accent: #1abc9c; }

    .value { font-size: 3rem; font-weight: 700; color: #2c3e50; line-height: 1; }
    .value.small { font-size: 2rem; }
    .unit { font-size: 1rem; color: #7f8c8d; margin-left: 4px; }
    .label { color: #7f8c8d; font-size: 0.875rem; margin-top: 4px; }

    .status-badge { display: inline-block; padding: 6px 12px; border-radius: 20px; font-size: 0.75rem; font-weight: 600; text-transform: uppercase; }
    .status-on { background: #e8f8f0; color: #27ae60; }
    .status-off { background: #fdf2e9; color: #f39c12; }
    .status-auto { background: #ebf5fb; color: #3498db; }
    .status-manual { background: #fef5e7; color: #e67e22; }

    .btn { padding: 12px 24px; border: none; border-radius: 8px; font-size: 1rem; font-weight: 600; cursor: pointer; transition: all 0.2s; display: inline-flex; align-items: center; gap: 8px; }
    .btn-primary { background: #27ae60; color: white; }
    .btn-primary:hover { background: #219a52; }
    .btn-danger { background: #e74c3c; color: white; }
    .btn-danger:hover { background: #c0392b; }
    .btn-secondary { background: #ecf0f1; color: #2c3e50; }
    .btn-secondary:hover { background: #bdc3c7; }
    .btn:disabled { opacity: 0.6; cursor: not-allowed; }
    .btn-group { display: flex; gap: 12px; flex-wrap: wrap; margin-top: 16px; }

    .setting-row { display: flex; justify-content: space-between; align-items: center; padding: 12px 0; border-bottom: 1px solid #ecf0f1; }
    .setting-row:last-child { border-bottom: none; }
    .setting-info { display: flex; flex-direction: column; gap: 4px; }
    .setting-label { font-weight: 500; color: #2c3e50; }
    .setting-desc { font-size: 0.75rem; color: #7f8c8d; }
    .setting-control { display: flex; align-items: center; gap: 12px; }
    input[type="range"] { width: 150px; accent-color: var(--accent); }
    input[type="number"] { width: 70px; padding: 8px; border: 1px solid #ddd; border-radius: 6px; font-size: 0.9rem; }
    .toggle { position: relative; width: 56px; height: 28px; }
    .toggle input { opacity: 0; width: 0; height: 0; }
    .toggle-slider { position: absolute; cursor: pointer; top: 0; left: 0; right: 0; bottom: 0; background: #bdc3c7; border-radius: 28px; transition: 0.3s; }
    .toggle-slider::before { position: absolute; content: ''; height: 22px; width: 22px; left: 3px; bottom: 3px; background: white; border-radius: 50%; transition: 0.3s; box-shadow: 0 2px 4px rgba(0,0,0,0.2); }
    .toggle input:checked + .toggle-slider { background: var(--accent); }
    .toggle input:checked + .toggle-slider::before { transform: translateX(28px); }

    .alert { padding: 12px 16px; border-radius: 8px; margin-bottom: 20px; display: flex; align-items: center; gap: 12px; animation: slideIn 0.3s; }
    .alert-warning { background: #fef9e7; border: 1px solid #f5d05c; color: #b7950b; }
    .alert-error { background: #fdedec; border: 1px solid #f5b7b1; color: #c0392b; }
    .alert-info { background: #ebf5fb; border: 1px solid #aed6f1; color: #2e86c1; }
    @keyframes slideIn { from { opacity: 0; transform: translateY(-10px); } to { opacity: 1; transform: translateY(0); } }

    .history-table { width: 100%; border-collapse: collapse; margin-top: 16px; }
    .history-table th, .history-table td { padding: 12px; text-align: left; border-bottom: 1px solid #ecf0f1; }
    .history-table th { color: #7f8c8d; font-weight: 600; font-size: 0.875rem; text-transform: uppercase; }
    .history-table tr:hover { background: #f8f9fa; }

    .connection-status { display: flex; align-items: center; gap: 8px; font-size: 0.875rem; color: #7f8c8d; }
    .connection-dot { width: 8px; height: 8px; border-radius: 50%; }
    .connection-dot.connected { background: #27ae60; }
    .connection-dot.disconnected { background: #e74c3c; }

    @media (max-width: 600px) {
      .value { font-size: 2.5rem; }
      .btn { width: 100%; justify-content: center; }
    }
  </style>
</head>
<body>
  <div class="container">
    <header>
      <h1>🌱 Smart Irrigation System</h1>
      <p class="subtitle">Real-time monitoring & automated watering</p>
    </header>

    <div id="alerts"></div>

    <div class="grid">
      <!-- Soil Moisture Card -->
      <div class="card soil">
        <h3>Soil Moisture</h3>
        <div class="value" id="soilValue">--<span class="unit">%</span></div>
        <div class="label">Threshold: <span id="soilThreshold">40%</span> | Max: <span id="soilMax">80%</span></div>
        <div class="progress-bar" style="margin-top: 12px; height: 8px; background: #ecf0f1; border-radius: 4px; overflow: hidden;">
          <div id="soilBar" style="width: 0%; height: 100%; background: #27ae60; transition: width 0.5s;"></div>
        </div>
      </div>

      <!-- Temperature Card -->
      <div class="card temp">
        <h3>Temperature</h3>
        <div class="value" id="tempValue">--<span class="unit">°C</span></div>
        <div class="label">Alert threshold: <span id="tempThreshold">35°C</span></div>
      </div>

      <!-- Humidity Card -->
      <div class="card humidity">
        <h3>Humidity</h3>
        <div class="value" id="humValue">--<span class="unit">%</span></div>
        <div class="label">Alert threshold: <span id="humThreshold">80%</span></div>
      </div>

      <!-- Motor Card -->
      <div class="card motor">
        <h3>Water Motor</h3>
        <div class="value small" id="motorStatus">--</div>
        <div class="label">Runtime: <span id="motorRuntime">0s</span> / <span id="maxDuration">30s</span></div>
        <div class="btn-group">
          <button class="btn btn-primary" id="btnMotorOn" onclick="controlMotor(true)">💧 Start Motor</button>
          <button class="btn btn-danger" id="btnMotorOff" onclick="controlMotor(false)">⏹ Stop Motor</button>
        </div>
      </div>

      <!-- Settings Card -->
      <div class="card settings">
        <h3>Settings</h3>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Soil Moisture Threshold</span>
            <span class="setting-desc">Start irrigation when soil drops below this %</span>
          </div>
          <div class="setting-control">
            <input type="range" id="setSoilThreshold" min="10" max="90" value="40" oninput="updateSetting('soilMoistureThreshold', this.value)">
            <input type="number" id="setSoilThresholdNum" min="10" max="90" value="40" onchange="updateSetting('soilMoistureThreshold', this.value)">
            <span>%</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Soil Moisture Max</span>
            <span class="setting-desc">Stop irrigation when soil reaches this %</span>
          </div>
          <div class="setting-control">
            <input type="range" id="setSoilMax" min="50" max="100" value="80" oninput="updateSetting('soilMoistureMax', this.value)">
            <input type="number" id="setSoilMaxNum" min="50" max="100" value="80" onchange="updateSetting('soilMoistureMax', this.value)">
            <span>%</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Irrigation Duration</span>
            <span class="setting-desc">How long to run the motor (seconds)</span>
          </div>
          <div class="setting-control">
            <input type="range" id="setDuration" min="10" max="300" value="30" oninput="updateSetting('irrigationDuration', this.value)">
            <input type="number" id="setDurationNum" min="10" max="300" value="30" onchange="updateSetting('irrigationDuration', this.value)">
            <span>s</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Check Interval</span>
            <span class="setting-desc">Time between automatic checks (seconds)</span>
          </div>
          <div class="setting-control">
            <input type="range" id="setInterval" min="60" max="3600" value="300" step="60" oninput="updateSetting('checkInterval', this.value)">
            <input type="number" id="setIntervalNum" min="60" max="3600" value="300" step="60" onchange="updateSetting('checkInterval', this.value)">
            <span>s</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Auto Mode</span>
            <span class="setting-desc">Automatically control irrigation based on soil moisture</span>
          </div>
          <div class="setting-control">
            <label class="toggle" style="--accent: #9b59b6;">
              <input type="checkbox" id="setAutoMode" checked onchange="updateSetting('autoMode', this.checked)">
              <span class="toggle-slider"></span>
            </label>
            <span id="autoModeLabel" class="status-badge status-auto">Auto</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Temp Alert Threshold</span>
            <span class="setting-desc">Alert when temperature exceeds this value</span>
          </div>
          <div class="setting-control">
            <input type="number" id="setTempThreshold" min="20" max="50" value="35" step="0.5" onchange="updateSetting('tempThreshold', this.value)">
            <span>°C</span>
          </div>
        </div>
        <div class="setting-row">
          <div class="setting-info">
            <span class="setting-label">Humidity Alert Threshold</span>
            <span class="setting-desc">Alert when humidity exceeds this value</span>
          </div>
          <div class="setting-control">
            <input type="number" id="setHumThreshold" min="50" max="100" value="80" onchange="updateSetting('humidityThreshold', this.value)">
            <span>%</span>
          </div>
        </div>
      </div>

      <!-- Irrigation History Card -->
      <div class="card irrigation">
        <h3>Irrigation History</h3>
        <table class="history-table">
          <thead>
            <tr>
              <th>Time</th>
              <th>Duration</th>
              <th>Soil Before</th>
              <th>Trigger</th>
            </tr>
          </thead>
          <tbody id="historyBody">
            <tr><td colspan="4" style="color: #7f8c8d; text-align: center;">Loading...</td></tr>
          </tbody>
        </table>
      </div>
    </div>

    <div class="connection-status">
      <span class="connection-dot" id="connDot"></span>
      <span id="connStatus">Connecting...</span>
      <span id="ipAddress" style="margin-left: auto; font-family: monospace; font-size: 0.8rem;"></span>
    </div>
  </div>

  <script>
    // ============ STATE ============
    let ws = null;
    let reconnectAttempts = 0;
    const maxReconnectAttempts = 10;
    let motorStartTime = 0;
    let motorTimer = null;

    // ============ DOM ELEMENTS ============
    const elements = {
      soilValue: document.getElementById('soilValue'),
      soilBar: document.getElementById('soilBar'),
      soilThreshold: document.getElementById('soilThreshold'),
      soilMax: document.getElementById('soilMax'),
      tempValue: document.getElementById('tempValue'),
      tempThreshold: document.getElementById('tempThreshold'),
      humValue: document.getElementById('humValue'),
      humThreshold: document.getElementById('humThreshold'),
      motorStatus: document.getElementById('motorStatus'),
      motorRuntime: document.getElementById('motorRuntime'),
      maxDuration: document.getElementById('maxDuration'),
      btnMotorOn: document.getElementById('btnMotorOn'),
      btnMotorOff: document.getElementById('btnMotorOff'),
      historyBody: document.getElementById('historyBody'),
      connDot: document.getElementById('connDot'),
      connStatus: document.getElementById('connStatus'),
      ipAddress: document.getElementById('ipAddress'),
      alerts: document.getElementById('alerts'),
      // Settings inputs
      setSoilThreshold: document.getElementById('setSoilThreshold'),
      setSoilThresholdNum: document.getElementById('setSoilThresholdNum'),
      setSoilMax: document.getElementById('setSoilMax'),
      setSoilMaxNum: document.getElementById('setSoilMaxNum'),
      setDuration: document.getElementById('setDuration'),
      setDurationNum: document.getElementById('setDurationNum'),
      setInterval: document.getElementById('setInterval'),
      setIntervalNum: document.getElementById('setIntervalNum'),
      setAutoMode: document.getElementById('setAutoMode'),
      autoModeLabel: document.getElementById('autoModeLabel'),
      setTempThreshold: document.getElementById('setTempThreshold'),
      setHumThreshold: document.getElementById('setHumThreshold')
    };

    // ============ WEBSOCKET ============
    function connectWebSocket() {
      const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
      ws = new WebSocket(`${protocol}//${window.location.host}/ws`);

      ws.onopen = () => {
        console.log('WebSocket connected');
        reconnectAttempts = 0;
        updateConnectionStatus(true);
        ws.send(JSON.stringify({command: 'getSettings'}));
      };

      ws.onmessage = (event) => {
        try {
          const data = JSON.parse(event.data);
          updateDashboard(data);
        } catch (e) {
          console.error('Parse error:', e);
        }
      };

      ws.onclose = () => {
        console.log('WebSocket disconnected');
        updateConnectionStatus(false);
        if (reconnectAttempts < maxReconnectAttempts) {
          reconnectAttempts++;
          setTimeout(connectWebSocket, 2000 * Math.min(reconnectAttempts, 5));
        }
      };

      ws.onerror = (error) => {
        console.error('WebSocket error:', error);
      };
    }

    function updateConnectionStatus(connected) {
      elements.connDot.className = 'connection-dot ' + (connected ? 'connected' : 'disconnected');
      elements.connStatus.textContent = connected ? 'Connected' : 'Disconnected';
    }

    // ============ DASHBOARD UPDATE ============
    function updateDashboard(data) {
      // Soil moisture
      elements.soilValue.innerHTML = `${data.soilMoisture}<span class="unit">%</span>`;
      elements.soilBar.style.width = `${data.soilMoisture}%`;
      elements.soilThreshold.textContent = `${data.settings.soilMoistureThreshold}%`;
      elements.soilMax.textContent = `${data.settings.soilMoistureMax}%`;

      // Temperature
      elements.tempValue.innerHTML = `${data.temperature.toFixed(1)}<span class="unit">°C</span>`;
      elements.tempThreshold.textContent = `${data.settings.tempThreshold}°C`;
      if (data.temperature > data.settings.tempThreshold) {
        showAlert(`High temperature: ${data.temperature.toFixed(1)}°C`, 'warning');
      }

      // Humidity
      elements.humValue.innerHTML = `${data.humidity.toFixed(1)}<span class="unit">%</span>`;
      elements.humThreshold.textContent = `${data.settings.humidityThreshold}%`;
      if (data.humidity > data.settings.humidityThreshold) {
        showAlert(`High humidity: ${data.humidity.toFixed(1)}%`, 'warning');
      }

      // Motor
      const motorRunning = data.motorRunning;
      elements.motorStatus.innerHTML = motorRunning
        ? '<span class="status-badge status-on">Running</span>'
        : '<span class="status-badge status-off">Stopped</span>';
      elements.btnMotorOn.disabled = motorRunning;
      elements.btnMotorOff.disabled = !motorRunning;
      elements.maxDuration.textContent = `${data.settings.irrigationDuration}s`;

      if (motorRunning && data.motorStartTime) {
        const runtime = Math.floor((Date.now() - data.motorStartTime) / 1000);
        elements.motorRuntime.textContent = `${runtime}s`;
      } else {
        elements.motorRuntime.textContent = '0s';
      }

      // Settings sync
      elements.setSoilThreshold.value = data.settings.soilMoistureThreshold;
      elements.setSoilThresholdNum.value = data.settings.soilMoistureThreshold;
      elements.setSoilMax.value = data.settings.soilMoistureMax;
      elements.setSoilMaxNum.value = data.settings.soilMoistureMax;
      elements.setDuration.value = data.settings.irrigationDuration;
      elements.setDurationNum.value = data.settings.irrigationDuration;
      elements.setInterval.value = data.settings.checkInterval;
      elements.setIntervalNum.value = data.settings.checkInterval;
      elements.setAutoMode.checked = data.autoMode;
      elements.setTempThreshold.value = data.settings.tempThreshold;
      elements.setHumThreshold.value = data.settings.humidityThreshold;

      // Auto mode label
      elements.autoModeLabel.textContent = data.autoMode ? 'Auto' : 'Manual';
      elements.autoModeLabel.className = 'status-badge ' + (data.autoMode ? 'status-auto' : 'status-manual');

      // IP Address
      if (data.ip) elements.ipAddress.textContent = data.ip;

      // Error alert
      if (data.lastError) {
        showAlert(data.lastError, 'error');
      }
    }

    // ============ CONTROLS ============
    function controlMotor(enable) {
      if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({command: 'motorControl', enable: enable}));
      }
    }

    function updateSetting(key, value) {
      // Sync slider and number inputs
      const slider = document.getElementById(`set${key.charAt(0).toUpperCase() + key.slice(1)}`);
      const numInput = document.getElementById(`set${key.charAt(0).toUpperCase() + key.slice(1)}Num`);
      if (slider) slider.value = value;
      if (numInput) numInput.value = value;

      if (ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({command: 'updateSettings', [key]: value}));
      }
    }

    // Auto mode toggle
    elements.setAutoMode.addEventListener('change', (e) => {
      updateSetting('autoMode', e.target.checked);
    });

    // ============ ALERTS ============
    function showAlert(message, type = 'info') {
      const alertDiv = document.createElement('div');
      alertDiv.className = `alert alert-${type}`;
      const icons = { warning: '⚠️', error: '❌', info: 'ℹ️' };
      alertDiv.innerHTML = `<span>${icons[type]}</span><span>${message}</span>`;
      elements.alerts.appendChild(alertDiv);
      setTimeout(() => alertDiv.remove(), 8000);
    }

    // ============ HISTORY ============
    async function loadHistory() {
      try {
        const res = await fetch('/api/history');
        const data = await res.json();
        renderHistory(data.history || []);
      } catch (e) {
        console.error('History load failed:', e);
      }
    }

    function renderHistory(history) {
      if (!history.length) {
        elements.historyBody.innerHTML = '<tr><td colspan="4" style="color: #7f8c8d; text-align: center;">No irrigation history yet</td></tr>';
        return;
      }
      elements.historyBody.innerHTML = history.map(h => `
        <tr>
          <td>${new Date(h.timestamp).toLocaleString()}</td>
          <td>${h.duration}s</td>
          <td>${h.soilMoistureBefore}%</td>
          <td><span class="status-badge ${h.trigger === 'auto' ? 'status-auto' : 'status-manual'}">${h.trigger}</span></td>
        </tr>
      `).join('');
    }

    // ============ INIT ============
    connectWebSocket();
    loadHistory();
    setInterval(loadHistory, 30000);

    // Sync number inputs with sliders
    ['SoilThreshold', 'SoilMax', 'Duration', 'Interval'].forEach(key => {
      const slider = document.getElementById(`set${key}`);
      const num = document.getElementById(`set${key}Num`);
      if (slider && num) {
        slider.addEventListener('input', () => num.value = slider.value);
        num.addEventListener('input', () => slider.value = num.value);
      }
    });
  </script>
</body>
</html>
)rawliteral";
}