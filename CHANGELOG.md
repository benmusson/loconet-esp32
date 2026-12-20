# Changelog

## 0.1.0 - 2026-12-20

- Rewritten as an ESP32 port for loconet-c v0.1.1. The protocol code moved to loconet-c, and this component
  keeps the hardware access: the UART, a receive-pin edge interrupt, an `esp_timer`, the BREAK and a mutex.
- `loconet_esp32_attach` and `loconet_esp32_detach` replace `loconet_uart_start` and `loconet_uart_stop`.
- Three small examples: `monitor` logs bus traffic, `switch` sends switch requests, and `sensor` reports GPIO
  inputs. The gateway example is gone; its board's design files and CP210x driver moved to
  loconet-esp32-web-gateway.
- GPL-3.0-or-later licence text, SPDX headers, a clang-format check and Doxygen docs.
