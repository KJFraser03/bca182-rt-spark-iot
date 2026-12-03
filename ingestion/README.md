# BCA182 Project 2 — RT-Spark Smart Workspace Condition Monitor

End-to-end IoT workspace and equipment condition monitoring system built on the **RT-Thread RT-Spark (STM32F407ZGT6)** development board with **FreeRTOS**, **MQTT (Mosquitto)**, **InfluxDB 2.7**, and **Grafana**.

## System Architecture
1. **Edge Firmware (`firmware/`):**
   - **Sensors:** Onboard `AHT10` (temperature/humidity on `PE0/PE1`), `AP3216C` (ambient light/proximity on `PF0/PF1`), and `ICM20608` (6-axis accelerometer/gyroscope on `PF0/PF1`).
   - **RTOS Tasks:** `SensorTask` samples all sensors every 1 s into a FreeRTOS queue; `TelemetryTask` streams JSON payloads over `USART1` (`115200` baud); `LocalFeedbackTask` drives heartbeat (`PF9`) and threshold alert (`PF10`) LEDs.
2. **Ingestion & Storage (`ingestion/`):**
   - `bridge.py` reads JSON telemetry from serial (or `--simulate` mode), publishes to MQTT topic `rtspark/telemetry`, and writes time-series points to InfluxDB bucket `rtspark_telemetry`.
   - `docker-compose.yml` orchestrates Mosquitto (`1883`), InfluxDB (`8086`), and Grafana (`3000`).
3. **Visualization:**
   - Grafana dashboard (`RT-Spark Condition Monitor`) queries InfluxDB via Flux and plots real-time temperature, humidity, and ambient light.

## Quick Start
### 1. Start the Ingestion & Visualization Stack
```powershell
cd ingestion
docker compose up -d
pip install -r requirements.txt
python bridge.py --simulate   # Or: python bridge.py --port COM6