/* SPDX-License-Identifier: GPL-3.0-or-later */

#include <loconet.h>
#include <loconet_esp32.h>

#define SWITCH_ADDRESS 1
#define TOGGLE_PERIOD_MS 2000
#define SWITCH_PULSE_MS 200

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
};

static LocoNet loconet;
static LocoNetSwitchDirection next_direction = LOCONET_SWITCH_DIRECTION_CLOSED;

static void on_transmitted(void *ctx, const LocoNetMessageRaw *message, const LocoNetTransmitResult result) {
    (void)ctx;
    (void)message;
    Serial.printf("Switch request: %s\n", loconet_transmit_result_name(result));
}

static void send_switch_request(const LocoNetSwitchDirection direction, const LocoNetSwitchOutput output) {
    const LocoNetMessageSwitchRequest request = {
        .address = SWITCH_ADDRESS,
        .direction = direction,
        .output = output,
    };
    LocoNetMessageRaw message;
    loconet_message_switch_request_encode(&request, &message);
    const LocoNetSendResult result = loconet_send(&loconet, &message);
    if (result != LOCONET_SEND_QUEUED) Serial.printf("Not queued: %s\n", loconet_send_result_name(result));
}

static void set_switch(const LocoNetSwitchDirection direction) {
    send_switch_request(direction, LOCONET_SWITCH_OUTPUT_ON);
    delay(SWITCH_PULSE_MS);
    send_switch_request(direction, LOCONET_SWITCH_OUTPUT_OFF);
}

static LocoNetSwitchDirection other_direction(const LocoNetSwitchDirection direction) {
    return direction == LOCONET_SWITCH_DIRECTION_CLOSED ? LOCONET_SWITCH_DIRECTION_THROWN
                                                        : LOCONET_SWITCH_DIRECTION_CLOSED;
}

void setup() {
    Serial.begin(115200);
    LocoNetEsp32 *esp32;
    const LocoNetConfig config = {.on_transmitted = on_transmitted};
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32));
}

void loop() {
    set_switch(next_direction);
    delay(TOGGLE_PERIOD_MS);
    next_direction = other_direction(next_direction);
}
