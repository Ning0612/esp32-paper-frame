#include "pf_weather/weather.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace pf_weather {
namespace {

using Text = std::string_view;

// A view into the worker's bounded response. Validate the complete JSON
// structure, including unknown metadata, without allocating a DOM on the MCU.
class Reader {
public:
    explicit Reader(Text input) : rest_(input) {}

    bool take(char token)
    {
        space();
        if (rest_.empty() || rest_.front() != token) return false;
        rest_.remove_prefix(1);
        return true;
    }

    bool done()
    {
        space();
        return rest_.empty();
    }

    bool string(Text& result)
    {
        if (!take('"')) return false;
        const Text start = rest_;
        while (!rest_.empty()) {
            const char c = rest_.front();
            rest_.remove_prefix(1);
            if (c == '"') {
                result = start.substr(0, start.size() - rest_.size() - 1);
                return true;
            }
            if (static_cast<unsigned char>(c) < 32) return false;
            if (c != '\\') continue;
            if (rest_.empty()) return false;
            if (rest_.front() == 'u') {
                if (rest_.size() < 5 || rest_.substr(1, 4).find_first_not_of(
                        "0123456789abcdefABCDEF") != Text::npos) return false;
                rest_.remove_prefix(5);
            } else {
                if (Text("\"\\/bfnrt").find(rest_.front()) == Text::npos) return false;
                rest_.remove_prefix(1);
            }
        }
        return false;
    }

    bool number(double& out)
    {
        space();
        const Text start = rest_;
        consume('-');
        if (!consume('0') && !digits()) return false;
        if (consume('.') && !digits()) return false;
        if (consume('e') || consume('E')) {
            if (!consume('+')) consume('-');
            if (!digits()) return false;
        }
        const auto length = start.size() - rest_.size();
        char buf[48]{};
        if (length >= sizeof(buf)) return false;
        std::memcpy(buf, start.data(), length);
        char* end = nullptr;
        out = std::strtod(buf, &end);
        return end == buf + length && std::isfinite(out);
    }

    bool literal(Text text)
    {
        space();
        if (rest_.substr(0, text.size()) != text) return false;
        rest_.remove_prefix(text.size());
        return true;
    }

    bool value(Text& result, unsigned depth = 0)
    {
        if (depth > 6 || done()) return false;
        const Text start = rest_;
        const char first = start.front();
        Text ignored;
        if (first == '{' || first == '[') {
            rest_.remove_prefix(1);
            const char close = first == '{' ? '}' : ']';
            if (!take(close)) {
                do {
                    if (first == '{' && (!string(ignored) || !take(':'))) return false;
                    if (!value(ignored, depth + 1)) return false;
                } while (take(','));
                if (!take(close)) return false;
            }
        } else if (first == '"') {
            if (!string(ignored)) return false;
        } else if (!literal("null") && !literal("true") && !literal("false")) {
            double number_value;
            if (!number(number_value)) return false;
        }
        result = start.substr(0, start.size() - rest_.size());
        return true;
    }

    // Only direct members count. Reject duplicate requested fields.
    bool member(Text name, Text& result)
    {
        if (!take('{')) return false;
        result = {};
        if (take('}')) return done();
        do {
            Text key, item;
            if (!string(key) || !take(':') || !value(item)) return false;
            if (key == name) {
                if (!result.empty()) return false;
                result = item;
            }
        } while (take(','));
        return take('}') && done();
    }

private:
    Text rest_;

    bool consume(char c)
    {
        if (rest_.empty() || rest_.front() != c) return false;
        rest_.remove_prefix(1);
        return true;
    }

    void space()
    {
        while (consume(' ') || consume('\n') || consume('\r') || consume('\t')) {}
    }

    bool digits()
    {
        const auto size = rest_.size();
        while (!rest_.empty() && rest_.front() >= '0' && rest_.front() <= '9') {
            rest_.remove_prefix(1);
        }
        return rest_.size() != size;
    }
};

bool temperature(Reader& reader, float& result)
{
    double value;
    if (!reader.number(value) || value < -200 || value > 200) return false;
    result = static_cast<float>(value);
    return true;
}

bool integer(Reader& reader, int maximum, int& result)
{
    double value;
    if (!reader.number(value) || value < 0 || value > maximum ||
        value != std::floor(value)) return false;
    result = static_cast<int>(value);
    return true;
}

}  // namespace

Condition condition(const int code)
{
    // Keep the dashboard and bitmap renderer's existing icon identifiers.
    switch (code) {
        case 0: return {"Clear", "01d"};
        case 45: case 48: return {"Fog", "50d"};
        case 51: case 53: case 55: case 56: case 57: return {"Drizzle", "09d"};
        case 61: case 63: case 65: case 66: case 67:
        case 80: case 81: case 82: return {"Rain", "10d"};
        case 71: case 73: case 75: case 77: case 85: case 86: return {"Snow", "13d"};
        case 95: case 96: case 99: return {"Thunderstorm", "11d"};
        default: return {"Clouds", "03d"};
    }
}

bool current_weather_url(char* output, std::size_t capacity,
                         std::int32_t latitude_e6, std::int32_t longitude_e6,
                         bool fahrenheit)
{
    if (!output || !capacity ||
        latitude_e6 < -90000000 || latitude_e6 > 90000000 ||
        longitude_e6 < -180000000 || longitude_e6 > 180000000) return false;
    const int written = std::snprintf(
        output, capacity,
        "https://api.open-meteo.com/v1/forecast?latitude=%.6f&longitude=%.6f"
        "&current=temperature_2m,weather_code,relative_humidity_2m"
        "&temperature_unit=%s",
        latitude_e6 / 1e6, longitude_e6 / 1e6, fahrenheit ? "fahrenheit" : "celsius");
    return written > 0 && static_cast<std::size_t>(written) < capacity;
}

const char* to_string(const ParseError error)
{
    switch (error) {
        case ParseError::none:
            return "none";
        case ParseError::invalid_argument:
            return "invalid_argument";
        case ParseError::malformed_json:
            return "malformed_json";
        case ParseError::api_rejected:
            return "api_rejected";
        case ParseError::missing_field:
            return "missing_field";
        case ParseError::invalid_value:
            return "invalid_value";
    }
    return "invalid_value";
}

ParseResult parse_current_weather(const char* json, std::size_t length)
{
    if (!json || !length) return {ParseError::invalid_argument};
    const Text root(json, length);
    Text error, current, temp, code, humidity;
    if (!Reader(root).member("error", error)) return {ParseError::malformed_json};
    if (error == "true") return {ParseError::api_rejected};
    if (!Reader(root).member("current", current) ||
        !Reader(current).member("temperature_2m", temp) ||
        !Reader(current).member("weather_code", code) ||
        !Reader(current).member("relative_humidity_2m", humidity) ||
        temp.empty() || code.empty()) return {ParseError::missing_field};

    ParseResult result{};
    auto& obs = result.observation;
    Reader current_temp(temp), current_code(code);
    int wmo = 0;
    if (!temperature(current_temp, obs.temperature) || !integer(current_code, 65535, wmo)) {
        return {ParseError::invalid_value};
    }
    if (!humidity.empty() && humidity != "null") {
        Reader current_humidity(humidity);
        int percent = 0;
        if (!integer(current_humidity, 100, percent)) return {ParseError::invalid_value};
        obs.humidity_percent = static_cast<std::int16_t>(percent);
    }
    obs.weather_id = wmo;
    const auto group = condition(wmo);
    std::snprintf(obs.description, sizeof(obs.description), "%s", group.description);
    std::snprintf(obs.icon, sizeof(obs.icon), "%s", group.icon);
    return result;
}

const char* to_string(const Failure failure)
{
    switch (failure) {
        case Failure::none:
            return "none";
        case Failure::disabled:
            return "disabled";
        case Failure::network:
            return "network";
        case Failure::http_error:
            return "http_error";
        case Failure::parse_error:
            return "parse_error";
    }
    return "parse_error";
}

void record_success(
    Cache& cache,
    const Observation& observation,
    const std::uint64_t success_epoch_s,
    const std::uint64_t now_ms,
    const std::uint64_t interval_ms)
{
    cache.observation = observation;
    cache.has_observation = true;
    cache.last_success_epoch_s = success_epoch_s;
    cache.next_attempt_ms = now_ms > UINT64_MAX - interval_ms
                                 ? UINT64_MAX
                                 : now_ms + interval_ms;
    cache.consecutive_failures = 0U;
    cache.last_failure = Failure::none;
}

PerformFailure classify_perform_failure(const int status_code)
{
    // No status line: the request never reached a server (DNS, TCP, TLS).
    // ESP-IDF seeds status_code with -1 (esp_http_client.c) and overwrites it
    // only when the response status is parsed, so the guard covers both that
    // sentinel and a defensive 0.
    if (status_code <= 0) {
        return {Failure::network, false};
    }
    // Even an interrupted response proves the server was reachable.
    return {Failure::http_error, true};
}

Failure classify_http_status(const int status_code)
{
    if (status_code == 200) {
        return Failure::none;
    }
    return Failure::http_error;
}

void record_failure(
    Cache& cache,
    const Failure failure,
    const std::uint64_t now_ms)
{
    if (cache.consecutive_failures < 31U) {
        ++cache.consecutive_failures;
    }
    const std::uint32_t shift =
        std::min<std::uint32_t>(cache.consecutive_failures - 1U, 6U);
    const std::uint64_t delay = std::min<std::uint64_t>(
        kMaximumRetryMs,
        kInitialRetryMs << shift);
    cache.next_attempt_ms =
        now_ms > UINT64_MAX - delay ? UINT64_MAX : now_ms + delay;
    cache.last_failure = failure;
}

bool retry_due(const Cache& cache, const std::uint64_t now_ms)
{
    return now_ms >= cache.next_attempt_ms;
}

bool stale(
    const Cache& cache,
    const std::uint64_t now_epoch_s,
    const std::uint64_t max_age_seconds)
{
    if (!cache.has_observation || cache.last_success_epoch_s == 0U ||
        max_age_seconds == 0U || now_epoch_s < cache.last_success_epoch_s) {
        return true;
    }
    return now_epoch_s - cache.last_success_epoch_s > max_age_seconds;
}

}  // namespace pf_weather
