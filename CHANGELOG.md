# Changelog

## 0.2.0 - 2026-12-21

- `LocoNetEsp32Config` has a `task` field for the port's core, priority and stack size. Left out, the task runs
  on core 1 (core 0 on single-core chips) at priority 19, ahead of lwIP.
- The task sets up the UART and the receive-pin interrupt, so their interrupts run on its core.
- The bus timer's callback runs from the `esp_timer` interrupt instead of the `esp_timer` task. The component's
  Kconfig turns on ISR dispatch.
- `loconet_esp32_timing()` reports how late timed wake-ups ran and counts UART overflows. New `timing` example.
- `loconet_esp32_attach()` warns about settings that hurt the bus timing.
- Callbacks for messages cancelled by `loconet_esp32_detach()` run on the port's task.

## 0.1.0 - 2026-12-20

- Rewritten as an ESP32 port for loconet-c v0.1.1. The protocol code moved to loconet-c, and this component
  keeps the hardware access: the UART, a receive-pin edge interrupt, an `esp_timer`, the BREAK and a mutex.
- `loconet_esp32_attach` and `loconet_esp32_detach` replace `loconet_uart_start` and `loconet_uart_stop`.
- Three small examples: `monitor` logs bus traffic, `switch` sends switch requests, and `sensor` reports GPIO
  inputs. The gateway example is gone; its board's design files and CP210x driver moved to
  loconet-esp32-web-gateway.
- GPL-3.0-or-later licence text, SPDX headers, a clang-format check and Doxygen docs.
