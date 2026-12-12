#include "led_task.h"

#define LED_HALF_PERIOD_MS  500u
#define UART_TX_TIMEOUT_MS  50u

static void uart_send_text(const char *text);

//
// @简介：
//
void vLED_GREENTask(void *pvParameters)
{
    TickType_t last_tick;
    TickType_t now;
    uint32_t delta_ticks;
    char line[48];

    // 先翻转一次并建立基准，避免第一轮算出从上电到现在的 tick 数
    HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);
    last_tick = xTaskGetTickCount();

    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(LED_HALF_PERIOD_MS));

        HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);

        now = xTaskGetTickCount();
        delta_ticks = (uint32_t)(now - last_tick);
        last_tick = now;

        (void)snprintf(line, sizeof(line), "delta=%lu tick, %lu ms\r\n",
                       (unsigned long)delta_ticks,
                       (unsigned long)(delta_ticks * portTICK_PERIOD_MS));

        uart_send_text(line); // 走文本通道
    }
}

//
// @简介：发字符串(长度用 strlen，但必须先 format 成字符串再进来)
//
static void uart_send_text(const char *text)
{
    size_t len = strlen(text);

    if (len > 0u)
    {
        HAL_UART_Transmit(&huart2, (uint8_t *)text,
                          (uint16_t)len, UART_TX_TIMEOUT_MS);
    }
}


