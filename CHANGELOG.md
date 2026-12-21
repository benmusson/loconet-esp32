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
- Without `CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD`, as in Arduino and PlatformIO builds by default, the bus timer
  runs from the `esp_timer` task and `loconet_esp32_attach()` logs a warning.
- Depends on loconet-c v0.2.0.
- `loconet_esp32.c` and `loconet_esp32.h` moved to `src/`, and the ESP-IDF examples to `idf_examples/`.
  `idf_component.yml` lists them for the component registry.
- `library.properties` for the Arduino IDE and `library.json` for PlatformIO, with the espidf and arduino
  frameworks. `examples/` holds an Arduino sketch for each ESP-IDF example, printing to `Serial`.
- CI builds the ESP-IDF examples on ESP-IDF 5.1, 5.3 and 5.5, the sketches with arduino-cli, and both with
  PlatformIO.

## 0.1.0 - 2026-12-20

- Rewritten as an ESP32 port for loconet-c v0.1.1. The protocol code moved to loconet-c, and this component
  keeps the hardware access: the UART, a receive-pin edge interrupt, an `esp_timer`, the BREAK and a mutex.
- `loconet_esp32_attach` and `loconet_esp32_detach` replace `loconet_uart_start` and `loconet_uart_stop`.
- Three small examples: `monitor` logs bus traffic, `switch` sends switch requests, and `sensor` reports GPIO
  inputs. The gateway example is gone; its board's design files and CP210x driver moved to
  loconet-esp32-web-gateway.
- GPL-3.0-or-later licence text, SPDX headers, a clang-format check and Doxygen docs.
