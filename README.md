# Atmino pico Firmware

Firmware for the atmino controller within our HORTIS Platform (Horticulture Observation and Robotics Testbed for Intelligent Systems).

It reads the environment sensors and publishes them over MQTT. Wi-Fi and the MQTT broker are configured
from a phone or browser; nothing is hard-coded.

Built on:

| Library | Version | Purpose |
|---|---|---|
| [pico_captive_connect](https://github.com/mohas95/pico_captive_connect) | v0.2.0 | Wi-Fi setup portal, MQTT, automatic reconnection |
| [pico_common_sensors_lib](https://github.com/mohas95/pico_common_sensors_lib) | v0.2.0 | Sensor drivers |

---

## Hardware

| Sensor | Interface | Pins |
|---|---|---|
| SHT35 (temperature, humidity) | I2C0 @ 100 kHz, address 0x44 | SDA GPIO 4, SCL GPIO 5 |
| SenseAir K30 (CO2) | I2C1 @ 100 kHz, address 0x68 | SDA GPIO 6, SCL GPIO 7 |
| PAR sensor (analog) | ADC0 | GPIO 26 |

The K30 draws 300+ mA peaks while sampling, so power it from a supply that can deliver that.

---

## Build and installation

```bash
git clone git@github.com:Controlled-Hydroponics-Imaging-Platform/atmino_pico_firmware.git
cd atmino_pico_firmware
git submodule update --init --recursive

mkdir build && cd build
cmake ..                    # Pico 2 W by default; use cmake -DPICO_BOARD=pico_w .. for a Pico W
make -j$(nproc)
```

Then hold BOOTSEL while plugging in the Pico and copy `build/atmino.uf2` to it.

If you already have the Pico SDK installed, `export PICO_SDK_PATH=/path/to/pico-sdk` before running
`cmake` to use it instead of downloading a fresh copy.

> **Note:** use `git submodule update --init --recursive` **without** `--remote`. `--remote` pulls whatever is
> newest on the libraries' main branch, so two builds of the same firmware commit can end up with
> different library code. Without it, you get exactly the library versions this firmware was tested with.

### Updating the libraries

```bash
cd lib/pico_captive_connect && git fetch --tags && git checkout v0.2.0 && cd ../..
cd lib/pico_common_sensors_lib && git fetch --tags && git checkout v0.2.0 && cd ../..
git add lib && git commit -m "Update libraries to v0.2.0"
```

---

## First-time setup

1. Power the Pico. With no saved Wi-Fi, it starts a setup network called **PicoSetup** (password `pico1234`).
2. Join it from a phone or laptop and open http://192.168.4.1/. Enter your Wi-Fi details.
3. The Pico reboots and joins your network. Find its IP in your router (hostname `pico-XXXXXX`)
   and open `http://<ip>/` to set the MQTT broker's IP address and port.

---

## MQTT output

Topic: `atmino/sensor_out`, published every second.

```json
{"co2_ppm": 612.00, "humidity_pct": 48.21, "par": 812.40, "temperature_c": 21.37}
```

| Key | Unit | Sensor |
|---|---|---|
| `co2_ppm` | ppm | K30 |
| `temperature_c` | °C | SHT35 |
| `humidity_pct` | %RH | SHT35 |
| `par` | mV from the PAR sensor | Analog, GPIO 26 |

A failed or disconnected sensor is published as `null`. It recovers automatically when the sensor responds again.

---

## Reliability

- **Wi-Fi or broker outage:** the firmware reconnects automatically and resumes publishing.
- **Sensor failure:** the sensor's values become `null`; the others keep reporting.
- **Hangs:** an 8 s hardware watchdog reboots the Pico if the main loop ever stops. The USB console prints
  `[BOOT] Rebooted by watchdog` after such a reset.

The USB serial console also prints the JSON every second, which is handy for checking sensors without MQTT.
