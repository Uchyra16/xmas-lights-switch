#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include <time.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"

#define GPIO_OUTPUT_IO_10   CONFIG_SWITCH_PIN
#define GPIO_OUTPUT_PIN_SEL (1ULL << GPIO_OUTPUT_IO_10)
#define GPIO_BUTTON_IO      GPIO_NUM_3
#define GPIO_BUTTON_PIN_SEL (1ULL << GPIO_BUTTON_IO)

/* Survives deep sleep in RTC memory */ 
RTC_DATA_ATTR static bool s_light_on = false;


/* FreeRTOS event group to signal when we are connected*/
static EventGroupHandle_t s_wifi_event_group;

/* The event group allows multiple bits for each event, but we only care about two events:
 * - we are connected to the AP with an IP
 * - we failed to connect after the maximum amount of retries */
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
static int s_retry_num = 0;

static const char *TAG = "example";

static void configure_gpio(void)
{
    // MOSFET
    gpio_config_t out_conf = {
        .pin_bit_mask = GPIO_OUTPUT_PIN_SEL,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&out_conf);

    // BUTTON
    gpio_config_t btn_conf = {
        .pin_bit_mask = GPIO_BUTTON_PIN_SEL,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&btn_conf);

    // Keep pull-up in deep-sleep mode
    gpio_sleep_set_pull_mode(GPIO_BUTTON_IO, GPIO_PULLUP_ONLY);
}

static bool s_wifi_stopping = false;

static void event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_wifi_stopping) {
            return; // Deliberate wifi stoppage do not try again
        }
        if (s_retry_num < CONFIG_ESP_MAXIMUM_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "retry to connect to the AP");
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        ESP_LOGI(TAG,"connect to the AP fail");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());

    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = CONFIG_ESP_WIFI_SSID,
            .password = CONFIG_ESP_WIFI_PASSWORD,
            /* Authmode threshold resets to WPA2 as default if auth mode threshold equals WIFI_AUTH_OPEN
             * and password matches WPA2 standards (password len => 8).
             * If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
             * to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
             * WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
             */
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
#ifdef CONFIG_ESP_WIFI_WPA3_COMPATIBLE_SUPPORT
            .disable_wpa3_compatible_mode = 0,
#endif
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA) );
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config) );
    ESP_ERROR_CHECK(esp_wifi_start() );

    ESP_LOGI(TAG, "wifi_init_sta finished.");

    /* Waiting until either the connection is established (WIFI_CONNECTED_BIT) or connection failed for the maximum
     * number of re-tries (WIFI_FAIL_BIT). The bits are set by event_handler() (see above) */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

    /* xEventGroupWaitBits() returns the bits before the call returned, hence we can test which event actually
     * happened. */
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "connected to ap SSID:%s", CONFIG_ESP_WIFI_SSID);
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGI(TAG, "Failed to connect to SSID:%", CONFIG_ESP_WIFI_SSID);
    } else {
        ESP_LOGE(TAG, "UNEXPECTED EVENT");
    }
}

static void wifi_deinit_sta(void)
{
    s_wifi_stopping = true;
    esp_wifi_stop();
    esp_wifi_deinit();
}

static void sync_time_from_ntp(void)
{
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_netif_sntp_init(&config);

    if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(10000)) != ESP_OK) {
        ESP_LOGE(TAG, "Couldn't sync time fron the sntp server.");
    } else {
        time_t now;
        struct tm timeinfo;
        char strftime_buf[64];

        time(&now);
        localtime_r(&now, &timeinfo);
        strftime(strftime_buf, sizeof(strftime_buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
        ESP_LOGI(TAG, "Current time SNTP: %s", strftime_buf);
    }

    esp_netif_sntp_deinit();
}

#define SCHEDULE_ON_HOUR   16
#define SCHEDULE_ON_MIN    0
#define SCHEDULE_OFF_HOUR  23
#define SCHEDULE_OFF_MIN   0

typedef struct {
    bool should_be_on;
    uint64_t sleep_seconds;
} schedule_result_t;

static schedule_result_t evaluate_schedule(time_t now)
{
    struct tm t;
    localtime_r(&now, &t);

    int now_sec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    int on_sec  = SCHEDULE_ON_HOUR * 3600 + SCHEDULE_ON_MIN * 60;
    int off_sec = SCHEDULE_OFF_HOUR * 3600 + SCHEDULE_OFF_MIN * 60;

    bool is_on;
    if (on_sec < off_sec) {
        is_on = (now_sec >= on_sec && now_sec < off_sec);
    } else {
        is_on = (now_sec >= on_sec || now_sec < off_sec);
    }

    int target_sec = is_on ? off_sec : on_sec;
    int diff_sec = target_sec - now_sec;
    if (diff_sec <= 0) {
        diff_sec += 24 * 3600; 
    }

    schedule_result_t res = {
        .should_be_on  = is_on,
        .sleep_seconds = (uint64_t)diff_sec + 2,
    };
    return res;
}

void app_main(void)
{
     uint32_t wakeup_causes = esp_sleep_get_wakeup_causes();

    // Set the time zone
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();

    gpio_hold_dis(GPIO_OUTPUT_IO_10);
    configure_gpio();

    if (wakeup_causes & BIT(ESP_SLEEP_WAKEUP_GPIO)) { 
        s_light_on = !s_light_on;
        ESP_LOGI(TAG, "Button, manual switch: %s", s_light_on ? "ON" : "OFF");

        gpio_set_level(GPIO_OUTPUT_IO_10, s_light_on ? 1 : 0);

        // Debouncing
        vTaskDelay(pdMS_TO_TICKS(50));
        while (gpio_get_level(GPIO_BUTTON_IO) == 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        vTaskDelay(pdMS_TO_TICKS(50));

    } else {
        // Provision or timer expired
        esp_err_t ret = nvs_flash_init();
        if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            ESP_ERROR_CHECK(nvs_flash_erase());
            ret = nvs_flash_init();
        }
        ESP_ERROR_CHECK(ret);

        if (CONFIG_LOG_MAXIMUM_LEVEL > CONFIG_LOG_DEFAULT_LEVEL) {
            esp_log_level_set("wifi", CONFIG_LOG_MAXIMUM_LEVEL);
        }

        ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");
        wifi_init_sta();
        sync_time_from_ntp();
        wifi_deinit_sta();

        schedule_result_t sched = evaluate_schedule(time(NULL));
        s_light_on = sched.should_be_on;
        gpio_set_level(GPIO_OUTPUT_IO_10, s_light_on ? 1 : 0);
    }

    schedule_result_t next_sched = evaluate_schedule(time(NULL));
    ESP_LOGI(TAG, "State: %s, sleeping for %llu s", s_light_on ? "ON" : "OFF", next_sched.sleep_seconds);

    gpio_hold_en(GPIO_OUTPUT_IO_10);
    gpio_deep_sleep_hold_en();

    ESP_ERROR_CHECK(esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(
        GPIO_BUTTON_PIN_SEL,
        ESP_GPIO_WAKEUP_GPIO_LOW
    ));
    ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(next_sched.sleep_seconds * 1000000ULL));

    esp_deep_sleep_start();
}
