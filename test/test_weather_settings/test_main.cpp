#include <cstring>

#include <unity.h>

#include "pf_config/weather_settings.hpp"

extern "C" void setUp() {}
extern "C" void tearDown() {}

namespace {

void test_defaults_are_valid()
{
    pf_config::WeatherSettings settings{};
    TEST_ASSERT_TRUE(pf_config::weather_settings_valid(settings));
    TEST_ASSERT_EQUAL_STRING("metric", settings.units);
    TEST_ASSERT_EQUAL_STRING("pool.ntp.org", settings.ntp_server);
    TEST_ASSERT_FALSE(settings.enabled);
}

void test_weather_settings_round_trip_and_crc_rejects_mutation()
{
    pf_config::WeatherSettings source{};
    source.enabled = true;
    source.latitude_e6 = 22'627'000;
    source.longitude_e6 = 120'301'000;
    std::strcpy(source.units, "imperial");

    pf_config::WeatherSettingsBlob blob{};
    TEST_ASSERT_TRUE(pf_config::encode_weather_settings(source, blob));
    pf_config::WeatherSettings decoded{};
    TEST_ASSERT_TRUE(pf_config::decode_weather_settings(blob, decoded));
    TEST_ASSERT_TRUE(decoded.enabled);
    TEST_ASSERT_EQUAL_UINT16(3, blob.version);
    blob.version = 2;
    blob.reserved = 0;
    std::strcpy(blob.legacy_key, "abcdefgh12345678");
    blob.crc32 = pf_config::weather_settings_crc32(blob);
    TEST_ASSERT_TRUE(pf_config::decode_weather_settings(blob, decoded));
    TEST_ASSERT_TRUE(decoded.enabled);
    blob.legacy_key[1] = '\0';
    blob.crc32 = pf_config::weather_settings_crc32(blob);
    TEST_ASSERT_FALSE(pf_config::decode_weather_settings(blob, decoded));
    blob.legacy_key[0] = '\0';
    blob.crc32 = pf_config::weather_settings_crc32(blob);
    TEST_ASSERT_TRUE(pf_config::decode_weather_settings(blob, decoded));
    TEST_ASSERT_FALSE(decoded.enabled);
    TEST_ASSERT_EQUAL_INT32(source.latitude_e6, decoded.latitude_e6);
    TEST_ASSERT_EQUAL_INT32(source.longitude_e6, decoded.longitude_e6);
    TEST_ASSERT_EQUAL_STRING(source.units, decoded.units);

    blob.units[0] ^= 0x01;
    TEST_ASSERT_FALSE(pf_config::decode_weather_settings(blob, decoded));
}

void test_invalid_ranges_and_units_are_rejected()
{
    pf_config::WeatherSettings settings{};
    settings.latitude_e6 = 90'000'001;
    TEST_ASSERT_FALSE(pf_config::weather_settings_valid(settings));

    settings = {};
    settings.longitude_e6 = -180'000'001;
    TEST_ASSERT_FALSE(pf_config::weather_settings_valid(settings));

    settings = {};
    std::strcpy(settings.units, "kelvin");
    TEST_ASSERT_FALSE(pf_config::weather_settings_valid(settings));
}

void test_blob_requires_bounded_terminated_text_and_clears_key_tail()
{
    pf_config::WeatherSettings source{};
    source.enabled = true;
    pf_config::WeatherSettingsBlob blob{};
    std::memset(blob.legacy_key, 0xA5, sizeof(blob.legacy_key));
    TEST_ASSERT_TRUE(pf_config::encode_weather_settings(source, blob));
    for (std::size_t index = 0U; index < sizeof(blob.legacy_key); ++index) {
        TEST_ASSERT_EQUAL_UINT8(0U, blob.legacy_key[index]);
    }

    std::memset(blob.units, 'x', sizeof(blob.units));
    blob.crc32 = pf_config::weather_settings_crc32(blob);
    pf_config::WeatherSettings decoded{};
    TEST_ASSERT_FALSE(pf_config::decode_weather_settings(blob, decoded));
}

}  // namespace

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_defaults_are_valid);
    RUN_TEST(test_weather_settings_round_trip_and_crc_rejects_mutation);
    RUN_TEST(test_invalid_ranges_and_units_are_rejected);
    RUN_TEST(test_blob_requires_bounded_terminated_text_and_clears_key_tail);
    return UNITY_END();
}
