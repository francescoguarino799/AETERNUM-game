#include "sim/date.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace aeternum::sim {

namespace {
constexpr const char* kMonths[] = {"gennaio", "febbraio", "marzo",     "aprile",  "maggio",   "giugno",
                                   "luglio",  "agosto",   "settembre", "ottobre", "novembre", "dicembre"};
}  // namespace

bool is_leap_year(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int days_in_month(int y, int m) {
    switch (m) {
        case 2: return is_leap_year(y) ? 29 : 28;
        case 4: case 6: case 9: case 11: return 30;
        default: return 31;
    }
}

bool valid(const Date& d) { return d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= days_in_month(d.year, d.month); }

// Days from civil (H. Hinnant's algorithm), exact for any proleptic Gregorian date.
int to_serial(const Date& d) {
    const int y = d.year - (d.month <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int mp = (d.month + 9) % 12;
    const int doy = (153 * mp + 2) / 5 + d.day - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

Date from_serial(int z) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int day = doy - (153 * mp + 2) / 5 + 1;
    const int month = mp < 10 ? mp + 3 : mp - 9;
    return {yoe + era * 400 + (month <= 2 ? 1 : 0), month, day};
}

Date add_days(const Date& d, int days) { return from_serial(to_serial(d) + days); }

int days_between(const Date& from, const Date& to) { return to_serial(to) - to_serial(from); }

std::optional<Date> parse_date(std::string_view t) {
    if (t.size() != 10 || t[4] != '-' || t[7] != '-') return std::nullopt;
    Date d;
    auto num = [&](std::size_t at, std::size_t len, int& out) {
        const auto r = std::from_chars(t.data() + at, t.data() + at + len, out);
        return r.ec == std::errc{} && r.ptr == t.data() + at + len;
    };
    if (!num(0, 4, d.year) || !num(5, 2, d.month) || !num(8, 2, d.day) || !valid(d)) return std::nullopt;
    return d;
}

std::string format_iso(const Date& d) {
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", d.year, d.month, d.day);
    return b;
}

std::string format_it(const Date& d) {
    return std::to_string(d.day) + " " + kMonths[std::clamp(d.month, 1, 12) - 1] + " " + std::to_string(d.year);
}

}  // namespace aeternum::sim
