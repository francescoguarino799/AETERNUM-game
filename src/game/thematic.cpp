#include "game/thematic.hpp"

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/date.hpp"

namespace aeternum::game {

namespace {

using json = nlohmann::json;

std::optional<Rgba> read_color(const json& j) {
    if (!j.is_array() || j.size() != 3) return std::nullopt;
    for (const json& v : j)
        if (!v.is_number_integer() || v.get<int>() < 0 || v.get<int>() > 255) return std::nullopt;
    return Rgba{j[0].get<std::uint8_t>(), j[1].get<std::uint8_t>(), j[2].get<std::uint8_t>(), 255};
}

std::string nation_name(const world::Campaign* c, const std::string& tag) {
    if (tag.empty()) return "il titolare";
    const world::Nation* n = c ? c->nation(tag) : nullptr;
    return n ? n->name : tag;
}

CardRow row(std::string label, std::string value, std::string note = {}, bool missing = false) { return {std::move(label), std::move(value), std::move(note), missing}; }

const world::ProvinceState* state_of(const ThemeContext& ctx, std::uint32_t province) {
    if (!ctx.campaign || province >= ctx.map.provinces.size()) return nullptr;
    return ctx.campaign->state(ctx.map.provinces[province].id);
}

// The religion of the owner's court: the first one the scenario lists.
std::string court_religion(const ThemeContext& ctx, const world::ProvinceState& st) {
    const world::Nation* n = st.owner.empty() ? nullptr : ctx.campaign->nation(st.owner);
    return n && !n->religions.empty() ? n->religions.front() : std::string{};
}

int development_of(const ThemeContext& ctx, const std::string& id) {
    if (!ctx.state) return -1;
    const auto it = ctx.state->provinces.find(id);
    return it == ctx.state->provinces.end() ? -1 : it->second.development;
}

std::string range_label(int lo, int hi) {
    if (hi < 0) return std::to_string(lo) + " e oltre";
    return lo == hi ? std::to_string(lo) : std::to_string(lo) + "–" + std::to_string(hi);
}

}  // namespace

std::optional<ThemeRules> load_theme_rules(const std::filesystem::path& file, geo::IssueLog& log) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        log.error("map_modes.missing", file.generic_string() + ": not found");
        return std::nullopt;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("map_modes.json", file.generic_string() + ": not a JSON object");
        return std::nullopt;
    }
    ThemeRules r;
    auto color = [&](const json& v, const std::string& what) -> std::optional<Rgba> {
        auto c = read_color(v);
        if (!c) log.error("map_modes.color", file.generic_string() + ": " + what + " is not [r, g, b]");
        return c;
    };
    try {
        if (auto c = color(j.at("no_data"), "no_data")) r.no_data = *c;
        const json& e = j.at("economy");
        r.economy_bounds = e.at("upper_bounds").get<std::vector<int>>();
        for (const json& c : e.at("colors"))
            if (auto x = color(c, "economy.colors")) r.economy_colors.push_back(*x);
        if (r.economy_colors.size() != r.economy_bounds.size() + 1 || !std::is_sorted(r.economy_bounds.begin(), r.economy_bounds.end()))
            log.error("map_modes.economy", file.generic_string() + ": economy needs ascending bounds and one colour more than the bounds");
        for (const auto& [name, c] : j.at("religion").at("colors").items())
            if (auto x = color(c, "religion " + name)) r.religion_colors[name] = *x;
        const json& v = j.at("evolution");
        if (auto c = color(v.at("unchanged"), "evolution.unchanged")) r.unchanged = *c;
        if (auto c = color(v.at("control_changed"), "evolution.control_changed")) r.control_changed = *c;
        if (auto c = color(v.at("occupied"), "evolution.occupied")) r.occupied = *c;
        r.development_bounds = v.at("development_upper_bounds").get<std::vector<int>>();
        for (const json& c : v.at("development"))
            if (auto x = color(c, "evolution.development")) r.development_colors.push_back(*x);
        if (r.development_colors.size() != r.development_bounds.size() + 1)
            log.error("map_modes.evolution", file.generic_string() + ": evolution needs one development colour more than the bounds");
    } catch (const json::exception& ex) {
        log.error("map_modes.json", file.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
    if (log.has_errors()) return std::nullopt;
    return r;
}

const char* theme_name(Theme t) {
    switch (t) {
        case Theme::Economy: return "Economia";
        case Theme::Religion: return "Religione";
        case Theme::Evolution: return "Evoluzione";
    }
    return "";
}

std::size_t economy_class(const ThemeRules& r, int development) {
    std::size_t k = 0;
    while (k < r.economy_bounds.size() && development > r.economy_bounds[k]) ++k;
    return std::min(k, r.economy_colors.empty() ? 0 : r.economy_colors.size() - 1);
}

Rgba religion_color(const ThemeRules& r, const std::string& religion) {
    if (const auto it = r.religion_colors.find(religion); it != r.religion_colors.end()) return it->second;
    // Not in the rules: a muted colour from the name, the same in every game.
    std::uint32_t h = 2166136261u;
    for (const char ch : religion) h = (h ^ static_cast<std::uint8_t>(ch)) * 16777619u;
    return Rgba{static_cast<std::uint8_t>(90 + h % 110), static_cast<std::uint8_t>(90 + (h >> 8) % 110), static_cast<std::uint8_t>(90 + (h >> 16) % 110), 255};
}

ThematicMap thematic_map(Theme theme, const ThemeContext& ctx, const ThemeRules& r) {
    ThematicMap out;
    out.theme = theme;
    const geo::MapLayer* layer = ctx.map.layer(world::layer_id::kProvinces);
    out.colors.assign(layer ? layer->features.size() : 0, r.no_data);
    std::map<std::string, std::size_t> by_label;  // legend entry index by label
    auto count = [&](Rgba c, const std::string& label) {
        auto [it, fresh] = by_label.emplace(label, out.legend.size());
        if (fresh) out.legend.push_back({c, label, 0});
        ++out.legend[it->second].provinces;
    };
    // Every class is listed even when no province is in it: the scale stays the same between games.
    if (theme == Theme::Economy) {
        out.title = "Sviluppo economico delle province";
        int lo = ctx.economy ? ctx.economy->development_base : 1;
        for (std::size_t k = 0; k < r.economy_colors.size(); ++k) {
            const int hi = k < r.economy_bounds.size() ? r.economy_bounds[k] : -1;
            const std::string label = "sviluppo " + range_label(lo, hi);
            by_label.emplace(label, out.legend.size());
            out.legend.push_back({r.economy_colors[k], label, 0});
            lo = hi + 1;
        }
        out.notes.push_back("Lo sviluppo misura tasse e produzione della provincia per il titolare (docs/economy.md); il passaggio del mouse mostra le entrate del mese.");
        out.notes.push_back("Commercio, rotte, mercati e risorse non sono simulati: la mappa non li mostra.");
    } else if (theme == Theme::Religion) {
        out.title = "Religione della corte del titolare";
        out.notes.push_back("Lo scenario registra la religione della corte di ogni Stato, non quella delle province o della popolazione: minoranze e religione locale non sono nei dati.");
        out.notes.push_back("La religione non cambia durante la partita: non esiste ancora una simulazione religiosa.");
    } else {
        out.title = "Che cosa è cambiato dall'inizio della partita";
        out.legend.push_back({r.occupied, "occupata ora", 0});
        out.legend.push_back({r.control_changed, "controllo cambiato, poi tornato", 0});
        int lo = 1;
        for (std::size_t k = 0; k < r.development_colors.size(); ++k) {
            const int hi = k < r.development_bounds.size() ? r.development_bounds[k] : -1;
            out.legend.push_back({r.development_colors[k], "sviluppo +" + range_label(lo, hi), 0});
            lo = hi + 1;
        }
        out.legend.push_back({r.unchanged, "nessun cambiamento registrato", 0});
        for (std::size_t i = 0; i < out.legend.size(); ++i) by_label[out.legend[i].label] = i;
        out.notes.push_back("Registrato quando accade: investimenti, occupazioni, liberazioni e paci. Popolazione e prosperità non sono simulate.");
        out.notes.push_back("Un salvataggio precedente al formato 7 riparte da zero: ciò che accadde prima non era registrato.");
    }
    const std::string kNoData = "nessun dato";
    for (std::uint32_t i = 0; i < ctx.map.provinces.size(); ++i) {
        const world::ProvinceRecord& p = ctx.map.provinces[i];
        if (p.feature >= out.colors.size()) continue;
        const world::ProvinceState* st = state_of(ctx, i);
        std::optional<std::pair<Rgba, std::string>> pick;
        if (st && !st->owner.empty()) {
            if (theme == Theme::Economy) {
                const int d = development_of(ctx, p.id);
                if (d >= 0) {
                    const std::size_t k = economy_class(r, d);
                    if (k < r.economy_colors.size()) pick = {{r.economy_colors[k], out.legend[k].label}};
                }
            } else if (theme == Theme::Religion) {
                const std::string rel = court_religion(ctx, *st);
                if (!rel.empty()) pick = {{religion_color(r, rel), rel}};
            } else if (ctx.state) {
                const bool occupied = !st->controller.empty() && st->controller != st->owner;
                const auto h = ctx.state->province_history.find(p.id);
                bool control = false;
                int gained = 0;
                if (h != ctx.state->province_history.end()) {
                    for (const sim::ProvinceChange& c : h->second.changes) control = control || c.kind == "controller";
                    const int d = development_of(ctx, p.id);
                    if (h->second.initial_development >= 0 && d >= 0) gained = d - h->second.initial_development;
                }
                const std::size_t base = 2;  // after "occupata ora" and "controllo cambiato"
                if (occupied) pick = {{r.occupied, out.legend[0].label}};
                else if (control) pick = {{r.control_changed, out.legend[1].label}};
                else if (gained > 0) {
                    std::size_t k = 0;
                    while (k < r.development_bounds.size() && gained > r.development_bounds[k]) ++k;
                    pick = {{r.development_colors[k], out.legend[base + k].label}};
                } else pick = {{r.unchanged, out.legend.back().label}};
            }
        }
        if (pick) {
            out.colors[p.feature] = pick->first;
            count(pick->first, pick->second);
            ++out.with_data;
        } else {
            out.colors[p.feature] = r.no_data;
            ++out.without_data;
        }
    }
    if (theme == Theme::Religion)  // most provinces first, then by name
        std::stable_sort(out.legend.begin(), out.legend.end(), [](const LegendEntry& a, const LegendEntry& b) {
            return a.provinces != b.provinces ? a.provinces > b.provinces : a.label < b.label;
        });
    if (out.without_data > 0) out.legend.push_back({r.no_data, kNoData + (theme == Theme::Evolution && !ctx.state ? " (nessuna partita in corso)" : " (senza titolare o fuori dalla simulazione)"), out.without_data});
    return out;
}

std::vector<CardRow> theme_rows(Theme theme, const ThemeContext& ctx, std::uint32_t province) {
    std::vector<CardRow> rows;
    const world::ProvinceState* st = state_of(ctx, province);
    if (!st || st->owner.empty()) {
        rows.push_back(row("Dati", "nessun titolare nello scenario", "la mappa non ha dati per questa provincia", true));
        return rows;
    }
    const std::string& id = ctx.map.provinces[province].id;
    if (theme == Theme::Economy) {
        const int d = development_of(ctx, id);
        if (d < 0) {
            rows.push_back(row("Sviluppo", "fuori dalla simulazione", "", true));
            return rows;
        }
        const bool coastal = ctx.state->provinces.at(id).coastal;
        rows.push_back(row("Sviluppo", std::to_string(d), coastal ? "costiera: produzione maggiorata" : "interna"));
        if (ctx.economy) {
            const sim::Ledger l = sim::province_income(*ctx.state, *ctx.economy, id);
            rows.push_back(row("Entrate del mese", sim::format_money(l.income()) + " ducati",
                               "tasse " + sim::format_money(l.tax) + ", produzione " + sim::format_money(l.production) + "; con tasse e stabilità di " + nation_name(ctx.campaign, st->owner)));
        }
        rows.push_back(row("Commercio", "non simulato", "rotte, mercati e risorse non esistono ancora nel gioco", true));
    } else if (theme == Theme::Religion) {
        const world::Nation* n = ctx.campaign->nation(st->owner);
        if (!n || n->religions.empty()) {
            rows.push_back(row("Religione della corte", "non documentata", "", true));
        } else {
            std::string others;
            for (std::size_t k = 1; k < n->religions.size(); ++k) others += (others.empty() ? "" : ", ") + n->religions[k];
            rows.push_back(row("Religione della corte", n->religions.front(), others.empty() ? "di " + n->name : "di " + n->name + "; anche " + others));
        }
        rows.push_back(row("Religione della provincia", st->religion.empty() ? "non nei dati" : st->religion, "lo scenario non registra la religione della popolazione", st->religion.empty()));
    } else {
        const bool occupied = !st->controller.empty() && st->controller != st->owner;
        rows.push_back(row("Controllo", occupied ? "occupata da " + nation_name(ctx.campaign, st->controller) : "il titolare", "titolare: " + nation_name(ctx.campaign, st->owner)));
        if (!ctx.state) return rows;
        const auto h = ctx.state->province_history.find(id);
        const int d = development_of(ctx, id);
        if (h == ctx.state->province_history.end() || h->second.changes.empty()) {
            rows.push_back(row("Cambiamenti", "nessuno registrato", d >= 0 ? "sviluppo " + std::to_string(d) : ""));
        } else {
            const sim::ProvinceTimeline& t = h->second;
            if (t.initial_development >= 0 && d >= 0)
                rows.push_back(row("Sviluppo", std::to_string(t.initial_development) + " → " + std::to_string(d), "all'inizio del registro e oggi"));
            const sim::ProvinceChange& last = t.changes.back();
            const std::string what = last.kind == "development" ? "sviluppo " + std::to_string(last.before) + " → " + std::to_string(last.after)
                                                                  : (last.to.empty() ? "tornata a " + nation_name(ctx.campaign, st->owner) : "occupata da " + nation_name(ctx.campaign, last.to));
            rows.push_back(row("Ultimo cambiamento", what, sim::format_it(sim::from_serial(last.day))));
        }
    }
    return rows;
}

int range_start_day(const sim::GameState& s, HistoryRange range) {
    const sim::Date today = s.date();
    switch (range) {
        case HistoryRange::Game: return s.start_day;
        case HistoryRange::TenYears: return std::max(s.start_day, sim::to_serial(sim::Date{today.year - 10, today.month, std::min(today.day, 28)}));
        case HistoryRange::OneYear: return std::max(s.start_day, sim::to_serial(sim::Date{today.year - 1, today.month, std::min(today.day, 28)}));
    }
    return s.start_day;
}

ProvinceSeries development_series(const sim::GameState& s, const world::Campaign& c, const std::string& province, int from_day) {
    ProvinceSeries out;
    const auto pe = s.provinces.find(province);
    const int now = pe == s.provinces.end() ? 0 : pe->second.development;
    const auto h = s.province_history.find(province);
    int value = now;
    std::vector<const sim::ProvinceChange*> devs;
    if (h != s.province_history.end()) {
        out.recorded = !h->second.changes.empty();
        out.truncated = h->second.changes.size() >= sim::kProvinceHistoryMax;
        if (h->second.initial_development >= 0) value = h->second.initial_development;
        for (const sim::ProvinceChange& ch : h->second.changes)
            if (ch.kind == "development") devs.push_back(&ch);
    }
    // The value at from_day: the last change before it says it, else the initial one.
    for (const sim::ProvinceChange* ch : devs)
        if (ch->day < from_day) value = ch->after;
    out.points.push_back({from_day, value});
    for (const sim::ProvinceChange* ch : devs) {
        if (ch->day < from_day) continue;
        out.points.push_back({ch->day, ch->before});
        out.points.push_back({ch->day, ch->after});
        value = ch->after;
    }
    out.points.push_back({std::max(from_day, s.today), devs.empty() ? now : value});
    out.start = out.points.front().value;
    out.end = out.points.back().value;
    out.low = out.high = out.start;
    for (const SeriesPoint& p : out.points) {
        out.low = std::min(out.low, p.value);
        out.high = std::max(out.high, p.value);
    }
    if (h != s.province_history.end())
        for (auto it = h->second.changes.rbegin(); it != h->second.changes.rend() && out.events.size() < 6; ++it) {
            if (it->day < from_day) break;
            const std::string when = sim::format_it(sim::from_serial(it->day));
            if (it->kind == "development") out.events.push_back(when + ": sviluppo " + std::to_string(it->before) + " → " + std::to_string(it->after));
            else if (it->to.empty()) out.events.push_back(when + ": liberata, torna al titolare");
            else out.events.push_back(when + ": occupata da " + nation_name(&c, it->to));
        }
    return out;
}

void add_evolution_section(StateCard& card, const sim::GameState& s, const world::Campaign& c, const std::string& province, HistoryRange range) {
    CardTab* tab = nullptr;
    for (CardTab& t : card.tabs)
        if (t.title == "Provincia") tab = &t;
    if (!tab) return;
    const ProvinceSeries series = development_series(s, c, province, range_start_day(s, range));
    CardSection sec{"Evoluzione dello sviluppo", {}};
    const char* span = range == HistoryRange::Game ? "dall'inizio della partita" : (range == HistoryRange::TenYears ? "negli ultimi 10 anni" : "nell'ultimo anno");
    sec.rows.push_back(row("Sviluppo", std::to_string(series.start) + " → " + std::to_string(series.end), std::string(span) + "; punti di sviluppo"));
    if (!series.recorded) sec.rows.push_back(row("Registro", "nessun cambiamento", "dall'inizio del registro (partita o caricamento di un salvataggio precedente al formato 7)"));
    if (series.truncated) sec.rows.push_back(row("Registro", "parziale", "solo gli ultimi " + std::to_string(sim::kProvinceHistoryMax) + " cambiamenti"));
    for (const std::string& e : series.events) sec.rows.push_back(row("", e));
    CardChart chart{sec.title, {}, "sviluppo"};
    for (const SeriesPoint& p : series.points) chart.points.push_back({p.day, p.value});
    card.charts.push_back(std::move(chart));
    tab->sections.insert(tab->sections.begin() + std::min<std::ptrdiff_t>(1, static_cast<std::ptrdiff_t>(tab->sections.size())), std::move(sec));
    tab->actions.push_back({"view:range:game", "Intera partita", range != HistoryRange::Game, range == HistoryRange::Game ? "già mostrata" : ""});
    tab->actions.push_back({"view:range:10y", "Ultimi 10 anni", range != HistoryRange::TenYears, range == HistoryRange::TenYears ? "già mostrata" : ""});
    tab->actions.push_back({"view:range:1y", "Ultimo anno", range != HistoryRange::OneYear, range == HistoryRange::OneYear ? "già mostrata" : ""});
}

}  // namespace aeternum::game
