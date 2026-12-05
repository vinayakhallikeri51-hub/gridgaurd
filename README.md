# GridGuard

**CircuitX Theme CX01: Powering a Sustainable Future**  
**Team EQUIVOLT** — KLE Technological University  
*Members: Vinayak M Hallikeri, Sadashiv Subhedar, Shreyas Khot, Vishwanath Hiremath*

---

## Overview

GridGuard is an intelligent, low-cost energy management and automated load-shedding system built on the **ESP32** microcontroller. Designed for residential and small-commercial deployments, GridGuard reduces electricity waste by **15–20%**, responds to overload or fault conditions with **<250 ms offline shedding**, and achieves a total **Bill of Materials (BOM) of Rs 1,950**.

---

## Key Highlights

- **15–20% Energy Waste Reduction:** Eliminates idle standby ("phantom") consumption and prevents inefficient peak-load operation.
- **<250 ms Offline Shedding:** Local edge decision-making on the ESP32 ensures sub-250 ms load disconnection without relying on cloud or internet connectivity.
- **Rs 1,950 BOM:** Cost-optimized hardware design using widely available off-the-shelf components.
- **3-Tier Hysteresis + Phantom Cutoff Logic:** Multi-level threshold control with hysteresis bands prevents relay chatter while automatically cutting off phantom standby loads.

---

## Control Logic: 3-Tier Hysteresis & Phantom Cutoff

1. **Tier 1 (Normal Operation):** All connected loads remain active within safe operating thresholds.
2. **Tier 2 (Moderate Load / Warning):** Non-essential loads are prioritized for shedding when demand approaches upper thresholds, using hysteresis margins to avoid rapid switching.
3. **Tier 3 (Critical Overload / Offline Shedding):** High-priority protection triggers **<250 ms** offline load shedding to protect the grid and connected appliances.
4. **Phantom Cutoff Logic:** Detects sustained ultra-low standby power draw from idle devices and automatically isolates those circuits to eliminate phantom energy waste.

---

## ESP32 Pinout Architecture

GridGuard uses an **ESP32** development board as the central controller:
- **Analog / Sensor Inputs (ADC):** Voltage and current sensing modules for real-time power measurement.
- **Digital Outputs (GPIO):** Relay / solid-state switching channels for tiered load control and phantom cutoff.
- **Status & UI Pins (GPIO / I2C):** Local status indicators / display interface for offline monitoring.
- **Power & Ground:** Regulated 5V/3.3V supply rails with common ground reference.

---

## Bill of Materials (BOM)

- **Target Total Cost:** **Rs 1,950**
- Includes ESP32 microcontroller, current/voltage sensing circuitry, multi-channel relay switching stage, power supply regulation, and passive/protection components.
