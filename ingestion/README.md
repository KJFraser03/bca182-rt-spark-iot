# BCA182 Project 2: RT-Spark STM32F407 IoT Monitoring & Control System

IoT workspace and equipment condition monitoring and remote alert system on the RT-Spark STM32F407 using STM32Cube, FreeRTOS, MQTT, InfluxDB, and Grafana.

## Repository Structure
- `/firmware` - PlatformIO STM32Cube + FreeRTOS firmware for the RT-Spark (STM32F407ZGT6)
- `/ingestion` - MQTT subscriber service writing sensor telemetry to InfluxDB
- `/docs` - System architecture, hardware pinout inventory, verification matrix, and lab report artifacts