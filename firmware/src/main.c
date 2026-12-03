#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "sensors.h"
#include <stdio.h>
#include <string.h>

#define LED_HEARTBEAT_PORT GPIOF
#define LED_HEARTBEAT_PIN  GPIO_PIN_11
#define LED_ALERT_PORT     GPIOF
#define LED_ALERT_PIN      GPIO_PIN_12

UART_HandleTypeDef huart1;

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void TelemetryTask(void *pvParameters);
void Error_Handler(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_USART1_UART_Init();

  HAL_GPIO_WritePin(LED_ALERT_PORT, LED_ALERT_PIN, GPIO_PIN_RESET);

  if (xTaskCreate(TelemetryTask, "Telemetry", 512, NULL, tskIDLE_PRIORITY + 2, NULL) != pdPASS)
  {
    Error_Handler();
  }

  vTaskStartScheduler();

  for (;;)
  {
  }
}

static void TelemetryTask(void *pvParameters)
{
  (void)pvParameters;

  Sensors_Init();

  const char *boot_msg = "=== BOOT_OK_V2 ===\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t *)boot_msg, (uint16_t)strlen(boot_msg), 1000);

  SensorData_t data = {0};
  char line[320];
  uint32_t tick = 0;

  for (;;)
  {
    memset(&data, 0, sizeof(data));
    Sensors_ReadAll(&data);

    if (!data.aht10_ok)
    {
      data.temperature_c = 0.0f;
      data.humidity_pct = 0.0f;
    }

    if (!data.ap3216c_ok)
    {
      data.ambient_lux = 0.0f;
    }

    if (!data.icm20608_ok)
    {
      data.accel_x_g = 0.0f;
      data.accel_y_g = 0.0f;
      data.accel_z_g = 0.0f;
      data.gyro_x_dps = 0.0f;
      data.gyro_y_dps = 0.0f;
      data.gyro_z_dps = 0.0f;
    }

    HAL_GPIO_TogglePin(LED_HEARTBEAT_PORT, LED_HEARTBEAT_PIN);

    int len = snprintf(
        line,
        sizeof(line),
        "{\"tick\":%lu,\"temp_c\":%.2f,\"hum_pct\":%.2f,\"lux\":%.2f,"
        "\"ax_g\":%.2f,\"ay_g\":%.2f,\"az_g\":%.2f,"
        "\"gx_dps\":%.1f,\"gy_dps\":%.1f,\"gz_dps\":%.1f,"
        "\"aht10_ok\":%d,\"ap3216c_ok\":%d,\"icm20608_ok\":%d}\r\n",
        (unsigned long)tick++,
        data.temperature_c,
        data.humidity_pct,
        data.ambient_lux,
        data.accel_x_g,
        data.accel_y_g,
        data.accel_z_g,
        data.gyro_x_dps,
        data.gyro_y_dps,
        data.gyro_z_dps,
        data.aht10_ok ? 1 : 0,
        data.ap3216c_ok ? 1 : 0,
        data.icm20608_ok ? 1 : 0);

    if (len > 0 && len < (int)sizeof(line))
    {
      HAL_UART_Transmit(&huart1, (uint8_t *)line, (uint16_t)len, 1000);
    }

    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  HAL_GPIO_WritePin(LED_HEARTBEAT_PORT, LED_HEARTBEAT_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_ALERT_PORT, LED_ALERT_PIN, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = LED_HEARTBEAT_PIN | LED_ALERT_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);
}

static void MX_USART1_UART_Init(void)
{
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
}

void HAL_UART_MspInit(UART_HandleTypeDef *uartHandle)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  if (uartHandle->Instance == USART1)
  {
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitStruct.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  }
}

void Error_Handler(void)
{
  __disable_irq();
  for (;;)
  {
    HAL_GPIO_TogglePin(LED_ALERT_PORT, LED_ALERT_PIN);
    for (volatile uint32_t i = 0; i < 400000U; ++i)
    {
    }
  }
}