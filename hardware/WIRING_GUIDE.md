# GridGuard Hardware Wiring Guide

## 1. Power & Isolation Domains
GridGuard enforces strict separation across three electrical domains to protect the ESP32 and operator:
1. **230V AC Mains Domain:** Live (L) and Neutral (N) input protected by a 5A inline fuse and 275V MOV, feeding the PZEM-004T v3.0 voltage sense, ZMCT103C primary conductors, relay NO/COM load contacts, and the Hi-Link 5V isolated SMPS input.
2. **5V JD-VCC Coil Domain:** Isolated 5V rail from the Hi-Link SMPS powering the relay module coils (`JD-VCC` and `GND`) and the PZEM-004T v3.0 5V UART side. Remove the `VCC`-`JD-VCC` jumper on the relay board so coil current never shares a path with 3.3V logic.
3. **3.3V Logic Domain:** Derived from the 3.3V LDO regulator (fed by the 5V SMPS) powering the ESP32-WROOM-32, ADS1115 (0x48), SSD1306 OLED (0x3C), 10k potentiometer, and the optocoupler LED anodes (`VCC` on the relay header).

---

## 2. Step-by-Step Wiring

### Step 1: Power & Protection Bundle
- Wire **230V AC Live (L)** through a **5A fuse**; place the **275V MOV** across Live and Neutral after the fuse.
- Connect protected **230V AC L/N** to the **Hi-Link 5V isolated SMPS** AC inputs.
- Connect the Hi-Link **+5V / GND** output to the **3.3V LDO** input (`VIN`, `GND`) and to the **Relay Module `JD-VCC` / `GND`** (with the `JD-VCC` jumper **removed**).
- Connect the **3.3V LDO** output (`3.3V`, `GND`) to the **ESP32 3V3 / GND** rails.

### Step 2: I2C Bus (ADS1115 + SSD1306 OLED)
- **ESP32 GPIO 21 (SDA)** -> ADS1115 `SDA` and SSD1306 `SDA`.
- **ESP32 GPIO 22 (SCL)** -> ADS1115 `SCL` and SSD1306 `SCL`.
- **ADS1115 (`0x48`):** Connect `VDD` to `3.3V`, `GND` to `GND`, and `ADDR` to `GND` (selects `0x48`).
- **SSD1306 OLED (`0x3C`):** Connect `VCC` to `3.3V` and `GND` to `GND`.

### Step 3: Current Transformers (ZMCT103C) & Threshold Potentiometer
- Pass each of the 3 branch AC Live wires through its own **ZMCT103C 5A micro-CT** (galvanically isolated).
- Connect the 3 ZMCT103C conditioned/burden outputs to **ADS1115 `A0`, `A1`, and `A2`** (keep signal swing within `0-3.3V`).
- Connect the **10k potentiometer** outer pins to `3.3V` and `GND`, and the wiper to **ADS1115 `A3`**.

### Step 4: PZEM-004T v3.0 (UART2 with 1k/2k Level Shifter)
- **AC Side:** Connect protected 230V AC `L`/`N` to PZEM-004T voltage terminals and route the main AC line through its CT.
- **UART Side:** Power PZEM-004T `5V` and `GND` from the isolated 5V rail.
- **ESP32 GPIO 17 (TX2)** -> PZEM-004T `RX`.
- **PZEM-004T `TX` (5V)** -> **1k Ohm resistor** -> **ESP32 GPIO 16 (RX2)** -> **2k Ohm resistor** -> `GND` (steps 5V TX down to ~3.3V).

### Step 5: 4-Channel Opto-Isolated Relay Module & Override Button
- Ensure the **`JD-VCC` jumper is REMOVED**.
- Connect **3.3V** to the relay logic header `VCC` (do NOT connect logic `GND` to `JD-VCC` `GND` if full opto-isolation is desired; use `IN1-IN3` active-low sink).
- Connect **ESP32 GPIO 25, 26, 27** to **Relay `IN1`, `IN2`, `IN3`** (channels 1-3 for load shedding).
- Wire each AC branch load in series through its relay **`COM`** and **`NO`** terminals.
- Connect the **Override Pushbutton** between **ESP32 GPIO 33** and **`GND`** (configured in firmware as `INPUT_PULLUP`).

---

## 3. 230V AC Safety & Galvanic Isolation Checklist
- [ ] Mains Live (L) is fused at **5A** before the MOV, SMPS, PZEM-004T, and relay contacts.
- [ ] **275V MOV** is installed across L-N downstream of the 5A fuse.
- [ ] **Hi-Link 5V SMPS** provides reinforced galvanic isolation between 230V AC and 5V DC.
- [ ] Relay **`JD-VCC` jumper is removed**; coils are powered solely by the 5V rail while optocouplers are driven by 3.3V.
- [ ] **1k/2k voltage divider** is verified on PZEM-004T `TX` -> ESP32 `GPIO 16` before powering on.
- [ ] Minimum **6 mm creepage/clearance** is maintained between 230V AC traces/terminals and all low-voltage (3.3V/5V) wiring.
- [ ] Never probe or touch the PCB while 230V AC mains is energized; enclose all mains terminals in an insulated junction box.

---

## 4. 12V DC INA219 Fallback Option (Bench / Safe Demo Mode)
For low-voltage testing or demonstrations without 230V AC mains:
1. Replace the 230V AC mains, PZEM-004T, and ZMCT103C CTs with a **12V DC bench supply** and DC loads.
2. Insert an **INA219 I2C current/voltage sensor** (`0x40` default) in series with the 12V DC load bus (`VIN+` to supply, `VIN-` to load).
3. Connect the INA219 `VCC` to **3.3V**, `GND` to **GND**, `SDA` to **GPIO 21**, and `SCL` to **GPIO 22** (shared I2C bus with ADS1115 `0x48` and SSD1306 `0x3C`).
4. Route the 12V DC load positive lines through the relay **`COM` / `NO`** contacts as usual; the ESP32 load-shedding logic on **GPIO 25/26/27** and override button on **GPIO 33** remain identical.
