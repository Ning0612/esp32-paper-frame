#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include <unity.h>

#include "pf_weather/weather.hpp"

extern "C" void setUp() {}
extern "C" void tearDown() {}

namespace {

const char kResponse[] = R"json({
    "current_units":{"temperature_2m":"°C","weather_code":"wmo code"},
    "current":{"temperature_2m":27.4,"weather_code":61,"relative_humidity_2m":80},
    "daily":{"time":["2026-12-30","2026-12-31","2027-01-01","2027-01-02","2027-01-03"],
             "weather_code":[0,48,55,86,99],
             "temperature_2m_mean":[12.8,-2.6,14.4,17.0,16.3],
             "precipitation_probability_max":[100,59,3,35,null]}
})json";

void test_open_meteo_bundle_and_future_days()
{
    const auto result = pf_weather::parse_weather_bundle(kResponse, sizeof(kResponse) - 1U);
    TEST_ASSERT_TRUE(result.ok());
    const auto& observation = result.observation;
    TEST_ASSERT_EQUAL_FLOAT(27.4F, observation.temperature);
    TEST_ASSERT_EQUAL_INT16(80, observation.humidity_percent);
    TEST_ASSERT_EQUAL_STRING("Rain", observation.description);
    TEST_ASSERT_EQUAL_STRING("10d", observation.icon);
    TEST_ASSERT_EQUAL_UINT32(20270101, observation.days[2].date);
    TEST_ASSERT_EQUAL_FLOAT(-2.6F, observation.days[1].temperature);
    TEST_ASSERT_EQUAL_UINT8(59, observation.days[1].rain_percent);
    TEST_ASSERT_EQUAL_UINT8(0, observation.days[4].rain_percent);
}

void test_disable_fences_send_and_drops_in_flight_result()
{
    pf_weather::FetchGate gate;
    const auto revision = gate.inspect([] {});
    bool sent = false;
    bool published = false;
    {
        auto save = gate.reserve_save(0, [] {});
        TEST_ASSERT_TRUE(save.owns_lock());
        gate.change([] {});
    }
    TEST_ASSERT_FALSE(gate.send(revision, [&] { sent = true; }));
    TEST_ASSERT_FALSE(sent);

    const auto current = gate.inspect([] {});
    TEST_ASSERT_TRUE(gate.send(current, [&] { sent = true; }));
    // A blocked response or completed parse must not block the save.
    {
        auto save = gate.reserve_save(0, [] {});
        TEST_ASSERT_TRUE(save.owns_lock());
        gate.change([] {});
    }
    TEST_ASSERT_FALSE(gate.commit(current, [&] { published = true; }));
    TEST_ASSERT_FALSE(published);
    TEST_ASSERT_TRUE(gate.commit(gate.inspect([] {}), [&] { published = true; }));
    TEST_ASSERT_TRUE(published);
}

void test_save_wait_is_bounded_while_sending()
{
    pf_weather::FetchGate gate;
    unsigned pauses = 0;
    bool reserved = false;
    const auto revision = gate.inspect([] {});
    gate.send(revision, [&] {
        std::thread save([&] {
            auto lock = gate.reserve_save(3, [&] { ++pauses; });
            reserved = lock.owns_lock();
        });
        save.join();
    });
    TEST_ASSERT_FALSE(reserved);
    TEST_ASSERT_EQUAL_UINT(3, pauses);
    auto retry = gate.reserve_save(0, [] {});
    TEST_ASSERT_TRUE(retry.owns_lock());
}

void test_forecasts_keep_their_calendar_slots()
{
    TEST_ASSERT_EQUAL_UINT(0, pf_weather::forecast_slot(20261231, 20270101));
    TEST_ASSERT_EQUAL_UINT(1, pf_weather::forecast_slot(20261231, 20270102));
    TEST_ASSERT_EQUAL_UINT(3, pf_weather::forecast_slot(20240227, 20240302));
    TEST_ASSERT_EQUAL_UINT(0, pf_weather::forecast_slot(20230228, 20230301));
    TEST_ASSERT_EQUAL_UINT(4, pf_weather::forecast_slot(20261231, 20261231));
    TEST_ASSERT_EQUAL_UINT(4, pf_weather::forecast_slot(20270101, 20261231));
    TEST_ASSERT_EQUAL_UINT(4, pf_weather::forecast_slot(20261231, 20270105));
}

void test_wmo_groups_and_unknown_code()
{
    TEST_ASSERT_EQUAL_STRING("01d", pf_weather::condition(0).icon);
    TEST_ASSERT_EQUAL_STRING("03d", pf_weather::condition(1).icon);
    TEST_ASSERT_EQUAL_STRING("03d", pf_weather::condition(100).icon);
    TEST_ASSERT_EQUAL_STRING("50d", pf_weather::condition(45).icon);
    TEST_ASSERT_EQUAL_STRING("09d", pf_weather::condition(57).icon);
    TEST_ASSERT_EQUAL_STRING("10d", pf_weather::condition(82).icon);
    TEST_ASSERT_EQUAL_STRING("13d", pf_weather::condition(85).icon);
    TEST_ASSERT_EQUAL_STRING("11d", pf_weather::condition(96).icon);
}

void test_keyless_url_units_and_offset()
{
    char url[320]{};
    TEST_ASSERT_TRUE(pf_weather::forecast_url(url, sizeof(url), 25033000, -121565000, false, 480));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "https://api.open-meteo.com/v1/forecast?latitude=25.033000&longitude=-121.565000"));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "current=temperature_2m,weather_code"));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "daily=weather_code,temperature_2m_mean,precipitation_probability_max&forecast_days=5"));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "timezone=Etc/GMT-8"));
    TEST_ASSERT_NULL(std::strstr(url, "appid"));
    TEST_ASSERT_TRUE(pf_weather::forecast_url(url, sizeof(url), 0, 0, true, -300));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "timezone=Etc/GMT%2B5"));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "temperature_unit=fahrenheit"));
    TEST_ASSERT_TRUE(pf_weather::forecast_url(url, sizeof(url), 0, 0, false, 345));
    TEST_ASSERT_NOT_NULL(std::strstr(url, "timezone=auto"));
    TEST_ASSERT_FALSE(pf_weather::forecast_url(url, 16, 0, 0, false, 0));
}

void test_malformed_or_partial_bundle_is_not_published()
{
    const auto rejects = [](const char* find, const char* replacement) {
        std::string body(kResponse);
        body.replace(body.find(find), std::strlen(find), replacement);
        TEST_ASSERT_FALSE(pf_weather::parse_weather_bundle(body.data(), body.size()).ok());
    };
    rejects("27.4", "27.4junk");
    rejects("27.4", "1e400");
    rejects("27.4", "null");
    rejects("\"temperature_2m\":27.4", "\"nested\":{\"temperature_2m\":27.4}");
    rejects("61", "9223372036854775808");
    rejects("48,55", "48");
    rejects("12.8", "null");
    rejects("2027-01-02", "2027-02-30");
    rejects("100,59", "101,59");
    rejects("35,null", "35");
    rejects("35,null", "35,1,2");
    rejects("]}", "]");
    const std::string error = R"({"error":true,"reason":"invalid"})";
    TEST_ASSERT_EQUAL_INT(static_cast<int>(pf_weather::ParseError::api_rejected),
        static_cast<int>(pf_weather::parse_weather_bundle(error.data(), error.size()).error));
}

void test_cache_preserves_last_success_and_backs_off_failures()
{
    const pf_weather::ParseResult parsed =
        pf_weather::parse_weather_bundle(kResponse, sizeof(kResponse) - 1U);
    TEST_ASSERT_TRUE(parsed.ok());

    // An explicit interval: the firmware itself passes UINT64_MAX (no
    // periodic timer since ADR-0014), but the scheduling arithmetic still has
    // to hold for a finite one, which is what this case pins down.
    constexpr std::uint64_t kIntervalMs = 10U * 60U * 1000U;
    pf_weather::Cache cache{};
    pf_weather::record_success(
        cache, parsed.observation, 1000U, 5000U, kIntervalMs);
    TEST_ASSERT_TRUE(cache.has_observation);
    TEST_ASSERT_EQUAL_UINT64(5000U + kIntervalMs, cache.next_attempt_ms);
    TEST_ASSERT_FALSE(pf_weather::retry_due(cache, 5000U));
    TEST_ASSERT_TRUE(pf_weather::retry_due(cache, cache.next_attempt_ms));
    TEST_ASSERT_FALSE(pf_weather::stale(cache, 1200U, 3600U));
    TEST_ASSERT_TRUE(pf_weather::stale(cache, 4601U, 3600U));

    pf_weather::record_failure(
        cache,
        pf_weather::Failure::network,
        10000U);
    TEST_ASSERT_EQUAL_UINT32(1U, cache.consecutive_failures);
    TEST_ASSERT_EQUAL_UINT64(
        10000U + pf_weather::kInitialRetryMs,
        cache.next_attempt_ms);
    TEST_ASSERT_TRUE(cache.has_observation);
    TEST_ASSERT_EQUAL_FLOAT(27.4F, cache.observation.temperature);

    pf_weather::record_failure(
        cache,
        pf_weather::Failure::http_error,
        cache.next_attempt_ms);
    TEST_ASSERT_EQUAL_UINT32(2U, cache.consecutive_failures);
    TEST_ASSERT_EQUAL_UINT64(
        10000U + pf_weather::kInitialRetryMs +
            (2U * pf_weather::kInitialRetryMs),
        cache.next_attempt_ms);
}

void test_record_success_honors_custom_interval()
{
    const pf_weather::ParseResult parsed =
        pf_weather::parse_weather_bundle(kResponse, sizeof(kResponse) - 1U);
    TEST_ASSERT_TRUE(parsed.ok());

    pf_weather::Cache cache{};
    pf_weather::record_success(
        cache, parsed.observation, 1000U, 5000U, 60U * 60U * 1000U);
    TEST_ASSERT_EQUAL_UINT64(5000U + 60U * 60U * 1000U, cache.next_attempt_ms);
}

// The path the firmware actually takes: WeatherWorker passes UINT64_MAX so no
// automatic follow-up is scheduled (ADR-0014 replaced the periodic timer with
// a fetch driven by the carousel's panel refresh). Without this case every
// assertion above covers only the finite-interval behaviour that ADR-0014
// retired, leaving the shipped scheduling untested.
void test_record_success_can_schedule_no_automatic_retry()
{
    const pf_weather::ParseResult parsed =
        pf_weather::parse_weather_bundle(kResponse, sizeof(kResponse) - 1U);
    TEST_ASSERT_TRUE(parsed.ok());

    pf_weather::Cache cache{};
    pf_weather::record_success(
        cache,
        parsed.observation,
        1000U,
        5000U,
        pf_weather::kNoAutomaticRetry);

    TEST_ASSERT_EQUAL_UINT64(
        pf_weather::kNoAutomaticRetry, cache.next_attempt_ms);
    // retry_due() must stay false for every reachable uptime, so the worker
    // waits on its semaphore until request_immediate_refresh() wakes it.
    TEST_ASSERT_FALSE(pf_weather::retry_due(cache, 5000U));
    TEST_ASSERT_FALSE(pf_weather::retry_due(cache, UINT64_MAX - 1U));
    // The observation itself is still cached and still ages normally.
    TEST_ASSERT_TRUE(cache.has_observation);
    TEST_ASSERT_EQUAL_UINT64(1000U, cache.last_success_epoch_s);
    TEST_ASSERT_FALSE(pf_weather::stale(cache, 1200U, 3600U));
    TEST_ASSERT_TRUE(pf_weather::stale(cache, 4601U, 3600U));
}

// The ESP-IDF worker's perform()-failure branch cannot be reached from the
// native suite, so its decision is factored into classify_perform_failure()
// and pinned down here instead.
void test_classify_perform_failure_separates_transport_from_http()
{
    // No status line at all: DNS/TCP/TLS never produced a response.
    const pf_weather::PerformFailure none =
        pf_weather::classify_perform_failure(0);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::network),
        static_cast<int>(none.failure));
    TEST_ASSERT_FALSE(none.reached_server);

    // 401 without WWW-Authenticate makes ESP-IDF abandon perform() before the
    // normal status handling runs; an HTTP error must not read as a network
    // fault, and the server plainly answered.
    const pf_weather::PerformFailure unauthorized =
        pf_weather::classify_perform_failure(401);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(unauthorized.failure));
    TEST_ASSERT_TRUE(unauthorized.reached_server);

    const pf_weather::PerformFailure server_error =
        pf_weather::classify_perform_failure(500);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(server_error.failure));
    TEST_ASSERT_TRUE(server_error.reached_server);

    // A 2xx with a failed perform() means the body was cut short: an HTTP
    // problem, not a transport one. Reporting it as `network` would claim the
    // internet is down while the server is demonstrably answering.
    const pf_weather::PerformFailure truncated =
        pf_weather::classify_perform_failure(200);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(truncated.failure));
    TEST_ASSERT_TRUE(truncated.reached_server);

    // A 3xx can linger from a redirect ESP-IDF followed internally. It must
    // not be classified as an API-key or server error, but it still proves
    // the request reached a server.
    const pf_weather::PerformFailure redirect =
        pf_weather::classify_perform_failure(302);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(redirect.failure));
    TEST_ASSERT_TRUE(redirect.reached_server);

    // ESP-IDF's actual "nothing parsed" value is -1, not 0
    // (esp_http_client.c seeds it that way). Testing only 0 would leave the
    // real sentinel -- the one every connection-level failure produces --
    // unpinned.
    const pf_weather::PerformFailure sentinel =
        pf_weather::classify_perform_failure(-1);
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::network),
        static_cast<int>(sentinel.failure));
    TEST_ASSERT_FALSE(sentinel.reached_server);

    // 1xx and out-of-range codes must not fall through to `network`: a status
    // line of any kind still means the request reached a server.
    const int others[] = {100, 199, 399, 600, 999};
    for (const int code : others) {
        const pf_weather::PerformFailure other =
            pf_weather::classify_perform_failure(code);
        TEST_ASSERT_TRUE(other.reached_server);
        TEST_ASSERT_NOT_EQUAL(
            static_cast<int>(pf_weather::Failure::network),
            static_cast<int>(other.failure));
        TEST_ASSERT_NOT_EQUAL(
            static_cast<int>(pf_weather::Failure::none),
            static_cast<int>(other.failure));
    }
}

void test_classify_http_status_maps_known_and_unknown_codes()
{
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::none),
        static_cast<int>(pf_weather::classify_http_status(200)));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(pf_weather::classify_http_status(401)));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(pf_weather::classify_http_status(500)));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(pf_weather::Failure::http_error),
        static_cast<int>(pf_weather::classify_http_status(404)));
}

}  // namespace

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_open_meteo_bundle_and_future_days);
    RUN_TEST(test_disable_fences_send_and_drops_in_flight_result);
    RUN_TEST(test_save_wait_is_bounded_while_sending);
    RUN_TEST(test_forecasts_keep_their_calendar_slots);
    RUN_TEST(test_wmo_groups_and_unknown_code);
    RUN_TEST(test_keyless_url_units_and_offset);
    RUN_TEST(test_malformed_or_partial_bundle_is_not_published);
    RUN_TEST(test_cache_preserves_last_success_and_backs_off_failures);
    RUN_TEST(test_record_success_honors_custom_interval);
    RUN_TEST(test_record_success_can_schedule_no_automatic_retry);
    RUN_TEST(test_classify_perform_failure_separates_transport_from_http);
    RUN_TEST(test_classify_http_status_maps_known_and_unknown_codes);
    return UNITY_END();
}
