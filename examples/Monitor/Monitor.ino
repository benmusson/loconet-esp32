/* SPDX-License-Identifier: GPL-3.0-or-later */

#include <loconet.h>
#include <loconet_esp32.h>

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
};

static LocoNet loconet;

static bool print_loco_speed(const LocoNetMessageRaw *message) {
    LocoNetMessageLocoSpeed speed;
    if (!loconet_message_loco_speed_decode(message, &speed)) return false;
    Serial.printf("Slot: %u, Speed: %u\n", speed.slot, speed.speed);
    return true;
}

static bool print_switch_request(const LocoNetMessageRaw *message) {
    LocoNetMessageSwitchRequest request;
    if (!loconet_message_switch_request_decode(message, &request)) return false;
    Serial.printf(
        "Switch: %u, Direction: %s, Output: %s\n",
        request.address,
        request.direction == LOCONET_SWITCH_DIRECTION_CLOSED ? "closed" : "thrown",
        request.output == LOCONET_SWITCH_OUTPUT_ON ? "on" : "off"
    );
    return true;
}

static bool print_input_report(const LocoNetMessageRaw *message) {
    LocoNetMessageInputReport report;
    if (!loconet_message_input_report_decode(message, &report)) return false;
    Serial.printf(
        "Input: %u, Source: %s, State: %s\n",
        report.address,
        report.source == LOCONET_INPUT_SOURCE_SWITCH ? "switch" : "aux",
        report.state == LOCONET_INPUT_STATE_ON ? "on" : "off"
    );
    return true;
}

static void print_other(const LocoNetMessageRaw *message) {
    Serial.printf("%s:", loconet_opcode_to_string(loconet_message_raw_opcode(message)));
    for (uint8_t i = 0; i < message->size; i++) Serial.printf(" %02x", message->data[i]);
    Serial.println();
}

static void on_message(void *ctx, const LocoNetMessageRaw *message) {
    (void)ctx;
    if (print_loco_speed(message) || print_switch_request(message) || print_input_report(message)) return;
    print_other(message);
}

void setup() {
    Serial.begin(115200);
    LocoNetEsp32 *esp32;
    const LocoNetConfig config = {.on_message = on_message};
    loconet_init(&loconet, &config);
    const esp_err_t err = loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32);
    if (err != ESP_OK) Serial.printf("LocoNet failed to start: %s\n", esp_err_to_name(err));
}

void loop() {
}
