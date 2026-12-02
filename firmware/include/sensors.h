#ifndef SENSORS_H
#define SENSORS_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    float temperature_c;
    float humidity_pct;
    float ambient_lux;
    uint16_t proximity;
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float gyro_x_dps;
    float gyro_y_dps;
    float gyro_z_dps;
    bool aht10_ok;
    bool ap3216c_ok;
    bool icm20608_ok;
} SensorData_t;

void Sensors_Init(void);
void Sensors_ReadAll(SensorData_t *data);

#endif /* SENSORS_H */