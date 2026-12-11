#  ESP32-C3 X-mas lights switch
Controller for small battery-powered Christmas lights (3× AA) built on an **ESP32-C3 SuperMini** using **ESP-IDF**. The circuit switches the lights via an N-MOSFET, spends most of its time in **Deep Sleep**, and periodically synchronizes time over NTP.

<img src="docs/images/IMG_0342.JPEG" width="400" alt="ESP32-C3 X-mas lights switch">

## Features
* **Time schedule:** Automatically turns the lights on and off at configured hours (default `16:00 – 23:00`, `CET/CEST` timezone).
* **Low power:** Enters Deep Sleep between scheduled transitions while maintaining the MOSFET output state (`gpio_hold`).
* **NTP sync:** Wi-Fi connects only on cold boot or timer wakeup, then shuts down cleanly before sleeping.
* **Manual override:** A push button on `GPIO3` wakes the board and toggles the lights without enabling Wi-Fi.

## Hardware & Wiring

| Component | ESP32-C3 Pin | Notes |
| :--- | :--- | :--- |
| **MOSFET (BS170)** – Gate | `GPIO10` (`CONFIG_SWITCH_PIN`) | 100–220 Ω series resistor + 10 kΩ pull-down to GND |
| **MOSFET (BS170)** – Drain / Source | — | Drain to lights negative (`-`), Source to `GND` |
| **Push Button** | `GPIO3` | Connects to `GND` (internal pull-up enabled) |
| **Power (3× AA / 4.5V)** | `5V` and `GND` | Common ground shared between ESP32 and lights |

## Circuit Photos

<img src="docs/images/IMG_0340.JPEG" width="500" alt="Assembled circuit with lights">

## Configuration & Build

1. Set the target and configure Wi-Fi credentials and the switch GPIO pin in `menuconfig`:
   ```bash
   idf.py set-target esp32c3
   idf.py menuconfig

