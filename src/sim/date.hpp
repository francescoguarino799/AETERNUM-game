#pragma once
// Dates of the campaign (docs/simulation.md): the only place where calendar
// arithmetic lives. The simulation counts whole days: a date is stored as a
// serial day number (days since 1970-01-01). The calendar is the proleptic
// Gregorian one, as the milestone-1 prototype; historical Julian dates of the
// sources are not converted. Another calendar would be a new CalendarKind
// handled by these functions only: no other module does date arithmetic.

#include <compare>
#include <optional>
#include <string>
#include <string_view>

namespace aeternum::sim {

enum class CalendarKind { Gregorian };

struct Date {
    int year = 1444;
    int month = 1;
    int day = 1;
    friend bool operator==(const Date&, const Date&) = default;
    friend auto operator<=>(const Date& a, const Date& b) {
        if (a.year != b.year) return a.year <=> b.year;
        if (a.month != b.month) return a.month <=> b.month;
        return a.day <=> b.day;
    }
};

[[nodiscard]] bool is_leap_year(int year);
[[nodiscard]] int days_in_month(int year, int month);
[[nodiscard]] bool valid(const Date& date);
[[nodiscard]] int to_serial(const Date& date);
[[nodiscard]] Date from_serial(int serial);
[[nodiscard]] Date add_days(const Date& date, int days);
[[nodiscard]] int days_between(const Date& from, const Date& to);  // to - from, in days
// "YYYY-MM-DD" only: partial dates ("1447", "1447-02") are not exact days.
[[nodiscard]] std::optional<Date> parse_date(std::string_view text);
[[nodiscard]] std::string format_iso(const Date& date);  // 1444-01-01
[[nodiscard]] std::string format_it(const Date& date);   // 1 gennaio 1444

}  // namespace aeternum::sim
