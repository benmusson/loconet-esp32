/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "esp_log.h"
#include "loconet.h"
#include "loconet_esp32.h"

static const char *TAG = "loconet-monitor";

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
};

static LocoNet loconet;

static bool log_loco_speed(const LocoNetMessageRaw *message) {
    LocoNetMessageLocoSpeed speed;
    if (!loconet_message_loco_speed_decode(message, &speed)) return false;
    ESP_LOGI(TAG, "Slot: %u, Speed: %u", speed.slot, speed.speed);
    return true;
}

static bool log_switch_request(const LocoNetMessageRaw *message) {
    LocoNetMessageSwitchRequest request;
    if (!loconet_message_switch_request_decode(message, &request)) return false;
    ESP_LOGI(TAG,
             "Switch: %u, Direction: %s, Output: %s",
             request.address,
             request.direction == LOCONET_SWITCH_DIRECTION_CLOSED ? "closed" : "thrown",
             request.output == LOCONET_SWITCH_OUTPUT_ON ? "on" : "off");
    return true;
}

static bool log_input_report(const LocoNetMessageRaw *message) {
    LocoNetMessageInputReport report;
    if (!loconet_message_input_report_decode(message, &report)) return false;
    ESP_LOGI(TAG,
             "Input: %u, Source: %s, State: %s",
             report.address,
             report.source == LOCONET_INPUT_SOURCE_SWITCH ? "switch" : "aux",
             report.state == LOCONET_INPUT_STATE_ON ? "on" : "off");
    return true;
}

static void log_other(const LocoNetMessageRaw *message) {
    ESP_LOGI(TAG, "%s:", loconet_opcode_to_string(loconet_message_raw_opcode(message)));
    ESP_LOG_BUFFER_HEX(TAG, message->data, message->size);
}

static void on_message(void *ctx, const LocoNetMessageRaw *message) {
    (void)ctx;
    if (log_loco_speed(message) || log_switch_request(message) || log_input_report(message)) return;
    log_other(message);
}

void app_main(void) {
    LocoNetEsp32 *esp32;
    const LocoNetConfig config = {.on_message = on_message};
    loconet_init(&loconet, &config);
    const esp_err_t err = loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32);
    if (err != ESP_OK) ESP_LOGE(TAG, "LocoNet failed to start: %s", esp_err_to_name(err));
}
