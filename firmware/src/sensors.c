#include "sensors.h"
#include "FreeRTOS.h"
#include "task.h"

/* RT-Spark Onboard Sensor Pin Definitions */
#define AHT10_SCL_PORT   GPIOE
#define AHT10_SCL_PIN    GPIO_PIN_1
#define AHT10_SDA_PORT   GPIOE
#define AHT10_SDA_PIN    GPIO_PIN_0

#define BUS2_SCL_PORT    GPIOF
#define BUS2_SCL_PIN     GPIO_PIN_1
#define BUS2_SDA_PORT    GPIOF
#define BUS2_SDA_PIN     GPIO_PIN_0

/* 7-bit I2C Device Addresses */
#define AHT10_ADDR       0x38
#define AP3216C_ADDR     0x1E
#define ICM20608_ADDR    0x68

typedef struct {
    GPIO_TypeDef *scl_port;
    uint16_t scl_pin;
    GPIO_TypeDef *sda_port;
    uint16_t sda_pin;
} SoftI2C_Bus_t;

static const SoftI2C_Bus_t bus_aht10 = { AHT10_SCL_PORT, AHT10_SCL_PIN, AHT10_SDA_PORT, AHT10_SDA_PIN };
static const SoftI2C_Bus_t bus_shared = { BUS2_SCL_PORT, BUS2_SCL_PIN, BUS2_SDA_PORT, BUS2_SDA_PIN };

static void i2c_delay(void) {
    for (volatile int i = 0; i < 60; i++) {
        __NOP();
    }
}

static void sda_out(const SoftI2C_Bus_t *bus) {
    GPIO_InitTypeDef g = {0};
    g.Pin = bus->sda_pin;
    g.Mode = GPIO_MODE_OUTPUT_OD;
    g.Pull = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(bus->sda_port, &g);
}

static void sda_in(const SoftI2C_Bus_t *bus) {
    GPIO_InitTypeDef g = {0};
    g.Pin = bus->sda_pin;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(bus->sda_port, &g);
}

static void i2c_start(const SoftI2C_Bus_t *bus) {
    sda_out(bus);
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, GPIO_PIN_RESET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
}

static void i2c_stop(const SoftI2C_Bus_t *bus) {
    sda_out(bus);
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, GPIO_PIN_RESET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, GPIO_PIN_SET);
    i2c_delay();
}

static void i2c_bus_recover(const SoftI2C_Bus_t *bus) {
    sda_in(bus);
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    i2c_delay();
    for (int i = 0; i < 9; i++) {
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
        i2c_delay();
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
        i2c_delay();
    }
    i2c_stop(bus);
}

static bool i2c_write_byte(const SoftI2C_Bus_t *bus, uint8_t byte) {
    sda_out(bus);
    for (int i = 0; i < 8; i++) {
        HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, (byte & 0x80) ? GPIO_PIN_SET : GPIO_PIN_RESET);
        byte <<= 1;
        i2c_delay();
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
        i2c_delay();
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
    }
    sda_in(bus);
    i2c_delay();
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    i2c_delay();
    bool ack = (HAL_GPIO_ReadPin(bus->sda_port, bus->sda_pin) == GPIO_PIN_RESET);
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
    return ack;
}

static uint8_t i2c_read_byte(const SoftI2C_Bus_t *bus, bool send_ack) {
    uint8_t byte = 0;
    sda_in(bus);
    for (int i = 0; i < 8; i++) {
        byte <<= 1;
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
        i2c_delay();
        if (HAL_GPIO_ReadPin(bus->sda_port, bus->sda_pin) == GPIO_PIN_SET) {
            byte |= 0x01;
        }
        HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
        i2c_delay();
    }
    sda_out(bus);
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, send_ack ? GPIO_PIN_RESET : GPIO_PIN_SET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    i2c_delay();
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_RESET);
    return byte;
}

static bool i2c_write_reg(const SoftI2C_Bus_t *bus, uint8_t addr, uint8_t reg, uint8_t val) {
    i2c_start(bus);
    if (!i2c_write_byte(bus, (addr << 1) | 0)) { i2c_stop(bus); return false; }
    if (!i2c_write_byte(bus, reg)) { i2c_stop(bus); return false; }
    if (!i2c_write_byte(bus, val)) { i2c_stop(bus); return false; }
    i2c_stop(bus);
    return true;
}

static bool i2c_read_regs(const SoftI2C_Bus_t *bus, uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len) {
    i2c_start(bus);
    if (!i2c_write_byte(bus, (addr << 1) | 0)) { i2c_stop(bus); return false; }
    if (!i2c_write_byte(bus, reg)) { i2c_stop(bus); return false; }
    i2c_start(bus);
    if (!i2c_write_byte(bus, (addr << 1) | 1)) { i2c_stop(bus); return false; }
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = i2c_read_byte(bus, i < (len - 1));
    }
    i2c_stop(bus);
    return true;
}

static void init_bus_pins(const SoftI2C_Bus_t *bus) {
    GPIO_InitTypeDef g = {0};
    g.Pin = bus->scl_pin | bus->sda_pin;
    g.Mode = GPIO_MODE_OUTPUT_OD;
    g.Pull = GPIO_PULLUP;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(bus->scl_port, &g);
    HAL_GPIO_WritePin(bus->scl_port, bus->scl_pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(bus->sda_port, bus->sda_pin, GPIO_PIN_SET);
}

void Sensors_Init(void) {
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();

    init_bus_pins(&bus_aht10);
    init_bus_pins(&bus_shared);
    vTaskDelay(pdMS_TO_TICKS(100));

    i2c_bus_recover(&bus_aht10);
    vTaskDelay(pdMS_TO_TICKS(10));

    /* Soft-reset AHT10 (0xBA) */
    i2c_start(&bus_aht10);
    if (i2c_write_byte(&bus_aht10, (AHT10_ADDR << 1) | 0)) {
        i2c_write_byte(&bus_aht10, 0xBA);
    }
    i2c_stop(&bus_aht10);
    vTaskDelay(pdMS_TO_TICKS(20));

    /* Initialize AHT10 (calibration command 0xE1, 0x08, 0x00) */
    i2c_start(&bus_aht10);
    if (i2c_write_byte(&bus_aht10, (AHT10_ADDR << 1) | 0)) {
        i2c_write_byte(&bus_aht10, 0xE1);
        i2c_write_byte(&bus_aht10, 0x08);
        i2c_write_byte(&bus_aht10, 0x00);
    }
    i2c_stop(&bus_aht10);
    vTaskDelay(pdMS_TO_TICKS(20));

    /* Initialize AP3216C: SW reset (0x04) then ALS+PS active mode (0x03) */
    i2c_write_reg(&bus_shared, AP3216C_ADDR, 0x00, 0x04);
    vTaskDelay(pdMS_TO_TICKS(20));
    i2c_write_reg(&bus_shared, AP3216C_ADDR, 0x00, 0x03);

    /* Initialize ICM20608: Wake from sleep (PWR_MGMT_1 = 0x01), +/-2g accel, +/-250dps gyro */
    i2c_write_reg(&bus_shared, ICM20608_ADDR, 0x6B, 0x80);
    vTaskDelay(pdMS_TO_TICKS(20));
    i2c_write_reg(&bus_shared, ICM20608_ADDR, 0x6B, 0x01);
    i2c_write_reg(&bus_shared, ICM20608_ADDR, 0x1C, 0x00);
    i2c_write_reg(&bus_shared, ICM20608_ADDR, 0x1B, 0x00);
}

void Sensors_ReadAll(SensorData_t *data) {
    uint8_t raw[14] = {0};

    /* 1. Trigger and read AHT10 */
    i2c_start(&bus_aht10);
    data->aht10_ok = i2c_write_byte(&bus_aht10, (AHT10_ADDR << 1) | 0);
    if (!data->aht10_ok) {
        i2c_stop(&bus_aht10);
        i2c_bus_recover(&bus_aht10);
        i2c_start(&bus_aht10);
        data->aht10_ok = i2c_write_byte(&bus_aht10, (AHT10_ADDR << 1) | 0);
    }

    if (data->aht10_ok) {
        i2c_write_byte(&bus_aht10, 0xAC);
        i2c_write_byte(&bus_aht10, 0x33);
        i2c_write_byte(&bus_aht10, 0x00);
        i2c_stop(&bus_aht10);
        vTaskDelay(pdMS_TO_TICKS(80));

        i2c_start(&bus_aht10);
        if (i2c_write_byte(&bus_aht10, (AHT10_ADDR << 1) | 1)) {
            for (int i = 0; i < 6; i++) {
                raw[i] = i2c_read_byte(&bus_aht10, i < 5);
            }
            i2c_stop(&bus_aht10);
            uint32_t hum_raw = ((uint32_t)raw[1] << 12) | ((uint32_t)raw[2] << 4) | (raw[3] >> 4);
            uint32_t tmp_raw = (((uint32_t)raw[3] & 0x0F) << 16) | ((uint32_t)raw[4] << 8) | raw[5];
            data->humidity_pct = (hum_raw * 100.0f) / 1048576.0f;
            data->temperature_c = ((tmp_raw * 200.0f) / 1048576.0f) - 50.0f;
        } else {
            i2c_stop(&bus_aht10);
            data->aht10_ok = false;
            data->humidity_pct = 0.0f;
            data->temperature_c = 0.0f;
        }
    } else {
        i2c_stop(&bus_aht10);
        data->humidity_pct = 0.0f;
        data->temperature_c = 0.0f;
    }

    /* 2. Read AP3216C ALS (0x0C-0x0D) and PS (0x0E-0x0F) */
    data->ap3216c_ok = i2c_read_regs(&bus_shared, AP3216C_ADDR, 0x0C, raw, 4);
    if (data->ap3216c_ok) {
        uint16_t als_raw = ((uint16_t)raw[1] << 8) | raw[0];
        data->ambient_lux = als_raw * 0.35f;
        data->proximity = ((uint16_t)(raw[3] & 0x3F) << 4) | (raw[2] & 0x0F);
    }

    /* 3. Read ICM20608 Accel (0x3B-0x40) and Gyro (0x43-0x48) */
    data->icm20608_ok = i2c_read_regs(&bus_shared, ICM20608_ADDR, 0x3B, raw, 14);
    if (data->icm20608_ok) {
        int16_t ax = (int16_t)((raw[0] << 8) | raw[1]);
        int16_t ay = (int16_t)((raw[2] << 8) | raw[3]);
        int16_t az = (int16_t)((raw[4] << 8) | raw[5]);
        int16_t gx = (int16_t)((raw[8] << 8) | raw[9]);
        int16_t gy = (int16_t)((raw[10] << 8) | raw[11]);
        int16_t gz = (int16_t)((raw[12] << 8) | raw[13]);

        data->accel_x_g = ax / 16384.0f;
        data->accel_y_g = ay / 16384.0f;
        data->accel_z_g = az / 16384.0f;
        data->gyro_x_dps = gx / 131.0f;
        data->gyro_y_dps = gy / 131.0f;
        data->gyro_z_dps = gz / 131.0f;
    }
}