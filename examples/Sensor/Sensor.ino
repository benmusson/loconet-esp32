/* SPDX-License-Identifier: GPL-3.0-or-later */

#include <loconet.h>
#include <loconet_esp32.h>

#define SENSOR_COUNT 2
#define FIRST_SENSOR_ADDRESS 1
#define POLL_PERIOD_MS 20

static const int sensor_pins[SENSOR_COUNT] = {25, 26};

static const LocoNetEsp32Config loconet_esp32_config = {
    .uart_port = UART_NUM_1,
    .tx_pin = 5,
    .rx_pin = 4,
    .tx_invert = true,
    .rx_invert = false,
};

static LocoNet loconet;
static LocoNetInputState states[SENSOR_COUNT];

static LocoNetInputState read_sensor(const int pin) {
    return digitalRead(pin) == LOW ? LOCONET_INPUT_STATE_ON : LOCONET_INPUT_STATE_OFF;
}

static void report_sensor(const uint16_t address, const LocoNetInputState state) {
    const LocoNetMessageInputReport report = {
        .address = address,
        .source = LOCONET_INPUT_SOURCE_AUX,
        .state = state,
    };
    LocoNetMessageRaw message;
    loconet_message_input_report_encode(&report, &message);
    if (loconet_send(&loconet, &message) == LOCONET_SEND_QUEUED) Serial.printf("Sensor %u reported\n", address);
}

void setup() {
    Serial.begin(115200);
    LocoNetEsp32 *esp32;
    const LocoNetConfig config = {.on_message = NULL};
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32));
    for (int i = 0; i < SENSOR_COUNT; i++) {
        pinMode(sensor_pins[i], INPUT_PULLUP);
        states[i] = read_sensor(sensor_pins[i]);
        report_sensor(FIRST_SENSOR_ADDRESS + i, states[i]);
    }
}

void loop() {
    for (int i = 0; i < SENSOR_COUNT; i++) {
        const LocoNetInputState state = read_sensor(sensor_pins[i]);
        if (state != states[i]) report_sensor(FIRST_SENSOR_ADDRESS + i, state);
        states[i] = state;
    }
    delay(POLL_PERIOD_MS);
}
