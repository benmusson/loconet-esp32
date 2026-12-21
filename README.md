# loconet-esp32

loconet-esp32 connects [loconet-c](https://github.com/benmusson/loconet-c) to a LocoNet bus on an ESP32. It
drives the line through a UART, watches the receive pin with an edge interrupt, and times bus access with an
`esp_timer`. Framing, message encoding and the specification's bus access rules all live in loconet-c.

The API reference for the latest release is at
[benmusson.github.io/loconet-esp32](https://benmusson.github.io/loconet-esp32/).

Versions before 1.0 may change the API in any release. CHANGELOG.md lists each change.

## Installing

ESP-IDF 5.1 or later: add the component to your project's `main/idf_component.yml`. It pulls in loconet-c.

```yaml
dependencies:
  benmusson/loconet-esp32:
    git: https://github.com/benmusson/loconet-esp32.git
    version: v0.2.0
```

Arduino IDE, with Arduino-ESP32 3.0 or later: until both libraries are in the Library Manager, download the
source zips of the [loconet-c](https://github.com/benmusson/loconet-c/releases) and
[loconet-esp32](https://github.com/benmusson/loconet-esp32/releases) releases. Add loconet-c first, then
loconet-esp32, each with Sketch > Include Library > Add .ZIP Library.

PlatformIO, with `framework = espidf` or `framework = arduino`: add it to `lib_deps` in `platformio.ini`. It pulls
in loconet-c.

```ini
lib_deps = https://github.com/benmusson/loconet-esp32.git#v0.2.0
```

## Using it

Set up a `LocoNet`, then attach the ESP32 port to it:

```c
static LocoNet loconet;

void app_main(void) {
    const LocoNetConfig config = {.on_message = on_message};
    const LocoNetEsp32Config esp32_config = {
        .uart_port = UART_NUM_1,
        .tx_pin = 5,
        .rx_pin = 4,
        .tx_invert = true,
        .rx_invert = false,
    };
    LocoNetEsp32 *esp32;
    loconet_init(&loconet, &config);
    ESP_ERROR_CHECK(loconet_esp32_attach(&loconet, &esp32_config, &esp32));
}
```

`tx_invert` and `rx_invert` describe the board. Set `tx_invert` when the transmit driver inverts, as an
open-collector transistor does.

The port runs one task, and the LocoNet callbacks run on it. `loconet_send` never blocks and is safe from any
task. The [loconet-c README](https://github.com/benmusson/loconet-c) covers messages, callbacks and sending.

## Tuning

Leave `task` out for the defaults: core 1 on a dual-core chip (core 0 on a single-core one), priority 19, and a
4096-byte stack. A field left 0 keeps its default.

```c
.task = {.core = LOCONET_ESP32_CORE_0, .priority = 15, .stack_size = 6144},
```

The task sets up the UART and the receive-pin interrupt, so their interrupts run on its core. The bus timer is an
`esp_timer` called from its interrupt, so it takes no hardware timer. At priority 19 the task runs ahead of lwIP
(18), so lwIP's task can't pre-empt it.

The timer's interrupt needs `CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD`. In an ESP-IDF build the component's
Kconfig turns it on. Arduino and PlatformIO builds don't read that Kconfig, and Arduino-ESP32's prebuilt
configuration leaves the option off, so there the timer runs from the `esp_timer` task, which is slower. With
PlatformIO's espidf framework, add `CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD=y` to `sdkconfig.defaults`.

`loconet_esp32_timing()` reports how late the timed wake-ups ran and how often the UART buffer overflowed. The
timing example prints it every 10 seconds. On the loconet-esp32-web-gateway board, with four browsers loading at
once, 96.6% of wake-ups ran within one bit time (60 µs). In 0.1.0 it was 59%.

`loconet_esp32_attach()` logs a warning for a setting that hurts the timing: a priority at or below lwIP's while
lwIP can run on any core, a GPIO interrupt service installed before the port, the console's UART, or the timer
running from the `esp_timer` task. Arduino-ESP32's configuration compiles out ESP-IDF warning logs, so these
warnings don't appear in Arduino builds.

## Examples

Each example shows one part of the API. The ESP-IDF projects in `idf_examples/` log with `ESP_LOG`, and the
Arduino sketches in `examples/` do the same with `Serial`:

- `monitor` and `Monitor` log every message on the bus, decoding speed, switch and sensor messages.
- `switch` and `Switch` move switch 1 every 2 seconds, sending ON and then OFF 200 ms later, and log what
  `on_transmitted` reports for each request.
- `sensor` and `Sensor` read two GPIO pins and send an input report whenever one changes.
- `timing` and `Timing` set the task fields and log `loconet_esp32_timing()` every 10 seconds.

They use UART 1 with TX on GPIO 5 and RX on GPIO 4, as on the ESP32 LocoNet/RS485 board. Change
`loconet_esp32_config` at the top of each example for other wiring. Build an ESP-IDF example with `idf.py build`
from its folder.

## Formatting

`.clang-format` holds the code style, and CI fails when a C file doesn't match it. CI uses clang-format 21.1.8;
other versions can format the same code differently.

```sh
pip install clang-format==21.1.8
git ls-files '*.c' '*.h' | xargs clang-format -i
```

## Documentation

The API reference comes from the Doxygen comments in `src/loconet_esp32.h`. CI builds it on every push and fails
on a documentation error, and each release tag publishes it to GitHub Pages. To build it locally:

```sh
mkdir -p build
doxygen Doxyfile
```

The pages are in `build/docs/html`.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).

LocoNet is a registered trademark of Digitrax Inc. This library is an independent implementation, not affiliated
with or endorsed by Digitrax. Using LocoNet in a commercial product may require a licence from Digitrax, which
this library does not grant.
