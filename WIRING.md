# Smart Irrigation System - Wiring Guide

## Components Required
- ESP32 DevKit V1 (or similar)
- Capacitive Soil Moisture Sensor v1.2/v2.0
- DHT11 Temperature & Humidity Sensor
- 2x IR Obstacle/Proximity Sensors (for water level detection)
- 5V Relay Module (1-channel or 2-channel)
- 5V DC Water Pump/Motor
- 5V Power Supply (for motor and relay)
- Jumper wires
- Breadboard or PCB

## Pin Connections

### ESP32 Pinout
```
                    ESP32 DevKit V1
                   ┌───────────────┐
              3V3 ─┤1            38┤─ GND
              EN ─┤2            37┤─ NC
              VP ─┤3            36┤─ VP (ADC1_CH0) - Soil Moisture (alt)
              VN ─┤4            35┤─ VN (ADC1_CH3)
         IR1 GPIO19─┤5            34┤─ GPIO34 (ADC1_CH6) - Soil Moisture ✓
         IR2 GPIO21─┤6            33┤─ GPIO33 (ADC1_CH5)
              D32 ─┤7            25┤─ GPIO25
              D33 ─┤8            26┤─ GPIO26
        Relay GPIO5─┤9            27┤─ GPIO27
         DHT11 GPIO4─┤10           14┤─ GPIO14
        Motor GPIO18─┤11           12┤─ GPIO12
              D27 ─┤12           13┤─ GPIO13
              D14 ─┤13           15┤─ GPIO15
              D12 ─┤14            2┤─ GPIO2 (Built-in LED) ✓
              GND ─┤15            4┤─ GPIO4 (DHT11) ✓
              VIN ─┤16            0┤─ GPIO0 (Boot)
                   └───────────────┘
```

### Detailed Wiring

#### 1. Soil Moisture Sensor (Capacitive v1.2/v2.0)
| Sensor Pin | ESP32 Pin | Notes |
|------------|-----------|-------|
| VCC | 3V3 | 3.3V (NOT 5V!) |
| GND | GND | |
| AOUT | GPIO34 (ADC1_CH6) | Input only pin, perfect for ADC |

> **Important**: Capacitive sensors output 0-3V. GPIO34 is input-only and supports ADC1.

#### 2. DHT11 Temperature & Humidity
| Sensor Pin | ESP32 Pin | Notes |
|------------|-----------|-------|
| VCC | 3V3 | Or 5V (DHT11 supports both) |
| GND | GND | |
| DATA | GPIO4 | Add 4.7kΩ pull-up resistor to 3V3 |

#### 3. IR Obstacle Sensors (x2) - Water Level Detection
| Sensor Pin | ESP32 Pin | Notes |
|------------|-----------|-------|
| VCC | 3V3 | |
| GND | GND | |
| OUT1 | GPIO19 | IR Sensor 1 (e.g., water tank level) |
| OUT2 | GPIO21 | IR Sensor 2 (e.g., reservoir level) |

> **Note**: Most IR modules output LOW when object detected. Code uses `INPUT_PULLUP` and inverts.

#### 4. Relay Module (Active LOW)
| Relay Pin | ESP32 Pin | Notes |
|-----------|-----------|-------|
| VCC | 5V (VIN) or 3V3 | Use 5V from VIN for reliable switching |
| GND | GND | Common ground essential |
| IN | GPIO5 | Active LOW - LOW = ON |

#### 5. 5V DC Water Motor
```
                    ┌─────────────┐
    5V Power Supply ┤+         -├─┐
                    └─────────────┘ │
                                    │
                              ┌─────┴─────┐
                              │   Motor   │
                              │  (5V DC)  │
                              └─────┬─────┘
                                    │
                              ┌─────┴─────┐
                    Relay NO ┤           ├─ Motor (+)
                              │   Relay   │
                    Relay COM ┤           ├─ 5V Supply (+)
                              └───────────┘
```

**Relay Connections:**
- **COM (Common)** → 5V Power Supply (+)
- **NO (Normally Open)** → Motor (+)
- **Motor (-)** → 5V Power Supply (-) / GND

> **Safety**: Use a flyback diode (1N4007) across motor terminals to protect relay from back EMF.

#### 6. Power Supply Requirements
| Component | Voltage | Current | Notes |
|-----------|---------|---------|-------|
| ESP32 | 3.3V | ~500mA peak | Via USB or 3.3V regulator |
| Relay | 5V | ~70mA per channel | From VIN (5V) |
| Water Motor | 5V | 1-2A typical | **Separate 5V supply recommended** |
| Sensors | 3.3V | <50mA total | From ESP32 3V3 pin |

> **Best Practice**: Use separate 5V supply for motor/relay. Common GND only.

## Schematic Diagram

```
                              ┌─────────────────────────────────────┐
                              │            5V Power Supply          │
                              │         (2A+ for motor)             │
                              └──────────────┬──────────────────────┘
                                             │
                    ┌────────────────────────┼────────────────────────┐
                    │                        │                        │
                    ▼                        ▼                        ▼
             ┌─────────────┐          ┌─────────────┐          ┌─────────────┐
             │   Relay     │          │   Motor     │          │   ESP32     │
             │  Module     │          │  (5V DC)    │          │  (3.3V)     │
             └──────┬──────┘          └──────┬──────┘          └──────┬──────┘
                    │                        │                        │
            ┌───────┴───────┐                │                        │
            │ NO ───────────┼────────────────┘                        │
            │ COM ──────────┼────── 5V Supply (+)                     │
            │ IN ───────────┼────── GPIO5                             │
            │ VCC ──────────┼────── VIN (5V)                          │
            │ GND ──────────┼────── GND                               │
            └───────────────┘                                         │
                                                                     │
    ┌────────────────────────────────────────────────────────────────┤
    │                         ESP32 GPIO                               │
    │  ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐       │
    │  │ GPIO34 │ │ GPIO4  │ │ GPIO19 │ │ GPIO21 │ │ GPIO5  │       │
    │  │(ADC)   │ │(DHT11) │ │ (IR1)  │ │ (IR2)  │ │(Relay) │       │
    │  └────┬───┘ └────┬───┘ └────┬───┘ └────┬───┘ └────┬───┘       │
    │       │          │          │          │          │            │
    ▼       ▼          ▼          ▼          ▼          ▼            │
┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐ ┌──────┐                     │
│Soil  │ │ DHT11│ │ IR 1 │ │ IR 2 │ │Relay │                     │
│Moist │ │ Temp │ │Water │ │Water │ │ Mod  │                     │
│Sensor│ │ Humid│ │Level │ │Level │ │      │                     │
└──────┘ └──────┘ └──────┘ └──────┘ └──────┘                     │
    │       │       │       │       │                             │
    └───────┴───────┴───────┴───────┴──── GND (Common)            │
                              │
                              ▼
                      ┌─────────────┐
                      │  3.3V Reg   │
                      │  (on ESP32) │
                      └─────────────┘
```

## Sensor Calibration

### Soil Moisture Sensor
The capacitive sensor typically reads:
- **Dry soil (air)**: ~3000-4095 (raw ADC)
- **Wet soil (water)**: ~1000-2000 (raw ADC)

Adjust in code:
```cpp
// In readSensors():
int rawMoisture = analogRead(SOIL_MOISTURE_PIN);
// Calibrate these values for YOUR sensor:
sensorData.soilMoisture = map(rawMoisture, 4095, 1200, 0, 100);
```

**Calibration Steps:**
1. Place sensor in air → note raw value (dry)
2. Place sensor in water → note raw value (wet)
3. Update `map()` parameters accordingly

### IR Sensors
- Adjust potentiometer on module for detection distance
- Typical range: 2-30cm
- Test: Serial monitor shows `IR1: 1` when water detected

## Web Dashboard Access

1. Upload code to ESP32
2. Open Serial Monitor (115200 baud)
3. Note IP address (e.g., `192.168.1.100`)
4. Open browser: `http://<IP_ADDRESS>`
5. Configure WiFi credentials in `main.cpp`:
```cpp
const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";
```

## Features

### Auto Irrigation Logic
1. Checks soil moisture every 5 minutes (configurable)
2. If moisture < threshold (default 40%) AND water available → starts motor
3. Runs motor for configured duration (default 30s)
4. Stops if moisture > max threshold (80%) OR water level low
5. Prevents over-watering with minimum interval between cycles

### Manual Control
- Web dashboard: Start/Stop motor buttons
- Auto/Manual mode toggle
- Real-time sensor readings via WebSocket

### Alerts
- High temperature (>35°C)
- High humidity (>80%)
- Low water level (IR sensors)
- Motor auto-stop notifications

### Data History
- Irrigation events logged with timestamp
- Duration, soil moisture before, trigger type
- Accessible via `/api/history` endpoint

## Troubleshooting

| Issue | Solution |
|-------|----------|
| WiFi won't connect | Check credentials, try AP mode (creates "SmartIrrigation" hotspot) |
| Soil moisture reads 0% or 100% | Calibrate `map()` values, check wiring on GPIO34 |
| Motor doesn't run | Check relay LED, verify 5V supply, check flyback diode |
| DHT11 reads NaN | Check pull-up resistor, wiring, try 5V VCC |
| IR sensors always HIGH/LOW | Adjust potentiometer, check `INPUT_PULLUP` logic |
| WebSocket disconnects | Check WiFi signal, increase `STATUS_BROADCAST_INTERVAL` |

## Safety Notes
- **Always use flyback diode** on motor
- **Separate power supplies** for logic and motor
- **Waterproof connections** near soil/water
- **GFCI protection** for outdoor use
- **Fuse** on 5V motor supply (2A slow-blow)

## Extending the System
- Add multiple soil sensors (use ADC1_CH0-CH7 via multiplexer)
- Add flow meter for water usage tracking
- Integrate with Home Assistant / MQTT
- Add solar panel + battery for remote deployment
- Add OTA updates via web interface