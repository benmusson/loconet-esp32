/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "loconet_esp32.h"

#include <stdlib.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define ESP32_RX_BUFFER_SIZE 256
#define ESP32_UART_QUEUE_LENGTH 32
#define ESP32_EVENT_SET_LENGTH (ESP32_UART_QUEUE_LENGTH + 2)
#define ESP32_RX_FULL_THRESHOLD 1
#define ESP32_RX_TIMEOUT_SYMBOLS 1
#define ESP32_READ_CHUNK 32
#define ESP32_TASK_NAME "loconet"
#define ESP32_TASK_STACK_SIZE 4096
#define ESP32_TASK_PRIORITY 12
#define ESP32_OWN_MARGIN_US LOCONET_BIT_US
#define ESP32_OWN_BYTE_US (LOCONET_BYTE_BITS * LOCONET_BIT_US + ESP32_OWN_MARGIN_US)

struct LocoNetEsp32 {
    LocoNet *loconet;
    LocoNetEsp32Config config;
    LocoNetPort port;
    QueueHandle_t uart_queue;
    QueueSetHandle_t events;
    SemaphoreHandle_t wake;
    SemaphoreHandle_t line_active;
    SemaphoreHandle_t queue_lock;
    SemaphoreHandle_t timer_lock;
    SemaphoreHandle_t stopped;
    esp_timer_handle_t timer;
    bool uart_installed;
    bool isr_added;
    volatile bool stopping;
    volatile uint32_t own_until_us;
};

typedef void (*Esp32UartHandler)(LocoNetEsp32 *esp32, const uart_event_t *event);

static uint32_t esp32_line_inverse(const LocoNetEsp32Config *config, const bool tx_space) {
    const bool tx_inverted = config->tx_invert != tx_space;
    return (tx_inverted ? UART_SIGNAL_TXD_INV : 0) | (config->rx_invert ? UART_SIGNAL_RXD_INV : 0);
}

static int esp32_space_level(const LocoNetEsp32Config *config) {
    return config->rx_invert ? 1 : 0;
}

static gpio_int_type_t esp32_space_edge(const LocoNetEsp32Config *config) {
    return config->rx_invert ? GPIO_INTR_POSEDGE : GPIO_INTR_NEGEDGE;
}

static uint32_t IRAM_ATTR esp32_clock_us(void) {
    return (uint32_t)esp_timer_get_time();
}

static bool IRAM_ATTR esp32_before(const uint32_t time_us, const uint32_t limit_us) {
    return (int32_t)(time_us - limit_us) < 0;
}

static void esp32_mark_own_until(LocoNetEsp32 *esp32, const uint32_t duration_us) {
    esp32->own_until_us = esp32_clock_us() + duration_us;
}

static int64_t esp32_now_us(void *ctx) {
    (void)ctx;
    return esp_timer_get_time();
}

static void esp32_write(void *ctx, const uint8_t *data, const uint8_t size) {
    LocoNetEsp32 *const esp32 = ctx;
    esp32_mark_own_until(esp32, size * ESP32_OWN_BYTE_US);
    uart_write_bytes(esp32->config.uart_port, data, size);
}

static void esp32_send_break(void *ctx, const uint32_t duration_us) {
    LocoNetEsp32 *const esp32 = ctx;
    esp32_mark_own_until(esp32, duration_us + ESP32_OWN_MARGIN_US);
    uart_set_line_inverse(esp32->config.uart_port, esp32_line_inverse(&esp32->config, true));
    esp_rom_delay_us(duration_us);
    uart_set_line_inverse(esp32->config.uart_port, esp32_line_inverse(&esp32->config, false));
}

static void esp32_wake_at(void *ctx, const int64_t at_us) {
    LocoNetEsp32 *const esp32 = ctx;
    const int64_t delay_us = at_us - esp_timer_get_time();
    if (delay_us <= 0) {
        xSemaphoreGive(esp32->wake);
        return;
    }
    xSemaphoreTake(esp32->timer_lock, portMAX_DELAY);
    esp_timer_stop(esp32->timer);
    esp_timer_start_once(esp32->timer, (uint64_t)delay_us);
    xSemaphoreGive(esp32->timer_lock);
}

static bool esp32_line_space(void *ctx) {
    const LocoNetEsp32 *const esp32 = ctx;
    return gpio_get_level(esp32->config.rx_pin) == esp32_space_level(&esp32->config);
}

static void esp32_lock(void *ctx) {
    LocoNetEsp32 *const esp32 = ctx;
    xSemaphoreTake(esp32->queue_lock, portMAX_DELAY);
}

static void esp32_unlock(void *ctx) {
    LocoNetEsp32 *const esp32 = ctx;
    xSemaphoreGive(esp32->queue_lock);
}

static LocoNetPort esp32_port(LocoNetEsp32 *esp32) {
    return (LocoNetPort){
        .ctx = esp32,
        .now_us = esp32_now_us,
        .write = esp32_write,
        .send_break = esp32_send_break,
        .wake_at = esp32_wake_at,
        .line_space = esp32_line_space,
        .lock = esp32_lock,
        .unlock = esp32_unlock,
    };
}

static void IRAM_ATTR esp32_line_isr(void *arg) {
    LocoNetEsp32 *const esp32 = arg;
    if (esp32_before(esp32_clock_us(), esp32->own_until_us)) return;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(esp32->line_active, &woken);
    if (woken) portYIELD_FROM_ISR();
}

static void esp32_timer_fired(void *arg) {
    LocoNetEsp32 *const esp32 = arg;
    xSemaphoreGive(esp32->wake);
}

static void esp32_uart_data(LocoNetEsp32 *esp32, const uart_event_t *event) {
    uint8_t bytes[ESP32_READ_CHUNK];
    size_t remaining = event->size;
    while (remaining > 0) {
        const size_t wanted = remaining < ESP32_READ_CHUNK ? remaining : ESP32_READ_CHUNK;
        const int read = uart_read_bytes(esp32->config.uart_port, bytes, wanted, 0);
        if (read <= 0) return;
        for (int i = 0; i < read; i++) loconet_port_byte(esp32->loconet, bytes[i]);
        remaining -= (size_t)read;
    }
}

static void esp32_uart_break(LocoNetEsp32 *esp32, const uart_event_t *event) {
    (void)event;
    loconet_port_break(esp32->loconet);
}

static void esp32_uart_overflow(LocoNetEsp32 *esp32, const uart_event_t *event) {
    (void)event;
    uart_flush_input(esp32->config.uart_port);
    loconet_port_break(esp32->loconet);
}

static const Esp32UartHandler esp32_uart_handlers[UART_EVENT_MAX] = {
    [UART_DATA] = esp32_uart_data,
    [UART_BREAK] = esp32_uart_break,
    [UART_FRAME_ERR] = esp32_uart_break,
    [UART_PARITY_ERR] = esp32_uart_break,
    [UART_FIFO_OVF] = esp32_uart_overflow,
    [UART_BUFFER_FULL] = esp32_uart_overflow,
};

static void esp32_handle_uart(LocoNetEsp32 *esp32) {
    uart_event_t event;
    if (xQueueReceive(esp32->uart_queue, &event, 0) != pdTRUE) return;
    if (event.type >= UART_EVENT_MAX || !esp32_uart_handlers[event.type]) return;
    esp32_uart_handlers[event.type](esp32, &event);
}

static void esp32_handle_wake(LocoNetEsp32 *esp32) {
    xSemaphoreTake(esp32->wake, 0);
    if (!esp32->stopping) loconet_port_wake(esp32->loconet);
}

static void esp32_handle_line_active(LocoNetEsp32 *esp32) {
    xSemaphoreTake(esp32->line_active, 0);
    loconet_port_line_active(esp32->loconet);
}

static void esp32_handle(LocoNetEsp32 *esp32, const QueueSetMemberHandle_t member) {
    if (member == esp32->uart_queue) esp32_handle_uart(esp32);
    if (member == esp32->wake) esp32_handle_wake(esp32);
    if (member == esp32->line_active) esp32_handle_line_active(esp32);
}

static void esp32_task(void *arg) {
    LocoNetEsp32 *const esp32 = arg;
    while (!esp32->stopping) esp32_handle(esp32, xQueueSelectFromSet(esp32->events, portMAX_DELAY));
    xSemaphoreGive(esp32->stopped);
    vTaskDelete(NULL);
}

static esp_err_t esp32_create_semaphores(LocoNetEsp32 *esp32) {
    esp32->wake = xSemaphoreCreateBinary();
    esp32->line_active = xSemaphoreCreateBinary();
    esp32->stopped = xSemaphoreCreateBinary();
    esp32->queue_lock = xSemaphoreCreateMutex();
    esp32->timer_lock = xSemaphoreCreateMutex();
    const bool created = esp32->wake && esp32->line_active && esp32->stopped && esp32->queue_lock && esp32->timer_lock;
    return created ? ESP_OK : ESP_ERR_NO_MEM;
}

static esp_err_t esp32_configure_uart(const LocoNetEsp32Config *config) {
    const uart_config_t uart_config = {
        .baud_rate = LOCONET_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_param_config(config->uart_port, &uart_config);
    if (err == ESP_OK) {
        err = uart_set_pin(config->uart_port, config->tx_pin, config->rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err == ESP_OK) err = uart_set_line_inverse(config->uart_port, esp32_line_inverse(config, false));
    if (err == ESP_OK) err = uart_set_rx_full_threshold(config->uart_port, ESP32_RX_FULL_THRESHOLD);
    if (err == ESP_OK) err = uart_set_rx_timeout(config->uart_port, ESP32_RX_TIMEOUT_SYMBOLS);
    return err;
}

static esp_err_t esp32_start_uart(LocoNetEsp32 *esp32) {
    const esp_err_t err = uart_driver_install(
        esp32->config.uart_port,
        ESP32_RX_BUFFER_SIZE,
        0,
        ESP32_UART_QUEUE_LENGTH,
        &esp32->uart_queue,
        0
    );
    if (err != ESP_OK) return err;
    esp32->uart_installed = true;
    return esp32_configure_uart(&esp32->config);
}

static esp_err_t esp32_create_event_set(LocoNetEsp32 *esp32) {
    esp32->events = xQueueCreateSet(ESP32_EVENT_SET_LENGTH);
    if (!esp32->events) return ESP_ERR_NO_MEM;
    xQueueAddToSet(esp32->uart_queue, esp32->events);
    xQueueAddToSet(esp32->wake, esp32->events);
    xQueueAddToSet(esp32->line_active, esp32->events);
    return ESP_OK;
}

static bool esp32_isr_service_ready;

static esp_err_t esp32_install_isr_service(void) {
    if (esp32_isr_service_ready) return ESP_OK;
    const esp_err_t installed = gpio_install_isr_service(0);
    esp32_isr_service_ready = installed == ESP_OK || installed == ESP_ERR_INVALID_STATE;
    return esp32_isr_service_ready ? ESP_OK : installed;
}

static esp_err_t esp32_start_line_isr(LocoNetEsp32 *esp32) {
    const esp_err_t installed = esp32_install_isr_service();
    if (installed != ESP_OK) return installed;
    esp_err_t err = gpio_set_intr_type(esp32->config.rx_pin, esp32_space_edge(&esp32->config));
    if (err == ESP_OK) err = gpio_isr_handler_add(esp32->config.rx_pin, esp32_line_isr, esp32);
    if (err != ESP_OK) return err;
    esp32->isr_added = true;
    return gpio_intr_enable(esp32->config.rx_pin);
}

static esp_err_t esp32_start_timer(LocoNetEsp32 *esp32) {
    const esp_timer_create_args_t args = {
        .callback = esp32_timer_fired,
        .arg = esp32,
        .name = ESP32_TASK_NAME,
    };
    return esp_timer_create(&args, &esp32->timer);
}

static esp_err_t esp32_start_task(LocoNetEsp32 *esp32) {
    loconet_port_attach(esp32->loconet, &esp32->port);
    const BaseType_t created =
        xTaskCreate(esp32_task, ESP32_TASK_NAME, ESP32_TASK_STACK_SIZE, esp32, ESP32_TASK_PRIORITY, NULL);
    if (created == pdPASS) return ESP_OK;
    loconet_port_detach(esp32->loconet);
    return ESP_ERR_NO_MEM;
}

static void esp32_stop_timer(LocoNetEsp32 *esp32) {
    if (!esp32->timer) return;
    esp_timer_stop(esp32->timer);
    esp_timer_delete(esp32->timer);
}

static void esp32_stop_line_isr(const LocoNetEsp32 *esp32) {
    if (!esp32->isr_added) return;
    gpio_intr_disable(esp32->config.rx_pin);
    gpio_isr_handler_remove(esp32->config.rx_pin);
}

static void esp32_leave_set(QueueSetMemberHandle_t member, const QueueSetHandle_t events) {
    if (!member) return;
    xQueueReset(member);
    xQueueRemoveFromSet(member, events);
}

static void esp32_delete_event_set(LocoNetEsp32 *esp32) {
    if (!esp32->events) return;
    if (esp32->uart_installed) uart_disable_rx_intr(esp32->config.uart_port);
    esp32_leave_set(esp32->uart_queue, esp32->events);
    esp32_leave_set(esp32->wake, esp32->events);
    esp32_leave_set(esp32->line_active, esp32->events);
    vQueueDelete(esp32->events);
}

static void esp32_delete_semaphore(const SemaphoreHandle_t semaphore) {
    if (semaphore) vSemaphoreDelete(semaphore);
}

static void esp32_free(LocoNetEsp32 *esp32) {
    esp32_stop_timer(esp32);
    esp32_stop_line_isr(esp32);
    esp32_delete_event_set(esp32);
    if (esp32->uart_installed) uart_driver_delete(esp32->config.uart_port);
    esp32_delete_semaphore(esp32->wake);
    esp32_delete_semaphore(esp32->line_active);
    esp32_delete_semaphore(esp32->stopped);
    esp32_delete_semaphore(esp32->queue_lock);
    esp32_delete_semaphore(esp32->timer_lock);
    free(esp32);
}

static esp_err_t esp32_start(LocoNetEsp32 *esp32) {
    esp_err_t err = esp32_create_semaphores(esp32);
    if (err == ESP_OK) err = esp32_start_uart(esp32);
    if (err == ESP_OK) err = esp32_create_event_set(esp32);
    if (err == ESP_OK) err = esp32_start_line_isr(esp32);
    if (err == ESP_OK) err = esp32_start_timer(esp32);
    if (err == ESP_OK) err = esp32_start_task(esp32);
    return err;
}

esp_err_t loconet_esp32_attach(LocoNet *loconet, const LocoNetEsp32Config *config, LocoNetEsp32 **out) {
    LocoNetEsp32 *const esp32 = calloc(1, sizeof *esp32);
    if (!esp32) return ESP_ERR_NO_MEM;
    esp32->loconet = loconet;
    esp32->config = *config;
    esp32->port = esp32_port(esp32);
    const esp_err_t err = esp32_start(esp32);
    if (err != ESP_OK) {
        esp32_free(esp32);
        return err;
    }
    *out = esp32;
    return ESP_OK;
}

void loconet_esp32_detach(LocoNetEsp32 *esp32) {
    esp32->stopping = true;
    xSemaphoreGive(esp32->wake);
    xSemaphoreTake(esp32->stopped, portMAX_DELAY);
    loconet_port_detach(esp32->loconet);
    esp32_free(esp32);
}
