/* SPDX-License-Identifier: GPL-3.0-or-later */

#include <loconet.h>
#include <loconet_esp32.h>

#define REPORT_EVERY_MS 10000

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
static LocoNetEsp32 *esp32;

static void report(void) {
    const LocoNetEsp32Timing timing = loconet_esp32_timing(esp32);
    Serial.printf(
        "within a bit: %lu, within 1 ms: %lu, over 1 ms: %lu, worst: %lu us, overflows: %lu\n",
        (unsigned long)timing.within_bit,
        (unsigned long)timing.within_ms,
        (unsigned long)timing.over_ms,
        (unsigned long)timing.worst_late_us,
        (unsigned long)timing.rx_overflows
    );
}

void setup() {
    Serial.begin(115200);
    const LocoNetConfig config = {};
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &loconet_esp32_config, &esp32));
}

void loop() {
    delay(REPORT_EVERY_MS);
    report();
}
