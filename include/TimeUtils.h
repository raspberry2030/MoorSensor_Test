#pragma once

#include <time.h>

// Reine Zeitfunktionen ohne Arduino-/ESP-Abhaengigkeit (auch fuer native Tests nutzbar).

inline bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

inline int daysInMonth(int year, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (month == 2 && isLeapYear(year)) ? 29 : days[month - 1];
}

// Rechnet eine UTC-Uhrzeit ohne mktime()/TZ-Umschaltung in Unix-Sekunden um.
// Vermeidet, dass andere Tasks (Display, CSV-Zeitstempel) kurzzeitig UTC statt CET sehen.
// Gregorianischer Algorithmus (days_from_civil); gueltig fuer Jahre >= 1970.
inline bool utcToEpoch(int year, int month, int day, int hour, int minute, int second, time_t& epoch) {
    if (year < 1970 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month) ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) return false;
    int y = month <= 2 ? year - 1 : year;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int mp = (month + 9) % 12;
    int doy = (153 * mp + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = static_cast<long long>(era) * 146097 + doe - 719468;
    epoch = static_cast<time_t>(days * 86400LL + hour * 3600LL + minute * 60LL + second);
    return true;
}
