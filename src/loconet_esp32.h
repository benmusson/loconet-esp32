#ifndef LOCONET_ESP32_H
#define LOCONET_ESP32_H

#include "driver/uart.h"

#include "loconet.h"

typedef struct LocoNetUartConfig {
    uart_port_t uart_port;
    uint8_t tx_pin;
    uint8_t rx_pin;
    bool tx_invert;
    bool rx_invert;
} LocoNetUartConfig ;

typedef struct LocoNetUartStats {
    uint32_t tx_packets;        // sent and verified by echo
    uint32_t tx_failed;         // gave up (see LocoNetSendStatus)
    uint32_t collisions;        // echo mismatches (each retried)
    uint32_t rx_bad_checksum;
} LocoNetUartStats ;

typedef struct LocoNetUartInterface LocoNetUartInterface;
typedef struct LocoNetUartInterface *LocoNetUartInterfaceHandle;
typedef void (*LocoNetUartMessageCallback)(LocoNetUartInterfaceHandle handle, LocoNetMessageRaw *message);

LocoNetUartInterfaceHandle loconet_uart_handle_new(LocoNetUartConfig *uart_config);
QueueHandle_t *loconet_uart_queue_get(LocoNetUartInterfaceHandle handle);
LocoNetUartConfig *loconet_uart_config_get(LocoNetUartInterfaceHandle handle);

// Start the UART and its event task. Sending (loconet_message_send) waits for the bus
// to be idle, then verifies the echo and retries on collision; don't call it from the
// read callback, which runs on the UART event task.
LocoNetUartInterfaceHandle loconet_uart_start(LocoNetUartConfig uart_config);
void loconet_uart_stop(LocoNetUartInterfaceHandle handle);

void loconet_uart_stats_get(LocoNetUartInterfaceHandle handle, LocoNetUartStats *stats);

#endif /* !LOCONET_ESP32_H */
