#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

#include "loconet_esp32.h"

#define LOCONET_BUFFER_SIZE (1024)
#define LOCONET_READ_BUFFER_SIZE (LOCONET_BUFFER_SIZE)
#define LOCONET_UART_BUFFER_SIZE (LOCONET_BUFFER_SIZE * 2)
#define LOCONET_UART_TASK_SIZE (1024 * 4)
#define LOCONET_UART_QUEUE_SIZE 20

// Receive timeout in symbols: deliver bytes ~2 byte-times after the line goes quiet,
// so our echo comes back promptly.
#define LOCONET_RX_TIMEOUT_SYMBOLS 3

// LocoNet transmit timing (LocoNet PE spec):
//   carrier detect backoff: line idle for 20 bit times (1200 us) before transmitting,
//   plus a priority delay; we use a random 0..360 us (0..6 bit times) like a throttle.
#define LOCONET_CD_BACKOFF_US       1200
#define LOCONET_PRIORITY_DELAY_US   360
#define LOCONET_IDLE_WAIT_MAX_US    (1000 * 1000)
#define LOCONET_SEND_ATTEMPTS       5
#define LOCONET_BYTE_TIME_US        600     // 10 bits at 16667 baud

static const char *TAG = "loconet_uart_events";

typedef enum {
    TX_IDLE,
    TX_PENDING,     // waiting for our echo
    TX_ECHO_OK,
    TX_ECHO_MISMATCH,
} tx_state_t;

typedef struct LocoNetUartInterface {
    LocoNetMessageCallback read_callback;
    LocoNetMessageCallback write_callback;
    LocoNetMessageSendImpl send;
    LocoNetUartConfig uart_config;
    QueueHandle_t uart_queue;
    TaskHandle_t task_handle;

    LocoNetFramer framer;

    // Transmit/echo state shared between the sending task and the UART event task.
    SemaphoreHandle_t tx_mutex;
    SemaphoreHandle_t echo_done;
    portMUX_TYPE tx_lock;
    tx_state_t tx_state;
    uint8_t tx_buf[LOCONET_IO_BUFFER_SIZE];
    uint8_t tx_len;
    uint8_t tx_matched;

    LocoNetUartStats stats;
} LocoNetUartInterface ;

static LocoNetSendStatus loconet_uart_message_send(LocoNetUartInterfaceHandle handle, LocoNetMessageRaw *message);

static uart_config_t loconet_esp32_uart_config = {
    .baud_rate = LOCONET_BAUD_RATE,
    .data_bits = UART_DATA_8_BITS,
    .parity = UART_PARITY_DISABLE,
    .stop_bits = UART_STOP_BITS_1,
    .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    .rx_flow_ctrl_thresh = 122,
};

LocoNetUartInterfaceHandle loconet_uart_handle_new(LocoNetUartConfig *uart_config) {
    LocoNetUartInterfaceHandle handle = calloc(1, sizeof(LocoNetUartInterface));

    handle->uart_config = *uart_config;
    handle->send = (LocoNetMessageSendImpl)loconet_uart_message_send;
    handle->tx_mutex = xSemaphoreCreateMutex();
    handle->echo_done = xSemaphoreCreateBinary();
    portMUX_INITIALIZE(&handle->tx_lock);
    handle->tx_state = TX_IDLE;
    loconet_framer_reset(&handle->framer);

    return handle;
}

LocoNetUartConfig *loconet_uart_config_get(LocoNetUartInterfaceHandle handle) {
    return &(handle->uart_config);
}

QueueHandle_t *loconet_uart_queue_get(LocoNetUartInterfaceHandle handle) {
    return &(handle->uart_queue);
}

static TaskHandle_t *loconet_uart_task_handle_get(LocoNetUartInterfaceHandle handle) {
    return &(handle->task_handle);
}

void loconet_uart_stats_get(LocoNetUartInterfaceHandle handle, LocoNetUartStats *stats) {
    taskENTER_CRITICAL(&handle->tx_lock);
    *stats = handle->stats;
    taskEXIT_CRITICAL(&handle->tx_lock);
}

static void loconet_uart_event_task(void *pvParameters);
LocoNetUartInterfaceHandle loconet_uart_start(LocoNetUartConfig uart_config) {

    ESP_LOGI(TAG, "Starting LocoNet interface on UART%d", uart_config.uart_port);

    LocoNetUartInterfaceHandle handle = loconet_uart_handle_new(&uart_config);
    QueueHandle_t *queue = loconet_uart_queue_get(handle);
    TaskHandle_t *task_handle = loconet_uart_task_handle_get(handle);

    // Install UART driver using an event queue
    ESP_ERROR_CHECK(uart_driver_install(uart_config.uart_port, LOCONET_UART_BUFFER_SIZE, LOCONET_UART_BUFFER_SIZE, LOCONET_UART_QUEUE_SIZE, queue, 0));
    ESP_ERROR_CHECK(uart_param_config(uart_config.uart_port, &loconet_esp32_uart_config));
    ESP_ERROR_CHECK(uart_set_pin(uart_config.uart_port, uart_config.tx_pin, uart_config.rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    if (uart_config.tx_invert) ESP_ERROR_CHECK(uart_set_line_inverse(uart_config.uart_port, UART_SIGNAL_TXD_INV));
    if (uart_config.rx_invert) ESP_ERROR_CHECK(uart_set_line_inverse(uart_config.uart_port, UART_SIGNAL_RXD_INV));

    // Normal UART mode: we hear our own transmission on RX and compare it to what we
    // sent to detect collisions. (RS485 half-duplex mode flushes RX after every send,
    // which would discard the echo.)
    ESP_ERROR_CHECK(uart_set_rx_timeout(uart_config.uart_port, LOCONET_RX_TIMEOUT_SYMBOLS));

    char task_name[20];
    snprintf(task_name, 20, "loconet_uart_%d", uart_config.uart_port);
    xTaskCreate(loconet_uart_event_task, task_name, LOCONET_UART_TASK_SIZE, handle, 12, task_handle);

    return handle;
}

void loconet_uart_stop(LocoNetUartInterfaceHandle handle) {
    ESP_LOGI(TAG, "Stopping LocoNet event task for UART%d", loconet_uart_config_get(handle)->uart_port);
    vTaskDelete(*loconet_uart_task_handle_get(handle));
    uart_driver_delete(loconet_uart_config_get(handle)->uart_port);
}

/* ---------- transmit ---------- */

// The line idles high (mark) on the UART side. Wait until it has been high for the
// carrier-detect backoff plus a random priority delay. Busy-waits: a packet is short.
static bool loconet_uart_wait_idle(LocoNetUartInterfaceHandle handle) {
    const int rx_pin = handle->uart_config.rx_pin;
    const bool idle_level = !handle->uart_config.rx_invert;
    const int64_t required = LOCONET_CD_BACKOFF_US + (esp_random() % (LOCONET_PRIORITY_DELAY_US + 1));
    const int64_t start = esp_timer_get_time();
    int64_t idle_since = start;

    for (;;) {
        const int64_t now = esp_timer_get_time();
        if (gpio_get_level(rx_pin) != idle_level) {
            idle_since = now;
        }
        if (now - idle_since >= required) return true;
        if (now - start >= LOCONET_IDLE_WAIT_MAX_US) return false;

        if (now - idle_since > 5000) {
            vTaskDelay(1);              // bus busy for a while: let other tasks run
        } else {
            esp_rom_delay_us(10);
        }
    }
}

static LocoNetSendStatus loconet_uart_send_once(LocoNetUartInterfaceHandle handle, const LocoNetMessageRaw *message) {
    const uart_port_t port = handle->uart_config.uart_port;

    if (!loconet_uart_wait_idle(handle)) return LOCONET_SEND_BUSY;

    taskENTER_CRITICAL(&handle->tx_lock);
    memcpy(handle->tx_buf, message->data, message->size);
    handle->tx_len = message->size;
    handle->tx_matched = 0;
    handle->tx_state = TX_PENDING;
    taskEXIT_CRITICAL(&handle->tx_lock);
    xSemaphoreTake(handle->echo_done, 0);   // clear any stale signal

    if (uart_write_bytes(port, message->data, message->size) != message->size) {
        taskENTER_CRITICAL(&handle->tx_lock);
        handle->tx_state = TX_IDLE;
        taskEXIT_CRITICAL(&handle->tx_lock);
        return LOCONET_SEND_ERROR;
    }

    // Echo arrives after the bytes are on the wire plus the RX timeout.
    const uint32_t timeout_ms = (message->size * LOCONET_BYTE_TIME_US) / 1000 + 30;
    const bool signalled = xSemaphoreTake(handle->echo_done, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;

    taskENTER_CRITICAL(&handle->tx_lock);
    const tx_state_t result = handle->tx_state;
    handle->tx_state = TX_IDLE;
    taskEXIT_CRITICAL(&handle->tx_lock);

    if (signalled && result == TX_ECHO_OK) return LOCONET_SEND_OK;
    if (signalled && result == TX_ECHO_MISMATCH) return LOCONET_SEND_COLLISION;
    return LOCONET_SEND_NO_ECHO;
}

static LocoNetSendStatus loconet_uart_message_send(LocoNetUartInterfaceHandle handle, LocoNetMessageRaw *message) {
    if (message->size < 2 || message->size > LOCONET_IO_BUFFER_SIZE || !(message->data[0] & LOCONET_MASK_ANY_OPCODE)) {
        return LOCONET_SEND_ERROR;
    }

    LocoNetSendStatus status = LOCONET_SEND_ERROR;
    xSemaphoreTake(handle->tx_mutex, portMAX_DELAY);
    for (int attempt = 0; attempt < LOCONET_SEND_ATTEMPTS; attempt++) {
        status = loconet_uart_send_once(handle, message);
        if (status != LOCONET_SEND_COLLISION) break;

        taskENTER_CRITICAL(&handle->tx_lock);
        handle->stats.collisions++;
        taskEXIT_CRITICAL(&handle->tx_lock);
        ESP_LOGD(TAG, "Collision sending 0x%02X (attempt %d)", message->data[0], attempt + 1);
        // Random backoff before retrying so colliding senders don't collide again.
        vTaskDelay(pdMS_TO_TICKS(2 + esp_random() % 10));
    }
    xSemaphoreGive(handle->tx_mutex);

    taskENTER_CRITICAL(&handle->tx_lock);
    if (status == LOCONET_SEND_OK) handle->stats.tx_packets++;
    else handle->stats.tx_failed++;
    taskEXIT_CRITICAL(&handle->tx_lock);

    if (status == LOCONET_SEND_OK) {
        if (handle->write_callback) handle->write_callback((LocoNetInterfaceHandle)handle, message);
    } else {
        ESP_LOGW(TAG, "Send of 0x%02X failed: %s", message->data[0], loconet_send_status_to_string(status));
    }
    return status;
}

/* ---------- receive ---------- */

static void loconet_uart_message_received(LocoNetUartInterfaceHandle handle, LocoNetMessageRaw *message) {
    if (loconet_message_raw_verify_checksum(message) == LOCONET_CHECKSUM_BAD) {
        taskENTER_CRITICAL(&handle->tx_lock);
        handle->stats.rx_bad_checksum++;
        taskEXIT_CRITICAL(&handle->tx_lock);
        ESP_LOGW(TAG, "Received a message that failed checksum validation:");
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, message->data, message->size, ESP_LOG_WARN);
        return;
    }

    if (handle->read_callback) {
        handle->read_callback((LocoNetInterfaceHandle)handle, message);
    }
}

// Returns true if the byte was our own echo (consumed). On a mismatch the byte is
// not consumed: it may be the start of someone else's packet.
static bool loconet_uart_check_echo(LocoNetUartInterfaceHandle handle, uint8_t byte) {
    bool consumed = false;
    bool signal = false;

    taskENTER_CRITICAL(&handle->tx_lock);
    if (handle->tx_state == TX_PENDING) {
        if (byte == handle->tx_buf[handle->tx_matched]) {
            consumed = true;
            if (++handle->tx_matched == handle->tx_len) {
                handle->tx_state = TX_ECHO_OK;
                signal = true;
            }
        } else {
            handle->tx_state = TX_ECHO_MISMATCH;
            signal = true;
        }
    }
    taskEXIT_CRITICAL(&handle->tx_lock);

    if (signal) xSemaphoreGive(handle->echo_done);
    return consumed;
}

static void loconet_uart_event_task(void *pvParameters) {
    LocoNetUartInterfaceHandle handle = (LocoNetUartInterfaceHandle)pvParameters;

    const QueueHandle_t queue = *loconet_uart_queue_get(handle);
    const uart_port_t uart_port = handle->uart_config.uart_port;

    uart_event_t event;
    uint8_t *read_buffer = malloc(LOCONET_READ_BUFFER_SIZE);
    LocoNetMessageRaw packet;
    ESP_LOGI(TAG, "Starting LocoNet event task for UART%d", uart_port);

    for (;;) {
        if (!xQueueReceive(queue, (void *)&event, (TickType_t)portMAX_DELAY)) continue;

        switch (event.type) {

        case UART_DATA: {
            const int n = uart_read_bytes(uart_port, read_buffer,
                                          event.size < LOCONET_READ_BUFFER_SIZE ? event.size : LOCONET_READ_BUFFER_SIZE,
                                          portMAX_DELAY);
            ESP_LOG_BUFFER_HEX_LEVEL(TAG, read_buffer, n, ESP_LOG_VERBOSE);

            for (int i = 0; i < n; ++i) {
                if (loconet_uart_check_echo(handle, read_buffer[i])) continue;
                if (loconet_framer_push(&handle->framer, read_buffer[i], &packet)) {
                    loconet_uart_message_received(handle, &packet);
                }
            }
            break;
        }

        case UART_FIFO_OVF:
        case UART_BUFFER_FULL:
            ESP_LOGW(TAG, "%s", event.type == UART_FIFO_OVF ? "hw fifo overflow" : "ring buffer full");
            uart_flush_input(uart_port);
            xQueueReset(queue);
            loconet_framer_reset(&handle->framer);
            break;

        case UART_BREAK:
        case UART_FRAME_ERR:
            // A BREAK is how LocoNet signals a collision: drop any partial packet.
            ESP_LOGD(TAG, "uart %s", event.type == UART_BREAK ? "break" : "frame error");
            loconet_framer_reset(&handle->framer);
            break;

        default:
            ESP_LOGV(TAG, "uart event type: %d", event.type);
            break;
        }
    }

    free(read_buffer);
    vTaskDelete(NULL);
}
