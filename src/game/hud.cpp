#include "game/hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <set>

#include "sim/currency.hpp"

#include "game/politics.hpp"

namespace aeternum::game {

namespace {

std::string signed_money(sim::Money m) { return (m >= 0 ? "+" : "") + sim::format_money(m); }

std::string points(std::int64_t thousandths) {
    char b[16];
    std::snprintf(b, sizeof b, "%+.2f", static_cast<double>(thousandths) / 1000.0);
    std::string s = b;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

std::string thousands(long long n) {
    std::string digits = std::to_string(n < 0 ? -n : n), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += '.';
        out += digits[i];
    }
    return (n < 0 ? "-" : "") + out;
}

std::string nation_name(const world::Campaign& c, const std::string& tag) {
    const world::Nation* n = c.nation(tag);
    return n ? n->name : tag;
}

CardRow row(std::string label, std::string value, std::string note = {}) {
    const bool missing = value.empty();
    return CardRow{std::move(label), missing ? std::string(kNotDocumented) : std::move(value), std::move(note), missing};
}

bool hostile(std::string_view type) { return type == "war" || type == "civil_war" || type == "ritual_war" || type == "rivalry"; }

}  // namespace

std::vector<Indicator> strategic_indicators(const sim::GameState& s, const sim::EconomyRules* rules, const std::string& tag) {
    std::vector<Indicator> out;
    const auto country = s.countries.find(tag);
    if (tag.empty() || s.campaign.nation(tag) == nullptr) return out;
    if (rules != nullptr && country != s.countries.end()) {
        const sim::CountryEconomy& c = country->second;
        const sim::Ledger f = sim::forecast(s, *rules, tag);
        out.push_back({IndicatorIcon::Treasury, sim::format_money(c.treasury), signed_money(f.balance()), f.balance() > 0 ? 1 : (f.balance() < 0 ? -1 : 0),
                       "Tesoro: " + sim::format_national(s, tag, c.treasury) + " (" + sim::format_money(sim::treasury_account(s, tag)) + " ducati di conto)",
                       "Previsione del mese in ducati di conto: entrate " + sim::format_money(f.income()) + ", uscite " + sim::format_money(f.expenses()) +
                           ", saldo " + signed_money(f.balance()) + ". Dettagli nella scheda Economia."});
        out.push_back({IndicatorIcon::Stability, points(c.stability), "", c.stability > 0 ? 1 : (c.stability < 0 ? -1 : 0),
                       "Stabilità " + points(c.stability),
                       "Da " + points(rules->stability_min) + " a " + points(rules->stability_max) + ". Ogni punto cambia le entrate del " +
                           std::to_string(rules->income_per_stability_point_permille / 10) + "%; le tasse la muovono ogni mese."});
        if (c.debt() > 0)
            out.push_back({IndicatorIcon::Debt, sim::format_money(c.debt()), "", -1, "Debito: " + sim::format_national(s, tag, c.debt()),
                           std::to_string(c.loans.size()) + (c.loans.size() == 1 ? " prestito" : " prestiti") + "; gli interessi si pagano ogni mese."});
    }
    int provinces = 0, controlled = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner == tag) ++provinces;
        if (p.owner == tag && !p.controller.empty() && p.controller != tag) ++controlled;
    }
    out.push_back({IndicatorIcon::Provinces, std::to_string(provinces), controlled > 0 ? "-" + std::to_string(controlled) : "", controlled > 0 ? -1 : 0,
                   std::to_string(provinces) + " province",
                   controlled > 0 ? std::to_string(controlled) + " occupate da un nemico: restano dello Stato, ma non le controlla."
                                  : "Province possedute nello scenario in corso."});
    int regiments = 0, men = 0, armies = 0, training = 0;
    for (const auto& [id, a] : s.armies) {
        if (a.owner != tag) continue;
        ++armies;
        regiments += static_cast<int>(a.regiments.size());
        men += a.men();
    }
    for (const auto& [id, r] : s.recruitments) training += r.owner == tag ? 1 : 0;
    out.push_back({IndicatorIcon::Army, thousands(men), training > 0 ? "+" + std::to_string(training) : "", training > 0 ? 1 : 0,
                   thousands(men) + " uomini",
                   std::to_string(regiments) + " reggimenti in " + std::to_string(armies) + (armies == 1 ? " esercito" : " eserciti") +
                       (training > 0 ? "; " + std::to_string(training) + " in addestramento" : "") + "."});
    std::set<std::string> enemies;
    for (const world::Relation& r : s.campaign.relations) {
        if (r.type != "war") continue;
        if (r.a == tag) enemies.insert(r.b);
        if (r.b == tag) enemies.insert(r.a);
    }
    std::string names;
    for (const std::string& e : enemies) names += (names.empty() ? "" : ", ") + nation_name(s.campaign, e);
    out.push_back({IndicatorIcon::Wars, std::to_string(enemies.size()), "", enemies.empty() ? 0 : -1,
                   enemies.empty() ? "In pace" : (enemies.size() == 1 ? "1 guerra" : std::to_string(enemies.size()) + " guerre"),
                   enemies.empty() ? "Nessuna guerra in corso." : "In guerra con: " + names + "."});
    return out;
}

std::vector<RelationMark> relation_marks(const world::Campaign& c, const std::string& tag) {
    std::vector<RelationMark> out;
    std::set<std::pair<std::string, int>> seen;
    for (const world::Relation& r : c.relations) {
        if (r.a != tag && r.b != tag) continue;
        const bool subject = r.a == tag;
        const std::string other = subject ? r.b : r.a;
        if (other.empty() || other == tag || c.nation(other) == nullptr) continue;
        const RelationSide side = hostile(r.type) ? RelationSide::Hostile : RelationSide::Bond;
        if (!seen.insert({other, static_cast<int>(side)}).second) continue;
        out.push_back({other, std::string(relation_label(r.type, subject)), side});
    }
    return out;
}

void add_province_tab(StateCard& card, const world::Campaign& c, const world::WorldMap& map, std::uint32_t index, const sim::GameState* s,
                      const sim::MilitaryRules* military) {
    if (index >= map.provinces.size()) return;
    const world::ProvinceRecord& p = map.provinces[index];
    const world::ProvinceState* st = c.state(p.id);
    CardTab tab{"Provincia", {}, {}};
    CardSection who{p.name, {}};
    const std::string owner = st ? st->owner : std::string{};
    who.rows.push_back(row("Titolare", owner.empty() ? "nessuno Stato nello scenario" : nation_name(c, owner), "proprietà legale"));
    const bool occupied = st && !st->controller.empty() && st->controller != st->owner;
    who.rows.push_back(row("Controllo", occupied ? nation_name(c, st->controller) : (owner.empty() ? "nessuno" : "il titolare"),
                           occupied ? "occupata: il titolare resta lo stesso" : ""));
    if (const world::Nation* n = owner.empty() ? nullptr : c.nation(owner); n && n->capital == p.id)
        who.rows.push_back(row("Capitale", n->capital_name.empty() ? p.name : n->capital_name, "capitale dello Stato titolare"));
    if (st) {
        who.rows.push_back(row("Attribuzione", std::string(attribution_label(st->attribution)), std::string(confidence_label(st->confidence))));
        if (!st->culture.empty()) who.rows.push_back(row("Cultura", st->culture));
        if (!st->religion.empty()) who.rows.push_back(row("Religione", st->religion));
        if (st->population) who.rows.push_back(row("Popolazione", thousands(*st->population)));
        if (!st->peoples.empty()) {
            std::string list;
            for (const std::string& x : st->peoples) list += (list.empty() ? "" : ", ") + x;
            who.rows.push_back(row("Popoli", list));
        }
    }
    tab.sections.push_back(std::move(who));
    if (s) {
        CardSection now{"Nella partita", {}};
        if (const auto e = s->provinces.find(p.id); e != s->provinces.end())
            now.rows.push_back(row("Sviluppo", std::to_string(e->second.development), e->second.coastal ? "costiera" : "interna"));
        if (const auto o = s->occupations.find(p.id); o != s->occupations.end()) {
            const int need = military ? military->occupation_days : 30;
            now.rows.push_back(row("Occupazione in corso", nation_name(c, o->second.tag),
                                   std::to_string(o->second.days) + " giorni su " + std::to_string(need) + ": non è ancora occupata"));
        }
        int present = 0;
        bool enemy_here = false;
        for (const auto& [id, a] : s->armies) {
            if (a.province != p.id) continue;
            ++present;
            enemy_here = enemy_here || (!owner.empty() && a.owner != owner);
            now.rows.push_back(row("Esercito " + std::to_string(a.id), nation_name(c, a.owner),
                                   std::to_string(a.regiments.size()) + " reggimenti, " + thousands(a.men()) + " uomini" +
                                       (a.battle != 0 ? ", in battaglia" : "")));
        }
        if (present == 0) now.rows.push_back(row("Eserciti", "nessuno"));
        if (enemy_here && military && s && !sim::occupiable(*s, *military, p.id))
            now.rows.push_back(row("Assedio", "non simulato", "questa provincia si prende solo con un assedio, che il gioco non ha ancora"));
        tab.sections.push_back(std::move(now));
    }
    if (st && !st->notes.empty()) tab.sections.push_back(CardSection{"Nota del dataset", {row("Nota", st->notes)}});
    card.tabs.insert(card.tabs.begin(), std::move(tab));
}

void order_tabs(StateCard& card) {
    static const char* const order[] = {"Provincia", "Governo", "Corte", "Politica", "Società", "Economia", "Commercio", "Guerra", "Diplomazia", "Storia", "Simbolo"};
    auto rank = [](const CardTab& t) {
        for (std::size_t i = 0; i < std::size(order); ++i)
            if (t.title == order[i]) return static_cast<int>(i);
        return static_cast<int>(std::size(order));
    };
    std::stable_sort(card.tabs.begin(), card.tabs.end(), [&](const CardTab& a, const CardTab& b) { return rank(a) < rank(b); });
}

// --- minimap --------------------------------------------------------------------

geo::Vec2 MinimapGeometry::to_box(geo::Vec2 w) const {
    const double fx = (w.x + world_width * 0.5) / world_width;
    const double fy = (max_y - w.y) / (max_y - min_y);
    return {box.x0 + fx * (box.x1 - box.x0), box.y0 + fy * (box.y1 - box.y0)};
}

geo::Vec2 MinimapGeometry::to_world(float x, float y) const {
    const double fx = (x - box.x0) / static_cast<double>(box.x1 - box.x0);
    const double fy = (y - box.y0) / static_cast<double>(box.y1 - box.y0);
    return {fx * world_width - world_width * 0.5, max_y - fy * (max_y - min_y)};
}

std::vector<ScreenBox> MinimapGeometry::view(double left, double right, double bottom, double top) const {
    std::vector<ScreenBox> out;
    if (right - left >= world_width) {
        const geo::Vec2 a = to_box({0, std::min(top, max_y)}), b = to_box({0, std::max(bottom, min_y)});
        out.push_back({box.x0, static_cast<float>(a.y), box.x1, static_cast<float>(b.y)});
        return out;
    }
    const double half = world_width * 0.5;
    // Bring the left edge into the world; the right one may then pass the date line.
    double l = std::fmod(left + half, world_width);
    if (l < 0) l += world_width;
    l -= half;
    const double r = l + (right - left);
    auto add = [&](double x0, double x1) {
        const geo::Vec2 a = to_box({x0, std::min(top, max_y)}), b = to_box({x1, std::max(bottom, min_y)});
        out.push_back({static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x), static_cast<float>(b.y)});
    };
    if (r <= half) {
        add(l, r);
    } else {
        add(l, half);
        add(-half, r - world_width);
    }
    return out;
}

// --- slide ----------------------------------------------------------------------

void PanelSlide::advance(double dt, bool open, bool animate) {
    if (!animate || seconds <= 0) {
        t = open ? 1.0f : 0.0f;
        return;
    }
    const float step = static_cast<float>(dt) / seconds;
    t = std::clamp(t + (open ? step : -step), 0.0f, 1.0f);
}

float PanelSlide::eased() const {
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

// --- layout ---------------------------------------------------------------------

bool overlaps(const ScreenBox& a, const ScreenBox& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

std::vector<ScreenBox> map_lens_boxes(const HudLayout& l, float right, float h, int buttons) {
    std::vector<ScreenBox> out;
    if (buttons <= 0) return out;
    const float s = l.scale, d = 38 * s, gap = 5 * s;
    const float x1 = right - 12 * s, x0 = x1 - d;
    const float top = l.top_bar.y1 + 16 * s, bottom = h - 150 * s;  // the compass keeps the corner below
    const float total = static_cast<float>(buttons) * d + static_cast<float>(buttons - 1) * gap;
    const float y = std::max(top, top + (bottom - top - total) * 0.5f);
    for (int i = 0; i < buttons; ++i) {
        const float y0 = y + static_cast<float>(i) * (d + gap);
        out.push_back({x0, y0, x1, y0 + d});
    }
    return out;
}

HudLayout layout_hud(float w, float h, float ps, int rail_buttons, int minimap_controls, double world_aspect) {
    HudLayout l;
    // The interface grows a little with the window, never below its design size.
    const float s = ps * std::clamp(std::min(w / ps / 1600.0f, h / ps / 900.0f), 0.85f, 1.35f);
    l.scale = s;
    l.top_bar = {0, 0, w, 52 * s};
    const float d = 44 * s, gap = 10 * s, rx = 12 * s;
    const float ry = l.top_bar.y1 + 18 * s;
    for (int i = 0; i < rail_buttons; ++i) {
        const float y = ry + static_cast<float>(i) * (d + gap);
        l.rail.push_back({rx, y, rx + d, y + d});
    }
    l.rail_box = {rx - 6 * s, ry - 8 * s, rx + d + 6 * s, ry + static_cast<float>(std::max(0, rail_buttons)) * (d + gap) - gap + 8 * s};
    const float mw = std::clamp(w * 0.17f, 220 * s, 330 * s);
    const float mh = mw / static_cast<float>(std::max(1.0, world_aspect));
    const float controls = minimap_controls > 0 ? 34 * s : 0;
    const float fx = 12 * s, fb = h - 12 * s;
    l.minimap_frame = {fx, fb - mh - controls - 16 * s, fx + mw + 16 * s, fb};
    l.minimap = {fx + 8 * s, l.minimap_frame.y0 + 8 * s, fx + 8 * s + mw, l.minimap_frame.y0 + 8 * s + mh};
    if (minimap_controls > 0) {
        const float cw = (mw - static_cast<float>(minimap_controls - 1) * 6 * s) / static_cast<float>(minimap_controls);
        for (int i = 0; i < minimap_controls; ++i) {
            const float x = l.minimap.x0 + static_cast<float>(i) * (cw + 6 * s);
            l.minimap_controls.push_back({x, l.minimap.y1 + 6 * s, x + cw, l.minimap.y1 + 6 * s + 26 * s});
        }
    }
    // The rail stops above the minimap when the window is short.
    while (!l.rail.empty() && l.rail.back().y1 > l.minimap_frame.y0 - 8 * s) l.rail.pop_back();
    if (!l.rail.empty()) l.rail_box.y1 = l.rail.back().y1 + 8 * s;
    const float pw = std::min(std::clamp(w * 0.32f, 430 * s, 620 * s), w - l.rail_box.x1 - 40 * s);
    l.panel = {w - pw - 10 * s, l.top_bar.y1 + 8 * s, w - 10 * s, h - 10 * s};
    l.left_column = l.rail_box.x1 + 10 * s;
    return l;
}

}  // namespace aeternum::game
