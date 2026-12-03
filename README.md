# BCA182 Project 2 — RT-Spark Workspace Monitoring System

Real-time embedded telemetry and workspace monitoring system built on an **RT-Spark STM32F407ZGT6** board running **FreeRTOS**, streaming JSON sensor frames over `USART1` (`115200` baud via `COM6`) through a Python serial bridge (`bridge.py`) into **InfluxDB** via Docker Compose, and visualizing live trends on **Grafana**.

## System Architecture
[RT-Spark STM32F407ZGT6 @ 168 MHz (HSI + PLL, FreeRTOS)]
|-- Soft-I2C: AP3216C (ambient light / lux)         [ap3216c_ok: 1]
|-- Soft-I2C: ICM20608 (3-axis accel & gyro)        [icm20608_ok: 1]
|-- Soft-I2C: AHT10 (guarded fallback 0.0)          [aht10_ok: 0]
|
v  USART1 (115200 baud, JSON lines over COM6)
[ingestion/bridge.py]
|
v  Docker Compose (Mosquitto, InfluxDB, Grafana)
[InfluxDB: rtspark_telemetry / workspace_condition]
|
v  Grafana (http://localhost:3000)
[RT-Spark Workspace Monitor / RT-Spark Condition Monitor]

## Hardware & Firmware Stack

* **MCU & RTOS:** RT-Spark `STM32F407ZGT6` running FreeRTOS with CMSIS vector mapping and internal `HSI` scaled to `168 MHz` via PLL.
* **Build & Float Formatting:** PlatformIO (`pio.exe`) with `fpu_flags.py` and `-Wl,-u,_printf_float` enabled for `snprintf` float formatting.
* **Sensors & Telemetry:** `AP3216C` (`lux`, `ap3216c_ok: 1`) and `ICM20608` (`ax_g`, `ay_g`, `az_g`, `gx_dps`, `gy_dps`, `gz_dps`, `icm20608_ok: 1`) active; `AHT10` (`temp_c`, `hum_pct`) guarded at `0.0` (`aht10_ok: 0`).
* **Serial Output:** `USART1` at `115200` baud over `COM6`.

## How It Works & Key Fixes

1. **Firmware (`firmware/src/main.c`, `firmware/src/sensors.c`, `firmware/platformio.ini`):** Runs a FreeRTOS telemetry task at `168 MHz` (`HSI` + PLL), links `-Wl,-u,_printf_float`, guards `AHT10` at `0.0`, and streams JSON lines over `USART1`.
2. **Serial Bridge (`ingestion/bridge.py`):** Reads `COM6` (`115200` baud), prints `[SENT]` lines, and writes points to InfluxDB; resolved `COM6` `Access is denied` conflicts by closing competing serial/Python sessions and checking ports via `Get-CimInstance Win32_SerialPort`.
3. **Docker & InfluxDB (`ingestion/docker-compose.yml`, `ingestion/mosquitto.conf`):** Runs Mosquitto, InfluxDB, and Grafana locally, storing points in bucket `rtspark_telemetry` under measurement `workspace_condition`.
4. **Grafana (`http://localhost:3000`):** Plots live `ambient_lux` on **RT-Spark Workspace Monitor** (`RT-Spark Condition Monitor` panel), with `temperature_c` and `humidity_pct` flat at `0` from the `AHT10` guard.

## How to Run

cd "C:\Users\Villanueva\OneDrive\lab3_full.py\Documents\bca182-rt-spark-iot\ingestion"
docker compose up -d
python -u bridge.py --port COM6


Flash firmware from `firmware` with `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run --target upload`, then open `http://localhost:3000` and refresh **Last 5 minutes**.
