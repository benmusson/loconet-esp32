/* SPDX-License-Identifier: GPL-3.0-or-later */

/**
 * @file loconet_esp32.h
 * @brief The ESP32 port for loconet-c.
 *
 * The port drives the LocoNet line through a UART, watches the receive pin with an edge interrupt, and
 * times the bus with an esp_timer dispatched from its interrupt. One task reports every port event, and the
 * LocoNet callbacks run on it. The task sets up the UART and the receive-pin interrupt itself, so their
 * interrupts run on the task's core.
 */

#ifndef LOCONET_ESP32_H
#define LOCONET_ESP32_H

#include <stdbool.h>
#include <stdint.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "loconet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The task priority used when the config leaves it 0: above lwIP's task (18), below esp_timer's. */
#define LOCONET_ESP32_DEFAULT_PRIORITY 19

/** @brief The task stack size, in bytes, used when the config leaves it 0. */
#define LOCONET_ESP32_DEFAULT_STACK_SIZE 4096

/** @brief Where the port's task runs. */
typedef enum LocoNetEsp32Core {
    /** @brief Core 1 on a dual-core chip, away from Wi-Fi and Bluetooth on core 0; core 0 on a single-core chip. */
    LOCONET_ESP32_CORE_DEFAULT = 0,
    LOCONET_ESP32_CORE_0,
    LOCONET_ESP32_CORE_1,
    /** @brief Either core, as the scheduler chooses. Interrupts run on the core that starts the task. */
    LOCONET_ESP32_CORE_ANY,
} LocoNetEsp32Core;

/** @brief The port's task. A field left 0 takes its default. */
typedef struct LocoNetEsp32Task {
    LocoNetEsp32Core core;
    /** @brief The FreeRTOS priority; LOCONET_ESP32_DEFAULT_PRIORITY when 0. */
    uint8_t priority;
    /** @brief The stack size in bytes; LOCONET_ESP32_DEFAULT_STACK_SIZE when 0. */
    uint32_t stack_size;
} LocoNetEsp32Task;

/** @brief The UART and pins connected to the LocoNet line, and the port's task. */
typedef struct LocoNetEsp32Config {
    uart_port_t uart_port;
    int tx_pin;
    int rx_pin;
    /** @brief The board's transmit driver inverts, as an open-collector transistor does. */
    bool tx_invert;
    /** @brief The board's receive circuit inverts. */
    bool rx_invert;
    /** @brief Leave it out for the defaults. */
    LocoNetEsp32Task task;
} LocoNetEsp32Config;

/** @brief How the port has kept time since it started. */
typedef struct LocoNetEsp32Timing {
    /** @brief Timed wake-ups that ran within one bit time (60 µs) of when they were due. */
    uint32_t within_bit;
    /** @brief Timed wake-ups that ran more than one bit time late, but within 1 ms. */
    uint32_t within_ms;
    /** @brief Timed wake-ups that ran more than 1 ms late. */
    uint32_t over_ms;
    /** @brief The latest any timed wake-up ran, in microseconds. */
    uint32_t worst_late_us;
    /** @brief Times received bytes were lost because the UART's buffer was full. */
    uint32_t rx_overflows;
} LocoNetEsp32Timing;

/** @brief A running ESP32 port. Its fields are private. */
typedef struct LocoNetEsp32 LocoNetEsp32;

/**
 * @brief Start the port and attach it to a LocoNet connection. Logs a warning for each setting known to hurt
 *        the bus timing.
 * @param loconet The connection, set up with loconet_init(). It must outlive the port.
 * @param config  The UART, pins and task. Copied, so it may be a temporary.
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

/**
 * @brief Read how the port has kept time since it started. Safe from any task.
 * @param esp32 The port.
 * @return The counts so far.
 */
LocoNetEsp32Timing loconet_esp32_timing(LocoNetEsp32 *esp32);

#ifdef __cplusplus
}
#endif

#endif
