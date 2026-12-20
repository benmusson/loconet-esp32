/* SPDX-License-Identifier: GPL-3.0-or-later */

/**
 * @file loconet_esp32.h
 * @brief The ESP32 port for loconet-c.
 *
 * The port drives the LocoNet line through a UART, watches the receive pin with an edge interrupt, and
 * times the bus with an esp_timer. One task reports every port event, and the LocoNet callbacks run on it.
 */

#ifndef LOCONET_ESP32_H
#define LOCONET_ESP32_H

#include <stdbool.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "loconet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The UART and pins connected to the LocoNet line. */
typedef struct LocoNetEsp32Config {
    uart_port_t uart_port;
    int tx_pin;
    int rx_pin;
    /** @brief The board's transmit driver inverts, as an open-collector transistor does. */
    bool tx_invert;
    /** @brief The board's receive circuit inverts. */
    bool rx_invert;
} LocoNetEsp32Config;

/** @brief A running ESP32 port. Its fields are private. */
typedef struct LocoNetEsp32 LocoNetEsp32;

/**
 * @brief Start the port and attach it to a LocoNet connection.
 * @param loconet The connection, set up with loconet_init(). It must outlive the port.
 * @param config  The UART and pins. Copied, so it may be a temporary.
 * @param out     Receives the port.
 * @return ESP_OK, or the error from the step that failed. Nothing is left running on failure.
 */
esp_err_t loconet_esp32_attach(LocoNet *loconet, const LocoNetEsp32Config *config, LocoNetEsp32 **out);

/**
 * @brief Stop the port and free everything loconet_esp32_attach() created. Queued messages end with
 *        LOCONET_TRANSMIT_CANCELLED. Don't call it from a LocoNet callback.
 * @param esp32 The port.
 */
void loconet_esp32_detach(LocoNetEsp32 *esp32);

#ifdef __cplusplus
}
#endif

#endif
