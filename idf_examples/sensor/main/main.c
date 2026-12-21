/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "loconet.h"
#include "loconet_esp32.h"

#define SENSOR_COUNT 2
#define FIRST_SENSOR_ADDRESS 1
#define POLL_PERIOD_MS 20

static const char *TAG = "sensor";

static const int sensor_pins[SENSOR_COUNT] = {25, 26};

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
};

static LocoNet loconet;

static void configure_sensor_pin(const int pin) {
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
}

static LocoNetInputState read_sensor(const int pin) {
    return gpio_get_level(pin) == 0 ? LOCONET_INPUT_STATE_ON : LOCONET_INPUT_STATE_OFF;
}

static void report_sensor(const uint16_t address, const LocoNetInputState state) {
    const LocoNetMessageInputReport report = {
        .address = address,
        .source = LOCONET_INPUT_SOURCE_AUX,
        .state = state,
    };
    LocoNetMessageRaw message;
    loconet_message_input_report_encode(&report, &message);
    if (loconet_send(&loconet, &message) == LOCONET_SEND_QUEUED) ESP_LOGI(TAG, "Sensor %u reported", address);
}

void app_main(void) {
    LocoNetEsp32 *esp32;
    LocoNetInputState states[SENSOR_COUNT];
    const LocoNetConfig config = {.on_message = NULL};
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32));
    for (int i = 0; i < SENSOR_COUNT; i++) {
        configure_sensor_pin(sensor_pins[i]);
        states[i] = read_sensor(sensor_pins[i]);
        report_sensor(FIRST_SENSOR_ADDRESS + i, states[i]);
    }
    for (;;) {
        for (int i = 0; i < SENSOR_COUNT; i++) {
            const LocoNetInputState state = read_sensor(sensor_pins[i]);
            if (state != states[i]) report_sensor(FIRST_SENSOR_ADDRESS + i, state);
            states[i] = state;
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_PERIOD_MS));
    }
}
