#include "game/ruler_identity.hpp"

#include <array>
#include <cctype>

#include "sim/dynasty.hpp"

namespace aeternum::game {

namespace {

struct Ymd {
    int y = 0, m = 0, d = 0;
};

bool julian_leap(int y) { return y % 4 == 0; }
int julian_days(int y, int m) {
    static constexpr std::array<int, 12> kDays{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && julian_leap(y) ? 29 : kDays[static_cast<std::size_t>(m - 1)];
}

// The Julian date of a Gregorian one, through the Julian day number.
Ymd gregorian_to_julian(const Ymd& g) {
    const int a = (14 - g.m) / 12, y = g.y + 4800 - a, m = g.m + 12 * a - 3;
    const long jdn = g.d + (153 * m + 2) / 5 + 365L * y + y / 4 - y / 100 + y / 400 - 32045;
    const long c = jdn + 32082, d = (4 * c + 3) / 1461, e = c - 1461 * d / 4, mm = (5 * e + 2) / 153;
    return {static_cast<int>(d - 4800 + mm / 10), static_cast<int>(mm + 3 - 12 * (mm / 10)), static_cast<int>(e - (153 * mm + 2) / 5 + 1)};
}

int age_on(const Ymd& b, const sim::Date& t) {
    const bool before_birthday = t.month < b.m || (t.month == b.m && t.day < b.d);
    return t.year - b.y - (before_birthday ? 1 : 0);
}

std::optional<Ymd> parse(const std::string& iso, int& precision) {
    auto num = [&](std::size_t at, std::size_t n) -> std::optional<int> {
        if (iso.size() < at + n) return std::nullopt;
        int v = 0;
        for (std::size_t i = at; i < at + n; ++i) {
            if (!std::isdigit(static_cast<unsigned char>(iso[i]))) return std::nullopt;
            v = v * 10 + (iso[i] - '0');
        }
        return v;
    };
    const auto y = num(0, 4);
    if (!y) return std::nullopt;
    precision = 9;
    Ymd out{*y, 0, 0};
    if (iso.size() >= 7 && iso[4] == '-') {
        const auto m = num(5, 2);
        if (!m || *m < 1 || *m > 12) return std::nullopt;
        out.m = *m;
        precision = 10;
        if (iso.size() >= 10 && iso[7] == '-') {
            const auto d = num(8, 2);
            if (!d || *d < 1 || *d > julian_days(out.y, out.m)) return std::nullopt;
            out.d = *d;
            precision = 11;
        }
    }
    return out;
}

std::string capitalised(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

const char* const kMonths[] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"};

}  // namespace

std::optional<int> documented_age(const std::string& birth, const std::string& calendar, const sim::Date& today) {
    int precision = 0;
    const auto b = parse(birth, precision);
    if (!b) return std::nullopt;
    std::vector<Ymd> ends;  // the earliest and the latest day the date allows
    if (precision == 11) {
        ends = {*b};
        if (calendar == "gregorian" && b->y < 1582) ends.push_back(gregorian_to_julian(*b));
    } else if (precision == 10) {
        ends = {{b->y, b->m, 1}, {b->y, b->m, julian_days(b->y, b->m)}};
    } else {
        ends = {{b->y, 1, 1}, {b->y, 12, 31}};
    }
    const int first = age_on(ends.front(), today);
    for (const Ymd& e : ends)
        if (age_on(e, today) != first) return std::nullopt;
    if (first < 0) return std::nullopt;
    return first;
}

std::vector<std::string> RulerIdentity::tooltip() const {
    std::vector<std::string> out{full_name};
    if (!title.empty()) out.push_back(capitalised(title));
    for (const std::string* s : {&age, &religion, &culture, &origin})
        if (!s->empty()) out.push_back(*s);
    return out;
}

RulerIdentity ruler_identity(const sim::GameState& state, const std::string& tag) {
    RulerIdentity id;
    const world::Nation* n = state.campaign.nation(tag);
    const auto court = state.courts.find(tag);
    const sim::Character* c = sim::ruler_of(state, tag);
    if (c && c->alive()) {
        id.person = true;
        id.generated = !c->historical;
        id.short_name = c->short_name.empty() ? c->name : c->short_name;
        id.full_name = c->full_name.empty() ? c->name : c->full_name;
        id.title = court != state.courts.end() ? court->second.title : "";
        const bool f = c->sex == 'f';
        if (id.generated) {
            id.age = "Età: " + std::to_string(sim::age_of(state, *c)) + " anni";
            id.religion = "Religione: non documentata";
            id.culture = "Cultura: non documentata";
            id.origin = "Personaggio generato dal gioco, non storico";
            return id;
        }
        int precision = 0;
        const auto b = parse(c->birth_date, precision);
        if (const auto age = documented_age(c->birth_date, c->birth_calendar, state.date())) {
            id.age = "Età: " + std::to_string(*age) + (*age == 1 ? " anno" : " anni");
        } else if (b && precision == 10) {
            id.age = "Età: non determinabile (" + std::string(f ? "nata" : "nato") + " nel " + kMonths[b->m - 1] + " " + std::to_string(b->y) + ", giorno non documentato)";
        } else if (b) {
            id.age = "Età: non determinabile (" + std::string(f ? "nata" : "nato") + " nel " + std::to_string(b->y) + ", giorno non documentato)";
        } else {
            id.age = "Età: sconosciuta (data di nascita non documentata)";
        }
        id.religion = "Religione: " + (c->religion.empty() ? std::string("non documentata") : c->religion);
        id.culture = "Cultura: " + (c->culture.empty() ? std::string("non documentata") : c->culture);
        id.origin = c->person.empty() ? "Personaggio storico (dati dello scenario del " + state.campaign.start_date.substr(0, 4) + ")" : "Personaggio storico · Wikidata " + c->person;
        return id;
    }
    // No one rules: what the scenario says governs.
    const std::string kind = n ? n->government_kind : "";
    const std::string office = n ? n->government_office : "";
    id.title = office;
    if (kind == "collective") id.full_name = "Governo collegiale";
    else if (kind == "vacant") id.full_name = "Carica vacante";
    else if (kind == "disputed") id.full_name = "Capo conteso";
    else id.full_name = "Governante non identificato";
    if (kind == "collective" || kind == "vacant" || kind == "disputed") id.short_name = office;
    id.origin = n ? n->government_note : "";
    return id;
}

}  // namespace aeternum::game
