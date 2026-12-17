#ifndef CONFIG_H
#define CONFIG_H

// ============ WIFI CONFIGURATION ============
// Edit these values for your network
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// ============ AP MODE FALLBACK ============
// Used if WiFi connection fails
#define AP_SSID "SmartIrrigation"
#define AP_PASSWORD "farm1234"

// ============ PIN ASSIGNMENTS ============
#define PIN_SOIL_MOISTURE 34      // ADC1_CH6 - Capacitive soil moisture
#define PIN_DHT 4                 // DHT11 data
#define PIN_RELAY 5               // Relay control (active LOW)
#define PIN_MOTOR 18              // Motor control (via relay)
#define PIN_IR_1 19               // IR sensor 1 (water level)
#define PIN_IR_2 21               // IR sensor 2 (water level)
#define PIN_LED_STATUS 2          // Built-in LED

// ============ SENSOR SETTINGS ============
#define DHT_TYPE DHT11            // DHT11 or DHT22
#define SOIL_DRY_VALUE 4095       // ADC value in air (calibrate)
#define SOIL_WET_VALUE 1200       // ADC value in water (calibrate)

// ============ DEFAULT THRESHOLDS ============
#define DEFAULT_SOIL_THRESHOLD 40     // % - Start irrigation
#define DEFAULT_SOIL_MAX 80           // % - Stop irrigation
#define DEFAULT_IRRIGATION_DURATION 30 // seconds
#define DEFAULT_CHECK_INTERVAL 300000 // ms (5 minutes)
#define DEFAULT_AUTO_MODE true
#define DEFAULT_TEMP_THRESHOLD 35.0   // °C
#define DEFAULT_HUMIDITY_THRESHOLD 80 // %

// ============ TIMING ============
#define SENSOR_READ_INTERVAL 2000     // ms
#define STATUS_BROADCAST_INTERVAL 1000 // ms
#define MOTOR_MAX_RUNTIME 300000      // ms (5 min safety max)

// ============ WEB SERVER ============
#define WEB_SERVER_PORT 80
#define WS_PATH "/ws"

// ============ STORAGE ============
// Enable SPIFFS for settings persistence (requires partition scheme)
#define USE_SPIFFS false

#endif // CONFIG_H