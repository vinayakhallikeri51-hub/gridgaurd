#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_ADS1X15.h>
#include <math.h>

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Adafruit_ADS1115 ads;

// ---- PIN & CHANNEL MAPPING (FIXED: A1=L1, A2=L2, A3=L3) ----
const uint8_t relayPins[3] = {25, 26, 27}; // L1: 5W, L2: 10W, L3: 20W
const uint8_t acsCh[3]     = {1,  2,  3};  // L1->A1, L2->A2, L3->A3
const uint8_t POT_CH       = 0;            // Solar Pot -> A0 (0 - 45 W)

#define RELAY_ON  HIGH
#define RELAY_OFF LOW

// ---- THRESHOLDS & CALIBRATION ----
const float ON_THRESH[3] = {5.0f, 15.0f, 35.0f}; // Cumulative: 5W, 15W, 35W
const float CAL_SCALE[3] = {1.00f, 1.43f, 2.00f}; // L1: 5W, L2: 10W, L3: 20W
const float SENSITIVITY  = 0.185f;
const float LINE_VOLTAGE = 230.0f;
const float FREQ_HZ      = 50.0f;

float noiseFloorV[3] = {0, 0, 0};
float curr[3]        = {0, 0, 0};
float watts[3]       = {0, 0, 0};
bool  loadOn[3]      = {false, false, false};

uint8_t page = 0;
unsigned long lastPageMs = 0;

// 50 Hz Lock-In Fit (rejects broadband noise for accurate 5W / 10W / 20W sensing)
float measure50HzVrms(uint8_t ch) {
  const unsigned long winUs = 100000UL; // 100 ms = 5 AC cycles
  double sumV = 0, sumCos = 0, sumSin = 0;
  double sumCos2 = 0, sumSin2 = 0, sumCosSin = 0;
  double sumVCos = 0, sumVSin = 0;
  int n = 0;

  unsigned long t0 = micros();
  while (micros() - t0 < winUs) {
    float t = (micros() - t0) * 1e-6f;
    float v = ads.computeVolts(ads.readADC_SingleEnded(ch));
    double w = 2.0 * M_PI * FREQ_HZ * t;
    double c = cos(w), s = sin(w);
    sumV += v; sumCos += c; sumSin += s;
    sumCos2 += c * c; sumSin2 += s * s; sumCosSin += c * s;
    sumVCos += v * c; sumVSin += v * s;
    n++;
  }
  if (n < 10) return 0.0f;

  double meanV = sumV / n;
  double b1 = sumVCos - meanV * sumCos;
  double b2 = sumVSin - meanV * sumSin;
  double a11 = sumCos2 - (sumCos * sumCos) / n;
  double a22 = sumSin2 - (sumSin * sumSin) / n;
  double a12 = sumCosSin - (sumCos * sumSin) / n;
  double det = a11 * a22 - a12 * a12;
  if (fabs(det) < 1e-9) return 0.0f;

  double A = (b1 * a22 - b2 * a12) / det;
  double B = (a11 * b2 - a12 * b1) / det;
  return (float)sqrt((A * A + B * B) * 0.5);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(400000);

  for (int i = 0; i < 3; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], RELAY_OFF);
  }

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.setRotation(2);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(10, 26);
  display.println("Calibrating...");
  display.display();

  ads.begin(0x48);
  ads.setGain(GAIN_ONE);
  ads.setDataRate(RATE_ADS1115_860SPS);

  delay(400);
  // Auto-calibrate idle noise floor for all 3 sensors while relays are OFF
  for (int i = 0; i < 3; i++) {
    float sumN = 0;
    for (int k = 0; k < 5; k++) sumN += measure50HzVrms(acsCh[i]);
    noiseFloorV[i] = (sumN / 5.0f) * 1.15f;
  }
  lastPageMs = millis();
}

void loop() {
  // 1. Read Solar Potentiometer on A0 (0.0 - 3.3V -> 0 - 45W)
  float potV = ads.computeVolts(ads.readADC_SingleEnded(POT_CH));
  float solarW = constrain((potV / 3.3f) * 45.0f, 0.0f, 45.0f);

  // 2. Switch Relays Based on Solar Power
  for (int i = 0; i < 3; i++) {
    loadOn[i] = (solarW >= ON_THRESH[i]);
    digitalWrite(relayPins[i], loadOn[i] ? RELAY_ON : RELAY_OFF);
  }

  // 3. Measure Current & Power for Active Loads
  for (int i = 0; i < 3; i++) {
    if (!loadOn[i]) {
      curr[i]  = 0.0f;
      watts[i] = 0.0f;
    } else {
      float v50 = measure50HzVrms(acsCh[i]);
      float netV = (v50 > noiseFloorV[i])
                   ? sqrt(v50 * v50 - noiseFloorV[i] * noiseFloorV[i])
                   : 0.0f;
      float iA = (netV / SENSITIVITY) * CAL_SCALE[i];
      if (iA < 0.005f) iA = 0.0f;
      curr[i]  = iA;
      watts[i] = iA * LINE_VOLTAGE;
    }
  }

  // 4. Cycle Displayed Load Every 2.5 Seconds
  if (millis() - lastPageMs >= 2500UL) {
    lastPageMs = millis();
    page = (page + 1) % 3;
  }

  // 5. Render Clean Rotating OLED
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("SOLAR POWER: ");
  display.print(solarW, 1);
  display.println(" W");
  display.drawFastHLine(0, 11, 128, SSD1306_WHITE);

  display.setCursor(0, 16);
  display.print("LOAD ");
  display.print(page + 1);
  display.print(": ");
  display.println(loadOn[page] ? "ON" : "OFF");

  if (loadOn[page]) {
    display.setCursor(0, 30);
    display.print("VOLT : ");
    display.print(LINE_VOLTAGE, 0);
    display.println(" V");

    display.setCursor(0, 42);
    display.print("CURR : ");
    display.print(curr[page], 3);
    display.println(" A");

    display.setCursor(0, 54);
    display.print("POWER: ");
    display.print(watts[page], 1);
    display.println(" W");
  }
  display.display();

  // Serial Monitor Debug
  Serial.printf("Solar: %.1fW | L1: %.1fW | L2: %.1fW | L3: %.1fW\n",
                solarW, watts[0], watts[1], watts[2]);
}