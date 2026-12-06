#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "esp_sleep.h"

#define GPIO_OUTPUT_IO_10   CONFIG_SWITCH_PIN
#define GPIO_OUTPUT_PIN_SEL (1ULL << GPIO_OUTPUT_IO_10)

static const char *TAG = "example";

static void configure_gpio(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = GPIO_OUTPUT_PIN_SEL,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
}

void app_main(void)
{
    uint32_t pin_state = 0;

    while (1) {
        ESP_LOGI(TAG, "Turning ON/OFF the MOSFET.");
        pin_state = !pin_state; // zamienia 0 na 1 i 1 na 0
        gpio_set_level(GPIO_OUTPUT_IO_10, pin_state);

        vTaskDelay(pdMS_TO_TICKS(1000)); // przerwa 1000 ms (1 sekunda)
    }
}
