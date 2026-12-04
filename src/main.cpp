// Atmino controller firmware — environment sensors published over MQTT.
//
// Libraries (git submodules in lib/):
//   pico_captive_connect v0.2.0    Wi-Fi setup portal + MQTT
//   pico_common_sensors_lib v0.2.0 sensor drivers
//
// Publishes a JSON object to MQTT_TOPIC every PUBLISH_PERIOD_MS, e.g.
//   {"co2_ppm": 612.00, "humidity_pct": 48.21, "par": 812.40, "temperature_c": 21.37}
// A failed or disconnected sensor shows up as null.

#include <cstdio>
#include <string>

#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/watchdog.h"

#include "pico_captive_connect.h"
#include "pico_common_sensors.h"

// ---- Pins -------------------------------------------------------------------
constexpr uint I2C0_SDA_PIN = 4;     // SHT35
constexpr uint I2C0_SCL_PIN = 5;
constexpr uint I2C1_SDA_PIN = 6;     // K30
constexpr uint I2C1_SCL_PIN = 7;
constexpr uint8_t PAR_PIN = 26;      // analog PAR sensor (ADC0)

// ---- Sensor addresses ---------------------------------------------------------
constexpr uint8_t SHT35_ADDR = 0x44;
constexpr uint8_t K30_ADDR = 0x68;

// ---- Timing -------------------------------------------------------------------
constexpr uint32_t PUBLISH_PERIOD_MS = 1000;
constexpr uint32_t PUBLISH_RETRY_MS = 5000;     // after a failed publish
constexpr uint32_t CONSOLE_PERIOD_MS = 1000;
constexpr uint32_t WATCHDOG_MS = 8000;          // ~8.3 s is the RP2040 maximum, ~16.7 s on RP2350

#define MQTT_TOPIC "atmino/sensor_out"

int main() {
    stdio_init_all();
    sleep_ms(3000);                             // time to open the USB console (watchdog not running yet)

    printf(watchdog_caused_reboot() ? "[BOOT] Rebooted by watchdog\n"
                                    : "[BOOT] Normal boot or manual reset\n");
    printf("[BOOT] pico_common_sensors v%s, pico_captive_connect v%s\n",
           PICO_COMMON_SENSORS_VERSION_STRING, PICO_CAPTIVE_CONNECT_VERSION_STRING);

    // Buses. The K30 supports at most 100 kHz.
    i2c_init(i2c0, 100 * 1000);
    i2c_init(i2c1, 100 * 1000);
    gpio_set_function(I2C0_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C0_SCL_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C1_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C1_SCL_PIN, GPIO_FUNC_I2C);

    // Sensors
    AnalogSensor par(PAR_PIN, [](float v) -> SensorData { return {{"par", v * 1000.0f}}; });
    SHT35 sht35(i2c0, SHT35_ADDR);
    K30 k30(i2c1, K30_ADDR);

    Sensor *sensors[] = {&par, &sht35, &k30};
    for (Sensor *s : sensors) s->init();

    // Networking: returns immediately; joining Wi-Fi and MQTT happen in net_task().
    net_init();

    watchdog_enable(WATCHDOG_MS, true);

    SensorData all;
    absolute_time_t next_pub = get_absolute_time();
    absolute_time_t next_console = get_absolute_time();

    while (true) {
        watchdog_update();
        net_task();                             // Wi-Fi + MQTT (re)connection is automatic

        for (Sensor *s : sensors) {
            if (s->read()) mergeData(all, s->getData());
        }

        if (time_reached(next_console)) {
            next_console = make_timeout_time_ms(CONSOLE_PERIOD_MS);
            printf("%s\n", make_json_payload(all).c_str());
        }

        if (!all.empty() && mqtt_is_connected() && time_reached(next_pub)) {
            const std::string payload = make_json_payload(all);
            if (publish_mqtt(MQTT_TOPIC, payload.c_str(), payload.size())) {
                next_pub = make_timeout_time_ms(PUBLISH_PERIOD_MS);
            } else {
                printf("[APP] Publish failed, backing off\n");
                next_pub = make_timeout_time_ms(PUBLISH_RETRY_MS);
            }
        }

        sleep_ms(1);
    }
}
