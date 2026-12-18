#include "game/country_selection.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "game/politics.hpp"

namespace aeternum::game {

namespace {

std::string thousands(long long v) {
    std::string digits = std::to_string(v < 0 ? -v : v), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += '.';
        out += digits[i];
    }
    return v < 0 ? "-" + out : out;
}

CardFact fact(std::string label, std::string value) { return CardFact{std::move(label), std::move(value), false}; }
CardFact missing(std::string label, std::string value = kNotAvailable) { return CardFact{std::move(label), std::move(value), true}; }

std::string name_of(const world::Campaign& c, const std::string& tag) {
    const world::Nation* n = c.nation(tag);
    return n ? n->name : tag;
}

}  // namespace

// --- what a point of the map is ---------------------------------------------------------------------------------

CountryPick classify_pick(const world::Campaign& scenario, const world::WorldMap& map, const NationCatalog& catalog, const PickResult& pick) {
    CountryPick out;
    if (pick.kind == PickKind::Sea || pick.kind == PickKind::SeaZone || (pick.kind == PickKind::Lake && !pick.province)) {
        out.scope = PickScope::Water;
        out.message = "Acque: nessuno Stato da scegliere qui.";
        return out;
    }
    if (!pick.province || *pick.province >= map.provinces.size()) {
        out.scope = PickScope::Nothing;  // outside the map, or land the map does not divide into provinces
        return out;
    }
    out.province = pick.province;
    const world::ProvinceRecord& p = map.provinces[*pick.province];
    const world::ProvinceState* state = scenario.state(p.id);
    if (!state) {
        out.scope = PickScope::OutsideScenario;
        out.message = p.name + ": fuori dallo scenario, non descritta dai suoi dati.";
        return out;
    }
    const world::Nation* owner = state->owner.empty() ? nullptr : scenario.nation(state->owner);
    if (!owner) {
        out.scope = PickScope::Unowned;
        out.message = p.name + (state->attribution == "uninhabited" ? ": disabitata nello scenario, nessuno Stato da scegliere."
                                                                   : ": nessuno Stato la governa nello scenario.");
        return out;
    }
    out.scope = PickScope::State;
    out.tag = owner->tag;
    const NationEntry* entry = catalog.find(owner->tag);
    out.selectable = entry && entry->playable;
    if (!out.selectable) out.message = owner->name + ": " + (entry ? entry->blocked_reason : std::string("non presente nell'elenco degli Stati"));
    return out;
}

// --- the territory of each state ----------------------------------------------------------------------------------

TerritoryIndex TerritoryIndex::build(const world::Campaign& scenario, const world::WorldMap& map) {
    TerritoryIndex index;
    const std::size_t count = map.provinces.size();
    std::vector<std::string_view> owner(count);  // "" = no holder or outside the scenario
    std::vector<bool> defined(count, false);
    for (std::uint32_t i = 0; i < count; ++i) {
        const world::ProvinceState* s = scenario.state(map.provinces[i].id);
        if (!s) {
            ++index.outside_;
            continue;
        }
        ++index.defined_;
        defined[i] = true;
        if (!s->owner.empty() && scenario.nation(s->owner)) {
            owner[i] = s->owner;
            index.by_tag_[s->owner].provinces.push_back(i);
        }
    }
    std::vector<bool> seen(count, false);
    for (auto& [tag, t] : index.by_tag_) {
        const world::Nation* nation = scenario.nation(tag);
        for (const std::uint32_t i : t.provinces) {
            t.area_km2 += map.provinces[i].area_km2;
            if (nation && map.provinces[i].id == nation->capital) t.capital = i;
        }
        // The pieces: a walk over the land links between provinces of the same state.
        for (const std::uint32_t start : t.provinces) {
            if (seen[start]) continue;
            std::vector<std::uint32_t> piece{start}, stack{start};
            seen[start] = true;
            while (!stack.empty()) {
                const std::uint32_t at = stack.back();
                stack.pop_back();
                for (const std::uint32_t n : map.provinces[at].neighbors)
                    if (n < count && !seen[n] && owner[n] == tag) {
                        seen[n] = true;
                        piece.push_back(n);
                        stack.push_back(n);
                    }
            }
            ++t.parts;
            t.largest_part = std::max(t.largest_part, piece.size());
            // An enclave: no coast, and every land neighbour outside the piece held by one and the same other state.
            bool coast = false;
            std::set<std::string_view> around;
            bool undefined_around = false;
            for (const std::uint32_t i : piece) {
                if (!map.provinces[i].sea_zones.empty()) coast = true;
                for (const std::uint32_t n : map.provinces[i].neighbors) {
                    if (n >= count || owner[n] == tag) continue;
                    if (owner[n].empty()) undefined_around = true;
                    else around.insert(owner[n]);
                }
            }
            if (!coast && !undefined_around && around.size() == 1) ++t.enclaves;
        }
        std::vector<std::uint32_t> by_area = t.provinces;
        std::stable_sort(by_area.begin(), by_area.end(), [&](std::uint32_t a, std::uint32_t b) { return map.provinces[a].area_km2 > map.provinces[b].area_km2; });
        by_area.resize(std::min<std::size_t>(by_area.size(), 3));
        t.main = std::move(by_area);
    }
    return index;
}

const Territory* TerritoryIndex::of(std::string_view tag) const {
    const auto it = by_tag_.find(tag);
    return it == by_tag_.end() ? nullptr : &it->second;
}

// --- the card of a state ------------------------------------------------------------------------------------------

std::vector<CardBlock> nation_card(const world::Scenario& scenario, const world::WorldMap& map, const TerritoryIndex& territory, const NationEntry& entry) {
    const world::Campaign& c = scenario.world;
    const world::Nation* n = c.nation(entry.tag);
    std::vector<CardBlock> card;
    if (!n) return card;
    const Territory* t = territory.of(n->tag);

    CardBlock politics{"Politica", {}};
    politics.facts.push_back(fact("Nome", n->name));
    if (const std::string type = n->entity_type.empty() ? std::string() : entity_type_label(n->entity_type); !type.empty())
        politics.facts.push_back(fact("Denominazione", type));
    else
        politics.facts.push_back(missing("Denominazione"));
    politics.facts.push_back(n->government.empty() ? missing("Governo") : fact("Governo", n->government));
    if (n->capital_name.empty()) politics.facts.push_back(missing("Capitale"));
    else politics.facts.push_back(fact("Capitale", n->capital_name + (t && !t->capital ? " (non controllata all'inizio)" : "")));
    // The scenario names no dynasty: the courts and their houses are built by the engine's rules at the start.
    politics.facts.push_back(missing("Dinastia", "Non disponibile nello scenario"));
    if (!n->head.name.empty()) {
        std::string head = n->head.name;
        if (!n->head.title.empty()) head += ", " + n->head.title;
        if (n->head.de_facto) head += " (di fatto)";
        politics.facts.push_back(fact("Sovrano", head));
        if (!n->head.reign_start.empty()) politics.facts.push_back(fact("In carica dal", n->head.reign_start));
    } else if (!n->ruler.empty()) {
        politics.facts.push_back(fact("Sovrano", n->ruler));
    } else if (!n->government_kind.empty() && n->government_kind != "individual") {
        politics.facts.push_back(missing("Sovrano", n->government_kind == "collective" ? "Governo collegiale: nessun capo individuale" : "Non identificato nelle fonti"));
    } else {
        politics.facts.push_back(missing("Sovrano"));
    }
    if (!n->religions.empty()) politics.facts.push_back(fact("Religione", n->religions.front()));
    if (!n->cultures.empty()) politics.facts.push_back(fact("Cultura", n->cultures.front()));
    card.push_back(std::move(politics));

    CardBlock land{"Territorio", {}};
    land.facts.push_back(fact("Province", std::to_string(entry.provinces)));
    if (t && !t->provinces.empty()) {
        land.facts.push_back(fact("Superficie sulla mappa", "circa " + thousands(std::llround(t->area_km2 / 100.0) * 100) + " km²"));
        std::string main;
        for (const std::uint32_t i : t->main) main += (main.empty() ? "" : ", ") + map.provinces[i].name;
        land.facts.push_back(fact("Territori principali", main));
        land.facts.push_back(fact("Distribuzione", t->parts <= 1 ? std::string("un solo territorio contiguo")
                                                               : std::to_string(t->parts) + " parti separate, la maggiore di " + std::to_string(t->largest_part) +
                                                                     (t->largest_part == 1 ? " provincia" : " province")));
        if (t->enclaves > 0) land.facts.push_back(fact("Enclavi", std::to_string(t->enclaves)));
    } else {
        land.facts.push_back(missing("Territori principali", "Nessuna provincia nello scenario"));
    }
    card.push_back(std::move(land));

    CardBlock military{"Forze armate", {}};
    if (scenario.armies.empty()) {
        military.facts.push_back(missing("Eserciti", "Non definiti dallo scenario: le regole li creano all'avvio (dati AETERNUM, non storici)"));
    } else {
        int armies = 0, regiments = 0;
        for (const world::ScenarioArmy& a : scenario.armies) {
            if (a.owner != n->tag) continue;
            ++armies;
            for (const auto& [type, k] : a.regiments) regiments += k;
        }
        military.facts.push_back(armies == 0 ? fact("Eserciti", "nessuno nello scenario")
                                             : fact("Eserciti", std::to_string(armies) + " (" + std::to_string(regiments) + " reggimenti), dallo scenario"));
    }
    military.facts.push_back(missing("Flotte"));
    std::string wars;
    for (const world::Relation& r : c.relations)
        if (r.type == "war" && (r.a == n->tag || r.b == n->tag)) wars += (wars.empty() ? "" : ", ") + name_of(c, r.a == n->tag ? r.b : r.a);
    military.facts.push_back(fact("Guerre", wars.empty() ? std::string("nessuna nello scenario") : wars));
    std::size_t occupied = 0, occupying = 0;
    for (const auto& [id, p] : c.provinces) {
        if (p.controller.empty() || p.controller == p.owner) continue;
        if (p.owner == n->tag) ++occupied;
        if (p.controller == n->tag) ++occupying;
    }
    military.facts.push_back(fact("Occupazioni", occupied == 0 && occupying == 0 ? std::string("nessuna nello scenario")
                                                                                 : std::to_string(occupied) + " province occupate da altri, " +
                                                                                       std::to_string(occupying) + " altrui sotto il suo controllo"));
    card.push_back(std::move(military));

    CardBlock economy{"Economia", {}};
    if (const auto it = scenario.treasuries.find(n->tag); it != scenario.treasuries.end())
        economy.facts.push_back(fact("Tesoro", thousands(it->second) + " (unità del motore, nella valuta dello Stato)"));
    else
        economy.facts.push_back(missing("Tesoro", "Non definito dallo scenario: le regole lo calcolano all'avvio"));
    economy.facts.push_back(missing("Reddito", "Calcolato dalla simulazione dopo l'avvio"));
    card.push_back(std::move(economy));

    CardBlock diplomacy{"Diplomazia", {}};
    std::set<std::string> covered;  // overlords already said by a relation
    for (const world::Relation& r : c.relations) {
        if (r.type == "war" || (r.a != n->tag && r.b != n->tag)) continue;
        const bool subject = r.a == n->tag;
        const std::string other = subject ? r.b : r.a;
        if (subject) covered.insert(other);
        std::string value = std::string(relation_label(r.type, subject)) + " " + name_of(c, other);
        if (!r.since.empty()) value += ", dal " + r.since.substr(0, 4);
        diplomacy.facts.push_back(fact("Relazione", value));
    }
    if (!n->overlord.empty() && !covered.contains(n->overlord)) diplomacy.facts.push_back(fact("Signore", name_of(c, n->overlord)));
    std::string subjects;
    for (const world::Nation& other : c.nations)
        if (other.overlord == n->tag) subjects += (subjects.empty() ? "" : ", ") + other.name;
    if (!subjects.empty()) diplomacy.facts.push_back(fact("Soggetti", subjects));
    if (diplomacy.facts.empty()) diplomacy.facts.push_back(fact("Relazioni", "nessuna nello scenario"));
    card.push_back(std::move(diplomacy));
    return card;
}

// --- the selection ------------------------------------------------------------------------------------------------

bool CountrySelection::highlight(const NationCatalog& catalog, std::string_view tag) {
    if (!catalog.find(tag)) return false;
    if (tag != highlighted) confirmed.clear();
    highlighted = std::string(tag);
    return true;
}

void CountrySelection::clear() {
    highlighted.clear();
    confirmed.clear();
}

StartCheck CountrySelection::confirm(const NationCatalog& catalog) {
    const NationEntry* e = catalog.find(highlighted);
    if (!e) return {false, "Scegli uno Stato sulla mappa o nell'elenco."};
    if (!e->playable) return {false, e->name + ": " + e->blocked_reason};
    confirmed = highlighted;
    return {true, {}};
}

StartCheck check_launch(const CountrySelection& s, const world::Scenario* fresh, const world::ScenarioReport& report) {
    if (s.confirmed.empty()) return {false, "nessuno Stato confermato"};
    if (!fresh || report.blocked()) {
        const world::ScenarioFinding* f = report.first_error();
        return {false, "lo scenario " + s.scenario.id + " non è più caricabile" + (f ? ": " + f->message : std::string())};
    }
    if (fresh->manifest.id != s.scenario.id) return {false, "lo scenario letto non è quello scelto"};
    if (fresh->manifest.data_version != s.scenario.data_version)
        return {false, "la versione dei dati di " + s.scenario.id + " è cambiata dopo la scelta (" + std::to_string(s.scenario.data_version) + " → " +
                           std::to_string(fresh->manifest.data_version) + "): torna al catalogo"};
    if (fresh->content_sha256 != s.scenario.content_sha256)
        return {false, "i dati dello scenario " + s.scenario.id + " sono cambiati dopo la scelta: torna al catalogo"};
    const world::Nation* n = fresh->world.nation(s.confirmed);
    if (!n) return {false, "lo Stato " + s.confirmed + " non esiste nei dati dello scenario"};
    return can_start_with(fresh->world, *n);
}

// --- interaction --------------------------------------------------------------------------------------------------

void ClickGesture::press(float x, float y) {
    x0 = x;
    y0 = y;
    pressed = true;
    moved = false;
}

bool ClickGesture::move(float x, float y) {
    if (pressed && !moved && std::abs(x - x0) + std::abs(y - y0) > kThreshold) moved = true;
    return moved;
}

bool ClickGesture::release() {
    const bool click = pressed && !moved;
    pressed = false;
    moved = false;
    return click;
}

std::string step_nation(const NationCatalog& catalog, const std::vector<std::size_t>& rows, std::string_view current, int delta) {
    if (rows.empty() || delta == 0) return std::string(current);
    const auto& entries = catalog.entries();
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (entries[rows[i]].tag != current) continue;
        const long long next = std::clamp<long long>(static_cast<long long>(i) + delta, 0, static_cast<long long>(rows.size()) - 1);
        return entries[rows[static_cast<std::size_t>(next)]].tag;
    }
    return entries[delta > 0 ? rows.front() : rows.back()].tag;
}

EscapeAction on_escape(const CountrySelection& selection) { return selection.highlighted.empty() ? EscapeAction::Leave : EscapeAction::ClearHighlight; }

std::optional<ViewFit> fit_view(const std::vector<geo::Vec2>& points, double vw, double vh, const ScreenRect& free, double min_ppu, double max_ppu, double margin) {
    const double fw = free.x1 - free.x0, fh = free.y1 - free.y0;
    if (points.empty() || fw <= 0 || fh <= 0 || vw <= 0 || vh <= 0) return std::nullopt;
    double x0 = points.front().x, x1 = x0, y0 = points.front().y, y1 = y0;
    for (const geo::Vec2& p : points) {
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    const double bw = std::max(1e-6, (x1 - x0) * (1.0 + 2.0 * margin)), bh = std::max(1e-6, (y1 - y0) * (1.0 + 2.0 * margin));
    ViewFit v;
    v.pixels_per_unit = std::clamp(std::min(fw / bw, fh / bh), min_ppu, max_ppu);
    // The box's centre at the centre of the free area (the camera's centre is the viewport's).
    const double bx = (x0 + x1) * 0.5, by = (y0 + y1) * 0.5;
    v.center_x = bx - ((free.x0 + free.x1) * 0.5 - vw * 0.5) / v.pixels_per_unit;
    v.center_y = by + ((free.y0 + free.y1) * 0.5 - vh * 0.5) / v.pixels_per_unit;
    return v;
}

}  // namespace aeternum::game
