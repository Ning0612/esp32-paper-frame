#include <cstring>
#include <cstdio>

#include "unity.h"
#include "pf_web/weather_config_form.hpp"

extern "C" void setUp() {}
extern "C" void tearDown() {}

namespace {

void test_form_rejects_retired_key()
{
    const char body[] =
        "latitude_e6=25033000&longitude_e6=121565000&"
        "units=metric&ntp_server=pool.ntp.org&api_key=newkey123";
    pf_web::WeatherConfigForm form{};
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::unknown_field,
        pf_web::parse_weather_config_form(body, std::strlen(body), form));
}

void test_form_accepts_keyless_settings()
{
    const char body[] =
        "latitude_e6=0&longitude_e6=0&"
        "units=imperial&ntp_server=time.example";
    pf_web::WeatherConfigForm form{};
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::ok,
        pf_web::parse_weather_config_form(body, std::strlen(body), form));
    TEST_ASSERT_FALSE(form.enabled_seen);
    const char enabled[] =
        "latitude_e6=0&longitude_e6=0&units=metric&ntp_server=time.example&enabled=1";
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::ok,
        pf_web::parse_weather_config_form(enabled, std::strlen(enabled), form));
    TEST_ASSERT_TRUE(form.enabled_seen);
    TEST_ASSERT_TRUE(form.enabled);
    const char disabled[] =
        "latitude_e6=0&longitude_e6=0&units=metric&ntp_server=time.example&enabled=0";
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::ok,
        pf_web::parse_weather_config_form(disabled, std::strlen(disabled), form));
    TEST_ASSERT_TRUE(form.enabled_seen);
    TEST_ASSERT_FALSE(form.enabled);
    const char invalid[] =
        "latitude_e6=0&longitude_e6=0&units=metric&ntp_server=time.example&enabled=2";
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::invalid_value,
        pf_web::parse_weather_config_form(invalid, std::strlen(invalid), form));
}

void test_form_rejects_unknown_duplicate_and_bad_encoding()
{
    const char common[] =
        "latitude_e6=0&longitude_e6=0&"
        "units=metric&ntp_server=time.example";
    pf_web::WeatherConfigForm form{};
    char duplicate[256]{};
    std::snprintf(duplicate, sizeof(duplicate), "%s&units=metric", common);
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::duplicate_field,
        pf_web::parse_weather_config_form(
            duplicate,
            std::strlen(duplicate),
            form));
    const char unknown[] = "unknown=x";
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::unknown_field,
        pf_web::parse_weather_config_form(unknown, std::strlen(unknown), form));
    const char bad[] =
        "latitude_e6=%ZZ&longitude_e6=0&"
        "units=metric&ntp_server=time.example";
    TEST_ASSERT_EQUAL(
        pf_web::WeatherConfigParseStatus::bad_encoding,
        pf_web::parse_weather_config_form(bad, std::strlen(bad), form));
}

}  // namespace

int main(int, char**)
{
    UNITY_BEGIN();
    RUN_TEST(test_form_rejects_retired_key);
    RUN_TEST(test_form_accepts_keyless_settings);
    RUN_TEST(test_form_rejects_unknown_duplicate_and_bad_encoding);
    return UNITY_END();
}
