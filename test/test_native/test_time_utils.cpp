// Native Unit-Tests fuer include/TimeUtils.h
// Ausfuehren (benoetigt einen Host-Compiler, z. B. gcc/MinGW): platformio test -e native

#include <unity.h>
#include "TimeUtils.h"

void setUp() {}
void tearDown() {}

static void expectEpoch(int y, int mo, int d, int h, int mi, int s, long long expected) {
    time_t epoch = 0;
    TEST_ASSERT_TRUE(utcToEpoch(y, mo, d, h, mi, s, epoch));
    TEST_ASSERT_EQUAL_INT64(expected, static_cast<long long>(epoch));
}

void test_unix_epoch_start() { expectEpoch(1970, 1, 1, 0, 0, 0, 0); }
void test_year_2000_march() { expectEpoch(2000, 3, 1, 0, 0, 0, 951868800LL); }
void test_leap_day_2024() { expectEpoch(2024, 2, 29, 0, 0, 0, 1709164800LL); }
void test_known_date_2026() { expectEpoch(2026, 11, 9, 0, 0, 0, 1794182400LL); }
void test_time_of_day() { expectEpoch(2026, 11, 9, 12, 34, 56, 1794182400LL + 12 * 3600 + 34 * 60 + 56); }

void test_rejects_invalid_dates() {
    time_t epoch = 0;
    TEST_ASSERT_FALSE(utcToEpoch(2023, 2, 29, 0, 0, 0, epoch));  // kein Schaltjahr
    TEST_ASSERT_FALSE(utcToEpoch(2100, 2, 29, 0, 0, 0, epoch));  // 2100 ist kein Schaltjahr
    TEST_ASSERT_FALSE(utcToEpoch(2026, 4, 31, 0, 0, 0, epoch));
    TEST_ASSERT_FALSE(utcToEpoch(2026, 13, 1, 0, 0, 0, epoch));
    TEST_ASSERT_FALSE(utcToEpoch(2026, 1, 1, 24, 0, 0, epoch));
    TEST_ASSERT_FALSE(utcToEpoch(1969, 12, 31, 23, 59, 59, epoch));
}

void test_leap_year_rules() {
    TEST_ASSERT_TRUE(isLeapYear(2000));
    TEST_ASSERT_TRUE(isLeapYear(2024));
    TEST_ASSERT_FALSE(isLeapYear(1900));
    TEST_ASSERT_FALSE(isLeapYear(2026));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_unix_epoch_start);
    RUN_TEST(test_year_2000_march);
    RUN_TEST(test_leap_day_2024);
    RUN_TEST(test_known_date_2026);
    RUN_TEST(test_time_of_day);
    RUN_TEST(test_rejects_invalid_dates);
    RUN_TEST(test_leap_year_rules);
    return UNITY_END();
}
