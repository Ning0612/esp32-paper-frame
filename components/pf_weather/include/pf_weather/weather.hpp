#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>

namespace pf_weather {

inline constexpr std::size_t kDescriptionCapacity = 64U;
inline constexpr std::size_t kIconCapacity = 8U;
inline constexpr std::size_t kForecastDays = 5U;
inline constexpr std::size_t kUnitsCapacity = 9U;
inline constexpr std::uint64_t kDefaultCacheMaxAgeSeconds = 3600U;
// record_success()'s interval_ms for "schedule no automatic follow-up":
// next_attempt_ms saturates, retry_due() stays false, and only
// request_immediate_refresh() wakes the worker. This is what the firmware
// passes -- ADR-0014 replaced the periodic weather timer with a fetch driven
// by the carousel's panel refresh, so a finite interval here would silently
// bring the retired polling behaviour back.
inline constexpr std::uint64_t kNoAutomaticRetry = UINT64_MAX;
inline constexpr std::uint64_t kInitialRetryMs = 10U * 1000U;
inline constexpr std::uint64_t kMaximumRetryMs = 60U * 60U * 1000U;

enum class ParseError : std::uint8_t {
    none = 0U,
    invalid_argument,
    malformed_json,
    api_rejected,
    missing_field,
    invalid_value,
};

const char* to_string(ParseError error);

struct Condition {
    const char* description;
    const char* icon;
};

Condition condition(int code);

bool forecast_url(char* output, std::size_t capacity, std::int32_t latitude_e6,
                  std::int32_t longitude_e6, bool fahrenheit, int offset_minutes);

struct ForecastDay {
    std::uint32_t date = 0;  // YYYYMMDD in the requested time zone
    float temperature = 0;
    std::uint16_t code = 0;
    std::uint8_t rain_percent = 0;
};

struct Observation {
    float temperature = 0.0F;
    std::int16_t humidity_percent = -1;
    std::int32_t weather_id = 0;
    char description[kDescriptionCapacity]{};
    char icon[kIconCapacity]{};
    ForecastDay days[kForecastDays]{};
};

// Input dates are valid YYYYMMDD. Return 0..3 for tomorrow through day four,
// or 4 for dates outside the displayed window.
std::size_t forecast_slot(std::uint32_t today, std::uint32_t date);

// State is protected only while scheduling or publishing. A second lock
// serializes settings persistence with the GET write, never response reads.
// When both locks are needed, always take send_mutex_ first.
class FetchGate {
public:
    template <class Action>
    std::uint32_t inspect(Action action)
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        action();
        return revision_;
    }

    template <class Action>
    bool commit(std::uint32_t revision, Action action)
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (revision != revision_) return false;
        action();
        return true;
    }

    template <class Invalidate>
    void change(Invalidate invalidate)
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        ++revision_;
        invalidate();
    }

    template <class Send>
    bool send(std::uint32_t revision, Send send_request)
    {
        std::lock_guard<std::mutex> lock(send_mutex_);
        if (revision != inspect([] {})) return false;
        send_request();
        return true;
    }

    template <class Pause>
    std::unique_lock<std::mutex> reserve_save(unsigned retries, Pause pause)
    {
        std::unique_lock<std::mutex> lock(send_mutex_, std::defer_lock);
        while (!lock.try_lock() && retries > 0) {
            --retries;
            pause();
        }
        return lock;
    }

private:
    std::mutex state_mutex_;
    std::mutex send_mutex_;
    std::uint32_t revision_ = 0;
};

struct ParseResult {
    ParseError error = ParseError::none;
    Observation observation{};

    bool ok() const
    {
        return error == ParseError::none;
    }
};

ParseResult parse_weather_bundle(
    const char* json,
    std::size_t length);

enum class Failure : std::uint8_t {
    none = 0U,
    disabled,
    network,
    http_error,
    parse_error,
};

const char* to_string(Failure failure);

struct Cache {
    Observation observation{};
    bool has_observation = false;
    std::uint64_t last_success_epoch_s = 0U;
    std::uint64_t next_attempt_ms = 0U;
    std::uint32_t consecutive_failures = 0U;
    Failure last_failure = Failure::none;
};

// `interval_ms` schedules the next automatic attempt (now_ms + interval_ms,
// saturating). It is deliberately NOT defaulted: since ADR-0014 the firmware
// has no periodic weather timer -- the worker passes UINT64_MAX so retry_due()
// stays false and the next fetch is woken by request_immediate_refresh() after
// a panel refresh is accepted. Callers must therefore say which they mean.
void record_success(
    Cache& cache,
    const Observation& observation,
    std::uint64_t success_epoch_s,
    std::uint64_t now_ms,
    std::uint64_t interval_ms);

void record_failure(
    Cache& cache,
    Failure failure,
    std::uint64_t now_ms);

bool retry_due(const Cache& cache, std::uint64_t now_ms);

// Classifies an Open-Meteo HTTP response status into a cache failure
// category once headers have been received (connection-level failures
// before a status code exists are always Failure::network).
Failure classify_http_status(int status_code);

// What a failed HTTP transfer means, given the status code the
// client managed to record. Split out from the worker so the reasoning is
// host-testable: the ESP-IDF path it guards cannot be exercised by the
// native suite.
struct PerformFailure {
    Failure failure = Failure::network;
    // Whether the server answered at all. Drives internet reachability --
    // an HTTP status, even an error one, proves the request left the LAN.
    bool reached_server = false;
};

// `status_code` is esp_http_client_get_status_code() after a transfer returned
// something other than ESP_OK. ESP-IDF initialises it to -1 and only assigns
// a real value once the status line is parsed, so anything <= 0 means no
// response was ever received.
PerformFailure classify_perform_failure(int status_code);

bool stale(
    const Cache& cache,
    std::uint64_t now_epoch_s,
    std::uint64_t max_age_seconds = kDefaultCacheMaxAgeSeconds);

}  // namespace pf_weather
