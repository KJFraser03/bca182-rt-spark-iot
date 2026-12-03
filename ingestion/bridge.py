import argparse
import json
import math
import random
import time
import serial
import paho.mqtt.client as mqtt
from influxdb_client import InfluxDBClient, Point
from influxdb_client.client.write_api import SYNCHRONOUS

MQTT_BROKER = "localhost"
MQTT_PORT = 1883
MQTT_TOPIC = "rtspark/telemetry"

INFLUX_URL = "http://localhost:8086"
INFLUX_TOKEN = "rtspark-super-secret-token"
INFLUX_ORG = "bca182"
INFLUX_BUCKET = "rtspark_telemetry"


def generate_simulated_reading(step: int) -> dict:
    temp = round(26.5 + 2.0 * math.sin(step * 0.1) + random.uniform(-0.2, 0.2), 1)
    hum = round(58.0 + 4.0 * math.cos(step * 0.08) + random.uniform(-0.5, 0.5), 1)
    lux = int(320 + 60 * math.sin(step * 0.05) + random.randint(-10, 10))
    prox = 12 if (step % 15 == 0) else 0
    ax = int(random.uniform(-5, 5))
    ay = int(random.uniform(-5, 5))
    az = int(100 + random.uniform(-3, 3))
    return {
        "temp_c": temp,
        "hum_pct": hum,
        "lux": lux,
        "prox": prox,
        "ax": ax,
        "ay": ay,
        "az": az,
        "ok": [1, 1, 1],
    }


def publish_and_store(mqtt_client, write_api, payload: dict):
    raw_json = json.dumps(payload)
    mqtt_client.publish(MQTT_TOPIC, raw_json, qos=1)

    point = (
        Point("workspace_condition")
        .tag("device", "rt-spark-f407")
        .field("temperature_c", float(payload.get("temp_c", 0.0)))
        .field("humidity_pct", float(payload.get("hum_pct", 0.0)))
        .field("ambient_lux", int(payload.get("lux", 0)))
        .field("proximity", int(payload.get("prox", 0)))
        .field("accel_x", int(payload.get("ax", 0)))
        .field("accel_y", int(payload.get("ay", 0)))
        .field("accel_z", int(payload.get("az", 0)))
    )
    write_api.write(bucket=INFLUX_BUCKET, org=INFLUX_ORG, record=point)
    print(f"[SENT] {raw_json}")


def main():
    parser = argparse.ArgumentParser(description="RT-Spark Serial to MQTT/InfluxDB Bridge")
    parser.add_argument("--port", default="COM6", help="Serial COM port (e.g., COM6)")
    parser.add_argument("--baud", type=int, default=115200, help="UART baud rate")
    parser.add_argument("--simulate", action="store_true", help="Generate simulated sensor readings")
    args = parser.parse_args()

    mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="rtspark-bridge")
    mqtt_client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
    mqtt_client.loop_start()

    influx_client = InfluxDBClient(url=INFLUX_URL, token=INFLUX_TOKEN, org=INFLUX_ORG)
    write_api = influx_client.write_api(write_options=SYNCHRONOUS)

    try:
        if args.simulate:
            print("Running in SIMULATION mode (Ctrl+C to stop)...")
            step = 0
            while True:
                reading = generate_simulated_reading(step)
                publish_and_store(mqtt_client, write_api, reading)
                step += 1
                time.sleep(1.0)
        else:
            print(f"Listening on {args.port} at {args.baud} baud (Ctrl+C to stop)...")
            with serial.Serial(args.port, args.baud, timeout=2) as ser:
                while True:
                    line = ser.readline().decode("utf-8", errors="ignore").strip()
                    if line.startswith("{") and line.endswith("}"):
                        try:
                            reading = json.loads(line)
                            publish_and_store(mqtt_client, write_api, reading)
                        except json.JSONDecodeError:
                            print(f"[WARN] Malformed JSON skipped: {line}")
    except KeyboardInterrupt:
        print("\nStopping bridge...")
    finally:
        mqtt_client.loop_stop()
        mqtt_client.disconnect()
        influx_client.close()


if __name__ == "__main__":
    main()