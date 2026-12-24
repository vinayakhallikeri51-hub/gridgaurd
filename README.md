<div align="center">

# ⚡ GridGuard CX01

### Autonomous Smart Solar Microgrid & Fair Load Allocator

**Team EQUIVOLT — KLE Technological University**

**Runner-Up (2nd Place) out of 420+ teams at the CircuitX Finale** · **₹8,000 Cash Prize** · **ESP32** · **C++/Arduino** · **[MIT License](LICENSE)**

<br />

![GridGuard CX01 Prototype Banner](assets/hero_prototype.jpg)

*Smart, 100% offline solar microgrid power distribution with 50 Hz lock-in current sensing and Jain's Fairness scheduling.*

</div>

---

## 📋 Executive Summary

Conventional low-cost microgrid controllers suffer from broadband AC sensor noise on small loads and permanent starvation of lower-priority appliances during constrained solar generation. **GridGuard CX01** solves both problems on an offline ESP32 platform with strict physical isolation.

| Challenge | Conventional Approach | GridGuard CX01 Solution | Key Metric / Result |
| :--- | :--- | :--- | :--- |
| **Low-Wattage AC Noise** | Naive RMS / peak sampling drowned by ~6 mV broadband noise on ACS712-5A (a 5 W LED draws ~22 mA / ~4.1 mV) | **50 Hz DFT Lock-In Sensing** (least-squares sine/cosine extraction over 100 ms / 5 AC cycles) | Accurately resolves ~5.0 W, ~10.0 W, and ~20.0 W ON; clean 0.0 W OFF |
| **Fixed-Priority Starvation** | Static priority sheds lower-priority loads indefinitely during constrained generation | **FAIR Mode Time-Slicing** alternating P2 & P3 with `MIN_SERVICE_MS = 5000 ms` | **Jain's Fairness J ≈ 1.00** (vs. **FIXED J = 0.50**) |
| **High-Voltage Safety** | Shared breadboard wiring mixing mains AC and logic signals | **3-Zone Physical Isolation** (Logic, Power Distribution, Relay/Sensor/Load) | Strict Live-wire switching + 5 A inline fuse |
| **Control Reliability** | Cloud-dependent scheduling vulnerable to latency and dropouts | **100% Offline Deterministic Control** executed locally on ESP32 | Deterministic local switching with zero cloud dependency |

---

## 🏗️ System Architecture

```mermaid
flowchart TB
    subgraph Z1["Zone 1 — Low-Voltage Control & Sensing"]
        ESP["ESP32 DevKit\n(30-pin expansion shield)"]
        ADS["ADS1115 16-bit ADC\nI2C 0x48 | GAIN_ONE | 860 SPS"]
        OLED["0.96-inch SSD1306 OLED\nI2C 0x3C | setRotation(2)"]
        POT["Solar Simulator Pot\nADS1115 A0 (0–3.3 V -> 0–50 W)"]
        BTN["Mode Pushbutton\nGPIO 33 | INPUT_PULLUP\nFALLING ISR | 250 ms debounce"]
        ESP -- "I2C SDA GPIO 21 / SCL GPIO 22 @ 400 kHz" --> ADS
        ESP -- "I2C SDA GPIO 21 / SCL GPIO 22 @ 400 kHz" --> OLED
        POT --> ADS
        BTN --> ESP
    end

    subgraph Z2["Zone 2 — Isolated Power Distribution"]
        AC["230 V AC Mains Input\n3-Wire (L / N / E)"]
        FUSE["5 A Inline Fuse\n(Live Bus)"]
        PERF["Isolated Perfboard\nDistribution Bus"]
        USB["Logic 5 V Supply\nvia ESP32 USB"]
        AC --> FUSE --> PERF
    end

    subgraph Z3["Zone 3 — Strict Live-Wire Switching & Loads"]
        RLY1["Relay 1 (GPIO 27)\nactive-HIGH: RELAY_ON=HIGH"]
        ACS1["ACS712-5A\n-> ADS1115 A3"]
        L1["Load 1 / P1 (Essential)\n20 W Mobile Charger SMPS"]

        RLY2["Relay 2 (GPIO 25)\nactive-HIGH: RELAY_ON=HIGH"]
        ACS2["ACS712-5A\n-> ADS1115 A1"]
        L2["Load 2 / P2 (Nonessential)\n5 W LED Bulb"]

        RLY3["Relay 3 (GPIO 26)\nactive-HIGH: RELAY_ON=HIGH"]
        ACS3["ACS712-5A\n-> ADS1115 A2"]
        L3["Load 3 / P3 (Nonessential)\n10 W LED Bulb"]

        PERF -- "T2 Live -> COM/NO" --> RLY1 --> ACS1 --> L1 -- "Neutral" --> AC
        PERF -- "T2 Live -> COM/NO" --> RLY2 --> ACS2 --> L2 -- "Neutral" --> AC
        PERF -- "T2 Live -> COM/NO" --> RLY3 --> ACS3 --> L3 -- "Neutral" --> AC
    end

    ESP -. "Control Signal" .-> RLY1
    ESP -. "Control Signal" .-> RLY2
    ESP -. "Control Signal" .-> RLY3
    ACS1 -. "Analog Sense" .-> ADS
    ACS2 -. "Analog Sense" .-> ADS
    ACS3 -. "Analog Sense" .-> ADS
    USB -. "5 V Logic Power" .-> ESP
```

---

## 🔌 Hardware Pinout & Calibration

| Channel / Component | Priority & Type | Relay / Digital Pin | Sensing Channel | Calibration / Configuration |
| :--- | :--- | :--- | :--- | :--- |
| **Solar Potentiometer** | Simulated Solar Input | — | `ADS1115 A0` | `0–3.3 V` mapped to `0–50 W` |
| **Load 1 (P1)** | Essential — 20 W Mobile Charger SMPS | `GPIO 27` (`RELAY_ON = HIGH`) | `ACS712-5A -> ADS1115 A3` | `CAL_SCALE = 2.00` |
| **Load 2 (P2)** | Nonessential — 5 W LED Bulb | `GPIO 25` (`RELAY_ON = HIGH`) | `ACS712-5A -> ADS1115 A1` | `CAL_SCALE = 1.00` |
| **Load 3 (P3)** | Nonessential — 10 W LED Bulb | `GPIO 26` (`RELAY_ON = HIGH`) | `ACS712-5A -> ADS1115 A2` | `CAL_SCALE = 1.43` |
| **Mode Pushbutton** | FAIR / FIXED Toggle | `GPIO 33` (`INPUT_PULLUP`) | — | `FALLING` ISR, `250 ms` debounce |
| **I2C Bus** | Shared ADS1115 (`0x48`) & OLED (`0x3C`) | `SDA GPIO 21` / `SCL GPIO 22` | — | `400 kHz` Fast Mode |

---

## 🔬 Core Engineering Innovations

### 1. 50 Hz Least-Squares Sine/Cosine Lock-In Sensing
At 230 V AC, a 5 W LED bulb draws only ~22 mA RMS, producing roughly ~4.1 mV on an ACS712-5A sensor—below the ~6 mV broadband noise floor. GridGuard CX01 resolves this signal deterministically using a **50 Hz DFT lock-in estimator**:
- **Sampling Window:** `100 ms` (5 complete 50 Hz AC cycles) at **860 SPS** on the ADS1115 (`GAIN_ONE`).
- **Signal Conditioning:** Per-window DC mean removal followed by least-squares sine/cosine projection at 50 Hz to reject out-of-band noise and harmonics.
- **Zero-Clamp Thresholding:** Boot-time noise floor captured and scaled by `×1.15` alongside an `IDLE_CUTOFF = 0.005 A` deadband.
- **Measured Readings:** Reliably reports **~20.0 W** (P1), **~5.0 W** (P2), and **~10.0 W** (P3) when **ON**, and a rock-steady **0.0 W** when **OFF**.

### 2. Clean Rotating OLED Interface
The 0.96-inch SSD1306 OLED (`0x3C`, `setRotation(2)`) provides an uncluttered, glanceable telemetry dashboard:
- **Top Status Bar:** Live **`SOLAR POWER W`** reading always visible.
- **Auto-Cycling Load View:** Rotates `LOAD 1 -> LOAD 2 -> LOAD 3` every **2.5 seconds**.
- **State-Aware Layout:** Displays **`VOLT 230V`**, **`CURR A`**, and **`POWER W`** only when a load is **ON**; cleanly displays **`OFF`** otherwise.

---

## 📊 Operating Bands & Fairness Logic

| Solar Generation Band | Load Allocation | Behavior & Fairness |
| :--- | :--- | :--- |
| **`< 20 W`** | All OFF | Insufficient power for essential load; protects bus from brownout. |
| **`20 – 24.9 W`** | `P1` ON | Essential 20 W Mobile Charger SMPS powered continuously. |
| **`25 – 29.9 W`** | `P1 + P2` ON | Essential load plus 5 W LED bulb powered continuously. |
| **`30 – 34.9 W`** *(Constrained X-Factor Zone)* | `P1` ON; `P2` & `P3` managed | **FAIR Mode:** Alternates P2 & P3 every 5 s (`MIN_SERVICE_MS = 5000 ms`) for ~50% runtime each (**Jain's Fairness `J ≈ 1.00`**).<br>**FIXED Mode** (toggled via `GPIO 33`): Locks P2 at **100%** and P3 at **0%** (**`J = 0.50`**). |
| **`≥ 35 W`** | All 3 Loads ON | Enables `P1 + P2 + P3` after a **2 s stability window** to prevent relay chatter. |

---

## 📸 Hardware Gallery

| Zone 1 — Control & Sensing | Zone 2 — Isolated Power Bus |
| :---: | :---: |
| ![Zone 1 Control and Sensing](assets/zone1.jpg) | ![Zone 2 Isolated Power Bus](assets/zone2.jpg) |
| *ESP32 expansion shield, ADS1115, OLED & mode button* | *3-wire 230 V AC distribution with 5 A inline fuse* |
| **Rotating OLED Demo** | **CircuitX Finale Podium** |
| ![OLED Live Demo](assets/oled_demo.jpg) | ![Team EQUIVOLT Podium](assets/team_podium.jpg) |
| *Clean live solar power & rotating load telemetry* | *Team EQUIVOLT — Runner-Up (2nd Place / 420+ teams)* |

---

## 🚀 Quick Start / Flashing Guide

### Required Libraries
Install via Arduino Library Manager:
- `Adafruit_ADS1X15`
- `Adafruit_GFX`
- `Adafruit_SSD1306`

### Board Configuration
- **Board:** `ESP32 Dev Module`
- **Upload Speed:** `115200` / `921600` (default)
- **Firmware Path:** `firmware/gridguard_esp32/gridguard_esp32.ino`

### 30-Second Live Demo Checklist
1. Verify Zone 2 mains input has the **5 A inline fuse** intact on the Live bus and all relays are wired strictly on the Live wire (`T2 Live -> COM/NO -> ACS712-5A -> Load -> Neutral`).
2. Power the ESP32 via USB (logic 5 V) and confirm boot-time noise floor calibration completes with all loads reading **`0.0 W`** / **`OFF`**.
3. Sweep the solar potentiometer (`ADS1115 A0`) from `0 W` through `<20 W`, `20–24.9 W`, `25–29.9 W`, `30–34.9 W`, and `≥35 W`.
4. Hold at **`30–34.9 W` (X-Factor Zone)** to observe **FAIR mode** alternating `P2` and `P3` every **5 s** (`J ≈ 1.00`).
5. Press the **Mode Pushbutton (`GPIO 33`)** to toggle **FIXED mode** and confirm `P2` locks ON (100%) while `P3` stays OFF (0%) (`J = 0.50`).

---

## 🗺️ Future Roadmap

- [ ] **Web Serial / MQTT Cloud Dashboard** for remote telemetry and historical energy logging
- [ ] **Remote Priority Reordering** allowing users to dynamically re-rank essential vs. nonessential loads
- [ ] **Virtual + Physical Solar Pot** hybrid input for scripted irradiance profile replay and testing
- [ ] **Enclosure & Safety Certification** for commercial residential/microgrid deployment

---

## 📁 Recommended Repository Structure

```text
gridgaurd/
├── firmware/
│   └── gridguard_esp32/    # ESP32 Arduino sketch & lock-in sensing logic
├── hardware/               # Wiring guides, schematics, and BOM notes
├── docs/                   # Post-hackathon reports & architecture documentation
├── assets/                 # Prototype photos & banner images
├── README.md               # Project documentation
└── LICENSE                 # MIT License
```

---

## 👥 Team EQUIVOLT — KLE Technological University

- **Vinayak M Hallikeri**
- **Sadashiv Subhedar**
- **Shreyas Khot**
- **Vishwanath Hiremath**

---

## 📄 License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.
