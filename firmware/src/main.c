#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "sensors.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

UART_HandleTypeDef huart1;
QueueHandle_t xSensorQueue;

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);

void SensorTask(void *argument);
void TelemetryTask(void *argument);
void LocalFeedbackTask(void *argument);

void vApplicationTickHook(void) {
    HAL_IncTick();
}

static void UART_Print(const char *msg) {
    HAL_UART_Transmit(&huart1, (uint8_t *)msg, (uint16_t)strlen(msg), 100);
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();

    xSensorQueue = xQueueCreate(4, sizeof(SensorData_t));

    xTaskCreate(SensorTask, "SensorTask", 512, NULL, 2, NULL);
    xTaskCreate(TelemetryTask, "TelemetryTask", 512, NULL, 1, NULL);
    xTaskCreate(LocalFeedbackTask, "FeedbackTask", 256, NULL, 1, NULL);

    vTaskStartScheduler();

    while (1) {}
}

/* Task 1: Initialize and sample AHT10, AP3216C, and ICM20608 every 1000 ms */
void SensorTask(void *argument) {
    SensorData_t reading = {0};
    Sensors_Init();

    for (;;) {
        Sensors_ReadAll(&reading);
        xQueueOverwrite(xSensorQueue, &reading);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* Task 2: Stream formatted JSON telemetry over USART1 (115200 baud) */
void TelemetryTask(void *argument) {
    SensorData_t data = {0};
    char buf[256];

    for (;;) {
        if (xQueuePeek(xSensorQueue, &data, pdMS_TO_TICKS(1100)) == pdPASS) {
            int t10 = (int)(data.temperature_c * 10.0f);
            int h10 = (int)(data.humidity_pct * 10.0f);
            int lux = (int)(data.ambient_lux);
            int ax100 = (int)(data.accel_x_g * 100.0f);
            int ay100 = (int)(data.accel_y_g * 100.0f);
            int az100 = (int)(data.accel_z_g * 100.0f);

            snprintf(buf, sizeof(buf),
                     "{\"temp_c\":%d.%d,\"hum_pct\":%d.%d,\"lux\":%d,\"prox\":%u,"
                     "\"ax\":%d,\"ay\":%d,\"az\":%d,\"ok\":[%d,%d,%d]}\r\n",
                     t10 / 10, (t10 < 0 ? -t10 : t10) % 10,
                     h10 / 10, (h10 < 0 ? -h10 : h10) % 10,
                     lux, data.proximity,
                     ax100, ay100, az100,
                     data.aht10_ok, data.ap3216c_ok, data.icm20608_ok);
            UART_Print(buf);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* Task 3: Local LED feedback (PF9 heartbeat, PF10 threshold alert) */
void LocalFeedbackTask(void *argument) {
    SensorData_t data = {0};

    for (;;) {
        HAL_GPIO_TogglePin(GPIOF, GPIO_PIN_9);

        if (xQueuePeek(xSensorQueue, &data, 0) == pdPASS) {
            bool temp_alert = (data.temperature_c > 32.0f);
            bool vib_alert = (fabsf(data.accel_x_g) > 0.35f || fabsf(data.accel_y_g) > 0.35f);
            HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, (temp_alert || vib_alert) ? GPIO_PIN_RESET : GPIO_PIN_SET);
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void MX_USART1_UART_Init(void) {
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart1);
}

static void MX_GPIO_Init(void) {
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_SET);
}

void SystemClock_Config(void) {
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLM = 8;
    RCC_OscInitStruct.PLL.PLLN = 336;
    RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
    RCC_OscInitStruct.PLL.PLLQ = 7;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5);
}