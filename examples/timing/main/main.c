/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "loconet.h"
#include "loconet_esp32.h"

#define REPORT_EVERY_MS 10000

static const char *TAG = "loconet-timing";

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
    .task = {
        .core = LOCONET_ESP32_CORE_1,
        .priority = 20,
        .stack_size = 6144,
    },
};

static LocoNet loconet;

static void report(LocoNetEsp32 *esp32) {
    const LocoNetEsp32Timing timing = loconet_esp32_timing(esp32);
    ESP_LOGI(
        TAG,
        "within a bit: %lu, within 1 ms: %lu, over 1 ms: %lu, worst: %lu us, overflows: %lu",
        (unsigned long)timing.within_bit,
        (unsigned long)timing.within_ms,
        (unsigned long)timing.over_ms,
        (unsigned long)timing.worst_late_us,
        (unsigned long)timing.rx_overflows
    );
}

void app_main(void) {
    LocoNetEsp32 *esp32;
    const LocoNetConfig config = {0};
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32));
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(REPORT_EVERY_MS));
        report(esp32);
    }
}
