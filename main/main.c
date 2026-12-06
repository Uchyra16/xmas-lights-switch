#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "esp_sleep.h"

static const char *TAG = "example";

// DEBUG: Delete this later
#define BLINK_GPIO CONFIG_BLINK_GPIO
static uint8_t s_led_state = 0;
static void blink_led(void)
{
    /* Set the GPIO level according to the state (LOW or HIGH)*/
    gpio_set_level(BLINK_GPIO, s_led_state);
}
static void configure_led(void)
{
    ESP_LOGI(TAG, "Example configured to blink GPIO LED!");
    gpio_reset_pin(BLINK_GPIO);
    /* Set the GPIO as a push/pull output */
    gpio_set_direction(BLINK_GPIO, GPIO_MODE_OUTPUT);
}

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

#define GPIO_OUTPUT_IO_10   CONFIG_SWITCH_PIN
#define GPIO_OUTPUT_PIN_SEL (1ULL << GPIO_OUTPUT_IO_10)

void app_main(void)
{

    /* Configure the peripheral according to the LED type */
    configure_led();

    uint32_t pin_state = 0;

    while (1) {
        // for(int i = 0; i < 10; i++) {
        //     ESP_LOGI(TAG, "Turning the LED %s!", s_led_state == true ? "ON" : "OFF");
        //     blink_led();
        //     /* Toggle the LED state */
        //     s_led_state = !s_led_state;
        //     vTaskDelay(CONFIG_BLINK_PERIOD / portTICK_PERIOD_MS);
        // }
        
        // ESP_LOGI(TAG, "Entering deep sleep, the current should drop soon.");
            // esp_deep_sleep(10000000);


        ESP_LOGI(TAG, "Turning ON/OFF the MOSFET.");
        pin_state = !pin_state; // zamienia 0 na 1 i 1 na 0
        gpio_set_level(GPIO_OUTPUT_IO_10, pin_state);

        vTaskDelay(pdMS_TO_TICKS(1000)); // przerwa 1000 ms (1 sekunda)
    }
}
