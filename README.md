# Smart Irrigation System for ESP32

A complete IoT-based smart irrigation system with real-time web dashboard, automatic watering based on soil moisture, and water optimization features.

## Features

- 🌱 **Real-time Monitoring** - Soil moisture, temperature, humidity, water level
- 💧 **Auto Irrigation** - Waters only when needed, stops at optimal moisture
- 📊 **Web Dashboard** - Live charts, manual control, settings management
- ⚡ **WebSocket Updates** - Real-time data without polling
- 🔧 **Configurable Thresholds** - Adjust all parameters via web UI
- 📱 **Mobile Responsive** - Works on phone, tablet, desktop
- 🛡️ **Safety Features** - Water level detection, max runtime, error handling

## Hardware Required

| Component | Qty | Approx Cost |
|-----------|-----|-------------|
| ESP32 DevKit V1 | 1 | $8-12 |
| Capacitive Soil Moisture Sensor v2.0 | 1 | $3-5 |
| DHT11 Temp/Humidity Sensor | 1 | $2-3 |
| IR Obstacle Sensors | 2 | $2-4 |
| 5V Relay Module (1-ch) | 1 | $1-2 |
| 5V DC Water Pump | 1 | $5-15 |
| 5V 2A Power Supply | 1 | $5-10 |
| Jumper wires, breadboard | - | $5-10 |
| **Total** | | **~$30-60** |

## Quick Start

### 1. Install PlatformIO
```bash
# VS Code Extension: PlatformIO IDE
# Or CLI:
pip install platformio
```

### 2. Configure WiFi
Edit `src/main.cpp`:
```cpp
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
```

### 3. Wire Hardware
See [WIRING.md](WIRING.md) for detailed connections.

### 4. Build & Upload
```bash
# Via PlatformIO CLI
pio run -t upload

# Or in VS Code: PlatformIO → Upload
```

### 5. Access Dashboard
1. Open Serial Monitor (115200 baud)
2. Note IP address (e.g., `192.168.1.105`)
3. Open browser: `http://192.168.1.105`

## Dashboard Features

### Live Sensor Cards
- **Soil Moisture** - Progress bar with threshold markers
- **Temperature** - With high-temp alert
- **Humidity** - With high-humidity alert
- **Water Motor** - Real-time status + runtime counter

### Settings Panel
- Soil moisture threshold (start watering)
- Soil moisture max (stop watering)
- Irrigation duration
- Check interval
- Auto/Manual mode toggle
- Alert thresholds

### Irrigation History
- Timestamp, duration, soil moisture before, trigger type
- Auto-refreshes every 30 seconds

## API Endpoints

| Endpoint | Method | Description |
|----------|--------|-------------|
| `/` | GET | Web dashboard |
| `/api/data` | GET | Current sensor readings (JSON) |
| `/api/settings` | GET/POST | Get/update settings |
| `/api/control` | POST | Motor control actions |
| `/api/history` | GET | Irrigation history |
| `/ws` | WS | Real-time WebSocket |

## Configuration

All settings adjustable via web UI or `src/main.cpp`:

```cpp
struct Settings {
  int soilMoistureThreshold = 40;   // Start irrigation below this %
  int soilMoistureMax = 80;         // Stop irrigation above this %
  int irrigationDuration = 30;      // Motor run time (seconds)
  int checkInterval = 300000;       // Auto-check interval (ms)
  bool autoMode = true;             // Enable auto irrigation
  float tempThreshold = 35.0;       // High temp alert (°C)
  int humidityThreshold = 80;       // High humidity alert (%)
};
```

## Auto Irrigation Logic

```
Every 5 minutes (configurable):
  1. Read soil moisture
  2. If moisture < 40% AND water available AND not recently watered:
       → Start motor for 30s
  3. If moisture > 80% OR water low:
       → Stop motor immediately
  4. Motor auto-stops after 30s (configurable)
```

## Troubleshooting

| Problem | Solution |
|---------|----------|
| "WiFi connection failed" | Check SSID/password, ESP32 creates AP "SmartIrrigation" / "farm1234" |
| Soil moisture stuck at 0/100 | Calibrate `map()` in `readSensors()` - see WIRING.md |
| Motor doesn't start | Check relay LED, 5V supply, flyback diode |
| DHT11 shows NaN | Add 4.7kΩ pull-up on DATA pin, try 5V VCC |
| WebSocket keeps disconnecting | Increase `STATUS_BROADCAST_INTERVAL`, check WiFi signal |

## Extending

### Add More Sensors
```cpp
// Use ADC1_CH0-CH7 (GPIO32-39) for more soil sensors
// Use ADC multiplexer (CD74HC4067) for 16 channels
```

### Add MQTT/Home Assistant
```cpp
#include <PubSubClient.h>
// Publish sensor data to MQTT topics
// Subscribe to control topics
```

### Solar + Battery
- Add TP4056 charging module
- 18650 battery + solar panel
- Deep sleep between readings

### OTA Updates
```cpp
#include <ArduinoOTA.h>
// Enable wireless firmware updates
```

## License

MIT License - Free for personal and commercial use.

## Support

For issues, check:
1. Serial Monitor output (115200 baud)
2. WIRING.md for connection verification
3. PlatformIO build logs for compile errors