#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <PubSubClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_ADS1X15.h>
#include <PZEM004Tv30.h>

// ===================== Configuration =====================
#define DEMO_MODE true

const char* WIFI_SSID     = "GridGuard_WiFi";
const char* WIFI_PASS     = "gridguard123";
const char* MQTT_BROKER   = "broker.hivemq.com";
const uint16_t MQTT_PORT  = 1883;
const char* MQTT_TOPIC    = "gridguard/telemetry";

// Pin Definitions
#define PZEM_RX_PIN       16
#define PZEM_TX_PIN       17
#define I2C_SDA_PIN       21
#define I2C_SCL_PIN       22
#define RELAY_CH1_PIN     25  // Protected load
#define RELAY_CH2_PIN     26  // Medium priority load
#define RELAY_CH3_PIN     27  // Heavy / idle load
#define OVERRIDE_BTN_PIN  33  // INPUT_PULLUP manual override

// I2C Addresses
#define ADS1115_ADDR      0x48
#define OLED_ADDR         0x3C
#define SCREEN_WIDTH      128
#define SCREEN_HEIGHT     64

// Thresholds & Timings
const float P_LIMIT_W            = 1200.0f;
const float RESTORE_HYSTERESIS   = 0.80f;   // P_total < 0.80 * P_limit
const unsigned long RESTORE_HOLD_MS = 5000UL;
const float SOLAR_LOW_V          = 11.2f;
const float PHANTOM_MIN_W        = 5.0f;
const float PHANTOM_MAX_W        = 25.0f;
const unsigned long PHANTOM_HOLD_MS = DEMO_MODE ? 15000UL : 900000UL; // 15s demo / 15m prod
const unsigned long RMS_WINDOW_MS   = 40UL;   // 40 ms RMS sampling window
const unsigned long SHED_TARGET_MS  = 250UL;  // <250 ms shedding target
const unsigned long OLED_INTERVAL_MS = 500UL;
const unsigned long MQTT_INTERVAL_MS = 2000UL;
const unsigned long DEBOUNCE_MS      = 50UL;

// ===================== Hardware Objects =====================
PZEM004Tv30 pzem(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);
Adafruit_ADS1115 ads;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
WebServer server(80);

// ===================== System State =====================
enum SystemMode {
  MODE_NORMAL,
  MODE_SOLAR_SHED,
  MODE_RESTORE_HOLD,
  MODE_PHANTOM_CUT,
  MODE_OVERRIDE
};

SystemMode currentMode = MODE_NORMAL;
bool ch1On = true;
bool ch2On = true;
bool ch3On = true;
bool manualOverride = false;

float gridVoltageV = 230.0f;
float totalPowerW  = 0.0f;
float solarVoltageV = 12.6f;
float chPowerW[3]  = {0.0f, 0.0f, 0.0f};
float savedWh      = 0.0f;
float savedInr     = 0.0f;
unsigned long lastTripMs = 0;

// RMS accumulation variables (40 ms window)
unsigned long rmsStartMs = 0;
double sumSq[3] = {0.0, 0.0, 0.0};
uint32_t sampleCount = 0;

// Non-blocking timers
unsigned long lastPzemMs      = 0;
unsigned long lastOledMs      = 0;
unsigned long lastMqttMs      = 0;
unsigned long lastEnergyMs    = 0;
unsigned long restoreStartMs  = 0;
unsigned long phantomStartMs  = 0;
unsigned long overloadStartMs = 0;
bool restoreTimerActive = false;
bool phantomTimerActive = false;

// Button debounce
bool lastBtnState = HIGH;
bool stableBtnState = HIGH;
unsigned long lastBtnChangeMs = 0;

// ===================== Helpers =====================
const char* modeToString(SystemMode m) {
  switch (m) {
    case MODE_NORMAL:       return "NORMAL";
    case MODE_SOLAR_SHED:   return "SOLAR_SHED";
    case MODE_RESTORE_HOLD: return "RESTORE_HOLD";
    case MODE_PHANTOM_CUT:  return "PHANTOM_CUT";
    case MODE_OVERRIDE:     return "OVERRIDE";
    default:                return "UNKNOWN";
  }
}

void applyRelays() {
  digitalWrite(RELAY_CH1_PIN, ch1On ? HIGH : LOW);
  digitalWrite(RELAY_CH2_PIN, ch2On ? HIGH : LOW);
  digitalWrite(RELAY_CH3_PIN, ch3On ? HIGH : LOW);
}

void sampleAdsRms(unsigned long now) {
  if (sampleCount == 0) {
    rmsStartMs = now;
  }

  for (int ch = 0; ch < 3; ch++) {
    int16_t raw = ads.readADC_SingleEnded(ch);
    float volts = ads.computeVolts(raw) - 1.65f;
    sumSq[ch] += (double)(volts * volts);
  }
  sampleCount++;

  if (now - rmsStartMs >= RMS_WINDOW_MS) {
    float vRef = (gridVoltageV > 100.0f) ? gridVoltageV : 230.0f;
    const float ctScale = 20.0f; // 20A/1V CT calibration
    for (int ch = 0; ch < 3; ch++) {
      float vRms = sqrt((float)(sumSq[ch] / sampleCount));
      float iRms = vRms * ctScale;
      chPowerW[ch] = iRms * vRef;
      sumSq[ch] = 0.0;
    }
    int16_t rawSolar = ads.readADC_SingleEnded(3);
    solarVoltageV = ads.computeVolts(rawSolar) * 5.0f; // Voltage divider x5
    sampleCount = 0;
  }
}

void readPzem(unsigned long now) {
  if (now - lastPzemMs < 200UL) return;
  lastPzemMs = now;

  float v = pzem.voltage();
  float p = pzem.power();
  if (!isnan(v)) gridVoltageV = v;
  if (!isnan(p)) totalPowerW = p;
}

void handleButton(unsigned long now) {
  bool reading = digitalRead(OVERRIDE_BTN_PIN);
  if (reading != lastBtnState) {
    lastBtnChangeMs = now;
    lastBtnState = reading;
  }
  if ((now - lastBtnChangeMs) > DEBOUNCE_MS) {
    if (reading != stableBtnState) {
      stableBtnState = reading;
      if (stableBtnState == LOW) {
        manualOverride = !manualOverride;
        if (manualOverride) {
          ch1On = true;
          ch2On = true;
          ch3On = true;
          currentMode = MODE_OVERRIDE;
          applyRelays();
        } else {
          currentMode = MODE_NORMAL;
        }
      }
    }
  }
}

void runControlLogic(unsigned long now) {
  if (manualOverride) {
    currentMode = MODE_OVERRIDE;
    return;
  }

  // 3-tier load shedding (<250 ms target)
  bool overload = (totalPowerW > P_LIMIT_W);
  bool solarLow = (solarVoltageV < SOLAR_LOW_V);

  if (overload || solarLow) {
    restoreTimerActive = false;
    if (overloadStartMs == 0) overloadStartMs = now;

    if (ch3On) {
      // Tier 1: Shed heavy/idle Ch3 first; Ch1 stays protected
      ch3On = false;
      applyRelays();
      lastTripMs = now - overloadStartMs;
      if (lastTripMs == 0) lastTripMs = 1;
      currentMode = MODE_SOLAR_SHED;
    } else if (overload && ch2On && (now - overloadStartMs >= 120UL)) {
      // Tier 2: Shed medium Ch2 if still overloaded
      ch2On = false;
      applyRelays();
      lastTripMs = now - overloadStartMs;
      currentMode = MODE_SOLAR_SHED;
    }
    // Tier 3: Ch1 remains protected ON
    return;
  } else {
    overloadStartMs = 0;
  }

  // 20% hysteresis restore: P_total < 0.80 * P_limit for 5 s
  if (!ch2On || !ch3On) {
    if (!solarLow && totalPowerW < (RESTORE_HYSTERESIS * P_LIMIT_W)) {
      if (!restoreTimerActive) {
        restoreTimerActive = true;
        restoreStartMs = now;
        currentMode = MODE_RESTORE_HOLD;
      } else if (now - restoreStartMs >= RESTORE_HOLD_MS) {
        ch2On = true;
        ch3On = true;
        applyRelays();
        restoreTimerActive = false;
        currentMode = MODE_NORMAL;
      }
    } else {
      restoreTimerActive = false;
    }
    return;
  }

  // Phantom load cutoff (5-25 W for 15 s demo / 15 m prod)
  if (ch3On && chPowerW[2] >= PHANTOM_MIN_W && chPowerW[2] <= PHANTOM_MAX_W) {
    if (!phantomTimerActive) {
      phantomTimerActive = true;
      phantomStartMs = now;
    } else if (now - phantomStartMs >= PHANTOM_HOLD_MS) {
      ch3On = false;
      applyRelays();
      phantomTimerActive = false;
      currentMode = MODE_PHANTOM_CUT;
    }
  } else {
    phantomTimerActive = false;
    if (currentMode != MODE_PHANTOM_CUT) {
      currentMode = MODE_NORMAL;
    }
  }
}

void updateSavings(unsigned long now) {
  if (lastEnergyMs == 0) {
    lastEnergyMs = now;
    return;
  }
  unsigned long dtMs = now - lastEnergyMs;
  if (dtMs < 1000UL) return;
  lastEnergyMs = now;

  float shedPowerW = 0.0f;
  if (!ch3On) shedPowerW += 180.0f;
  if (!ch2On) shedPowerW += 120.0f;
  if (shedPowerW > 0.0f) {
    float deltaWh = shedPowerW * ((float)dtMs / 3600000.0f);
    savedWh += deltaWh;
    savedInr = (savedWh / 1000.0f) * 8.0f; // Rs 8.00 / kWh tariff
  }
}

void updateOled(unsigned long now) {
  if (now - lastOledMs < OLED_INTERVAL_MS) return;
  lastOledMs = now;

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.printf("GridGuard [%s]\n", modeToString(currentMode));
  display.printf("V:%.1fV P:%.0fW\n", gridVoltageV, totalPowerW);
  display.printf("Solar:%.2fV\n", solarVoltageV);
  display.printf("CH1:%d CH2:%d CH3:%d\n", ch1On, ch2On, ch3On);
  display.printf("Saved:%.2fWh Rs%.2f\n", savedWh, savedInr);
  display.display();
}

String buildStatusJson() {
  String json = "{";
  json += "\"mode\":\"" + String(modeToString(currentMode)) + "\",";
  json += "\"voltage_v\":" + String(gridVoltageV, 1) + ",";
  json += "\"total_w\":" + String(totalPowerW, 1) + ",";
  json += "\"solar_v\":" + String(solarVoltageV, 2) + ",";
  json += "\"ch1_on\":" + String(ch1On ? "true" : "false") + ",";
  json += "\"ch1_w\":" + String(chPowerW[0], 1) + ",";
  json += "\"ch2_on\":" + String(ch2On ? "true" : "false") + ",";
  json += "\"ch2_w\":" + String(chPowerW[1], 1) + ",";
  json += "\"ch3_on\":" + String(ch3On ? "true" : "false") + ",";
  json += "\"ch3_w\":" + String(chPowerW[2], 1) + ",";
  json += "\"trip_ms\":" + String(lastTripMs) + ",";
  json += "\"saved_wh\":" + String(savedWh, 2) + ",";
  json += "\"saved_inr\":" + String(savedInr, 2);
  json += "}";
  return json;
}

void handleApiStatus() {
  server.send(200, "application/json", buildStatusJson());
}

void publishMqtt(unsigned long now) {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!mqtt.connected()) {
    mqtt.connect("GridGuard_ESP32");
  }
  mqtt.loop();
  if (now - lastMqttMs >= MQTT_INTERVAL_MS && mqtt.connected()) {
    lastMqttMs = now;
    String payload = buildStatusJson();
    mqtt.publish(MQTT_TOPIC, payload.c_str());
  }
}

// ===================== Setup & Loop =====================
void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, PZEM_RX_PIN, PZEM_TX_PIN);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  pinMode(RELAY_CH1_PIN, OUTPUT);
  pinMode(RELAY_CH2_PIN, OUTPUT);
  pinMode(RELAY_CH3_PIN, OUTPUT);
  pinMode(OVERRIDE_BTN_PIN, INPUT_PULLUP);
  applyRelays();

  ads.begin(ADS1115_ADDR);
  display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  display.clearDisplay();
  display.display();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);

  server.on("/api/status", HTTP_GET, handleApiStatus);
  server.begin();
}

void loop() {
  unsigned long now = millis();
  handleButton(now);
  sampleAdsRms(now);
  readPzem(now);
  runControlLogic(now);
  updateSavings(now);
  updateOled(now);
  publishMqtt(now);
  server.handleClient();
}
