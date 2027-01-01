#include "pf_sensors/dht22_environment_sensor.hpp"

#include "dht.h"

namespace pf_sensors {

Dht22EnvironmentSensor::Dht22EnvironmentSensor(const gpio_num_t pin)
    : pin_(pin)
{
}

SensorStatus Dht22EnvironmentSensor::probe()
{
    EnvironmentReading reading{};
    const auto failure = read_with_diagnostics(reading);
    return failure == EnvironmentFailure::none
               ? SensorStatus::online
               : environment_failure_status(failure);
}

bool Dht22EnvironmentSensor::read(EnvironmentReading& output)
{
    return read_with_diagnostics(output) == EnvironmentFailure::none;
}

EnvironmentFailure Dht22EnvironmentSensor::read_with_diagnostics(
    EnvironmentReading& output)
{
    EnvironmentReading reading{};
    const esp_err_t result = dht_read_float_data(
        DHT_TYPE_AM2301, pin_, &reading.humidity_percent, &reading.temperature_c);
    const auto failure = classify_environment_read(
        result == ESP_OK, result == ESP_ERR_TIMEOUT, reading);
    if (failure == EnvironmentFailure::none) {
        output = reading;
    }
    return failure;
}

}  // namespace pf_sensors
