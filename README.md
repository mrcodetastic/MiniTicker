# MiniTicker

A modernized **ESP8266** firmware and self-contained Web UI for driving a **64×8 single-color MAX7219 LED dot-matrix display** as a compact ambient desk companion.

![MiniTicker 64x8 LED Matrix Display](media/hero_desk.jpg)

---

## Features

- **Up to 4 World Clocks**: Configure up to 4 independent timezones (dropdown selector) with custom labels (e.g., `LON 14:30`, `NYC 09:30`, `TYO 23:30`, `SYD 01:30`). Clock #1 also drives Quiet Hours.
- **Live Data via API v6 Proxy**: Streams JSON directly from the `index.php` proxy (`?action=quotes`, `news`, `weather`, `time`) using `ArduinoJson` streaming filters to keep ESP8266 heap usage low:
  - **Crypto & US Stock Quotes** (with adaptive decimal/comma formatting)
  - **News Headlines** (BBC, BBC Tech, Hacker News, TechCrunch, Sky, ABC AU)
  - **Weather** (by City Name like `London,GB` or optional OpenWeatherMap City ID, `metric` or `imperial`)
- **Desk Pomodoro Timer**: Start/pause/reset Work & Break intervals from the Web UI; displays `W 24:15` above a live **64-pixel progress bar** along the bottom row of LEDs.
- **Event Countdown**: Track days and hours until a target date/time (`TRIP: 14d 6h`).
- **Dot-Matrix Screensavers & Sprites**:
  - Pixel-level screensaver effects via `MD_MAX72XX`: **Autonomous Snake**, **Matrix Rain**, **Sparkle**, or **Random**.
  - Optional **Pac-Man** and **Rocket** `PA_SPRITE` transitions between short slides.
- **Smooth Weighted Rotation (`Off` to `5×`)**: Assign each slide a frequency multiplier (`0`–`5×`). A smooth weighted round-robin scheduler spreads high-priority slides (like clocks) evenly across the cycle instead of clumping them back-to-back.
- **Auto-Brightness & Quiet Hours**: 6-sample moving-average LDR sensor on `A0` plus configurable Quiet Hours (dim to minimum brightness with static `HH:MM` clock, or shut the matrix off completely).
- **Built-in Wi-Fi Manager (Zero Third-Party Portal Libraries)**: On first boot or if Wi-Fi is unavailable, broadcasts `MiniTicker-Setup` (`192.168.4.1`) with a captive portal and network scanner.
- **Web UI & OTA Updates**: Dark-mode responsive UI served from LittleFS, with streaming Web UI OTA for both `firmware.bin` and `littlefs.bin` plus `ArduinoOTA` support.

---

## Hardware & Wiring Guide

### Bill of Materials
- **Controller**: Wemos D1 Mini (ESP8266, 4 MB Flash)
- **Display**: 2× 4-in-1 MAX7219 8×8 LED Matrix Modules (`FC16_HW`) daisy-chained = **8 modules (64×8 pixels)**
- **Optional Light Sensor**: LDR (photoresistor) + `10 kΩ` resistor (for auto-brightness)
- **Power**: 5V USB power supply (1A+ recommended; 8 MAX7219 modules at high brightness can draw ~500–800 mA)

### Pinout (Wemos D1 Mini → MAX7219 & LDR)

| Wemos D1 Mini Pin | GPIO | Connected To | Notes |
| :--- | :--- | :--- | :--- |
| **`5V`** | — | MAX7219 **`VCC`** | Power the matrix from 5V, not 3.3V |
| **`GND`** | — | MAX7219 **`GND`** | Common ground |
| **`D5`** | `GPIO14` | MAX7219 **`CLK`** | Hardware SPI SCK |
| **`D7`** | `GPIO13` | MAX7219 **`DIN`** | Hardware SPI MOSI |
| **`D8`** | `GPIO15` | MAX7219 **`CS`** | SPI Chip Select (`kCsPin = D8`) |
| **`A0`** | `ADC0` | **LDR** (voltage divider) | Connect LDR between `3V3` and `A0`, with a `10 kΩ` resistor from `A0` to `GND` |

```text
         Wemos D1 Mini                 MAX7219 (8x 8x8 FC16 Chain)
       +---------------+             +-----------------------------+
       |            5V |------------>| VCC                         |
       |           GND |------------>| GND                         |
       |   D5 (GPIO14) |------------>| CLK                         |
       |   D7 (GPIO13) |------------>| DIN                         |
       |   D8 (GPIO15) |------------>| CS                          |
       |               |             +-----------------------------+
       |           3V3 |---[ LDR ]---+
       |            A0 |-------------+---[ 10kΩ ]--- GND
       +---------------+
```

> **Tip for Night Brightness**: Clone MAX7219 modules often ship with a `10 kΩ` `RSET` (`ISET`) resistor and stay fairly bright even at hardware intensity `0`. Adding a strip of smoked dark acrylic / ND lighting film in front of the LEDs (or swapping `RSET` on the PCB to `47 kΩ–100 kΩ`) dramatically improves dark-room viewing and contrast.

---

## Online Web Flasher (Recommended)

Flash MiniTicker directly from your browser over USB — no PlatformIO or Python setup required:

1. Open the **[MiniTicker Web Flasher](https://mrcodetastic.github.io/MiniTicker/)** in **Google Chrome**, **Microsoft Edge**, **Brave**, or **Opera** (desktop).
2. Connect your **Wemos D1 Mini (ESP8266, 4 MB flash)** using a data-capable USB cable.
3. Click **Connect & Flash MiniTicker** and select your USB serial port.
4. The flasher automatically verifies the chip is an ESP8266, **wipes the entire flash memory**, writes both `firmware.bin` (`0x000000`) and `littlefs.bin` (`0x300000`), and reboots into `MiniTicker-Setup`.

> **Tip**: You can also switch to **Custom .bin Files** inside the Web Flasher to flash your own locally compiled `.pio/build/d1_mini/firmware.bin` and `littlefs.bin`, or open the built-in **115200-baud Serial Monitor** to view boot logs.

*(To publish the Web Flasher on your fork, enable **Settings → Pages → Source: GitHub Actions**; the included [deploy-flasher.yml](.github/workflows/deploy-flasher.yml) workflow compiles the firmware and LittleFS images and deploys them automatically on every push to `main`.)*

---

## Building & Flashing (PlatformIO)

1. Open the `MiniTicker/` folder in VS Code with PlatformIO (or use the `pio` CLI).
2. Upload the LittleFS filesystem (Web UI assets in `data/www/`):
   ```bash
   pio run --target uploadfs
   ```
3. Compile and flash the firmware:
   ```bash
   pio run --target upload
   ```
4. Optional serial monitor (**115200 baud**):
   ```bash
   pio device monitor -b 115200
   ```
   *(Note: ESP8266's internal ROM bootloader prints a short burst at 74880 baud before switching to 115200.)*

---

## First-Boot Setup

1. Power on MiniTicker. If no Wi-Fi credentials are saved (or the saved network is unreachable after 15 s), it starts an open Access Point named **`MiniTicker-Setup`** and scrolls `SETUP: MiniTicker-Setup 192.168.4.1` on the LED matrix.
2. Connect your phone or laptop to **`MiniTicker-Setup`** and open `http://192.168.4.1/` (most devices open the captive portal automatically).
3. Go to **Wi-Fi & OTA**, click **Scan Networks**, select your Wi-Fi, enter the password, and click **Save Wi-Fi & Reboot**.
4. Once connected, MiniTicker scrolls its assigned LAN IP on the matrix and is also reachable at `http://miniticker.local/`.

---

## OTA Updates

Once connected to your Wi-Fi, you can update without USB:
- **Web UI**: Go to **Wi-Fi & OTA** → upload `.pio/build/d1_mini/firmware.bin` (firmware) or `.pio/build/d1_mini/littlefs.bin` (Web UI). The matrix displays live `OTA XX%` progress and reboots automatically.
- **ArduinoOTA**: Upload directly from PlatformIO over the LAN using the device IP or `miniticker.local`.

---

## Project Structure

```text
MiniTicker/
├── .github/workflows/
│   └── deploy-flasher.yml         # Builds firmware + LittleFS & deploys Web Flasher to GitHub Pages
├── platformio.ini                 # ESP8266 (d1_mini), LittleFS, MD_Parola, ArduinoJson
├── web-flasher/                   # Browser USB flasher (Web Serial + esptool-js)
├── data/www/                      # Self-contained dark-mode Web UI (index.html, style.css, app.js)
├── media/                         # Product renders
└── src/
    ├── main.cpp                   # Cooperative setup() and loop()
    ├── config/AppConfig.{hpp,cpp} # LittleFS JSON config persistence
    ├── util/QuoteFormat.{hpp,cpp} # Adaptive crypto/stock price & percent formatting
    └── services/
        ├── NetworkService.*       # Built-in STA + SoftAP captive portal + mDNS
        ├── ProxyDataService.*     # Streaming JSON client for index.php API v6
        ├── DisplayService.*       # MD_Parola + smooth weighted scheduler + sprites + screensavers
        ├── BrightnessService.*    # A0 LDR moving average + Quiet Hours
        ├── PomodoroService.*      # Work/Break timer + progress fraction
        ├── OtaService.*           # Streaming Web OTA (U_FLASH / U_FS) + ArduinoOTA
        └── WebServerService.*     # Static UI + REST API (/api/*)
```
