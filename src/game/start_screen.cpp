#include "game/start_screen.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/emblems.hpp"
#include "sim/text_fold.hpp"

namespace aeternum::game {

namespace {

std::string macro_region(const std::string& region) { return region.substr(0, region.find('/')); }

std::string ruler_of(const world::Nation& n) {
    if (!n.head.name.empty()) return n.head.title.empty() ? n.head.name : n.head.name + ", " + n.head.title;
    // No one person governs (docs/rulers.md): the council, the vacancy or the contest, as such.
    if (!n.government_office.empty() && (n.government_kind == "collective" || n.government_kind == "vacant" || n.government_kind == "disputed"))
        return (n.government_kind == "collective" ? "governo collegiale: " : n.government_kind == "vacant" ? "carica vacante: " : "capo conteso: ") + n.government_office;
    return n.ruler;
}

std::map<std::string, std::size_t> provinces_by_owner(const world::Campaign& c) {
    std::map<std::string, std::size_t> held;
    for (const auto& [id, p] : c.provinces)
        if (!p.owner.empty()) ++held[p.owner];
    return held;
}

// splitmix64: a well-mixed index from any seed (no global random state).
std::uint64_t mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

}  // namespace

std::string fold_for_search(std::string_view s) { return sim::fold_text(s); }  // ED-3.7B: moved to sim, shared with the chronicle

std::string region_label(std::string_view r) {
    if (r == "europe") return "Europa";
    if (r == "africa") return "Africa";
    if (r == "asia") return "Asia";
    if (r == "north_america") return "America settentrionale";
    if (r == "mesoamerica") return "Mesoamerica";
    if (r == "south_america") return "America meridionale";
    if (r == "oceania") return "Oceania";
    return r.empty() ? std::string("regione non indicata") : std::string(r);
}

StartCheck can_start_with(const world::Campaign& campaign, const world::Nation& nation) {
    for (const auto& [id, p] : campaign.provinces)
        if (p.owner == nation.tag) return {true, {}};
    return {false, "nessuna provincia nello scenario: non esiste un territorio da cui iniziare"};
}

NationCatalog NationCatalog::build(const world::Campaign& campaign) {
    NationCatalog cat;
    const auto held = provinces_by_owner(campaign);
    for (const world::Nation& n : campaign.nations) {
        NationEntry e;
        e.tag = n.tag;
        e.entity = n.entity_id;
        e.name = n.name;
        e.capital = n.capital_name;
        e.ruler = ruler_of(n);
        e.region = macro_region(n.region);
        e.type = n.entity_type;
        e.government = n.government;
        const auto it = held.find(n.tag);
        e.provinces = it == held.end() ? 0 : it->second;
        e.playable = e.provinces > 0;
        if (!e.playable) e.blocked_reason = "nessuna provincia nello scenario: non esiste un territorio da cui iniziare";
        std::string key = n.name + " " + n.tag + " " + n.capital_name;
        for (const std::string& v : n.name_variants) key += " " + v;
        e.search_key = fold_for_search(key);
        cat.entries_.push_back(std::move(e));
    }
    std::sort(cat.entries_.begin(), cat.entries_.end(), [](const NationEntry& a, const NationEntry& b) {
        const std::string fa = fold_for_search(a.name), fb = fold_for_search(b.name);
        return fa != fb ? fa < fb : a.tag < b.tag;
    });
    return cat;
}

std::vector<std::size_t> NationCatalog::filter(const StartFilter& f) const {
    std::vector<std::string> words;
    {
        std::istringstream in(fold_for_search(f.query));
        for (std::string w; in >> w;) words.push_back(w);
    }
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const NationEntry& e = entries_[i];
        if (!f.region.empty() && e.region != f.region) continue;
        if (!f.type.empty() && e.type != f.type) continue;
        if (f.territory == StartFilter::Territory::WithTerritory && e.provinces == 0) continue;
        if (f.territory == StartFilter::Territory::WithoutTerritory && e.provinces > 0) continue;
        if (f.playable_only && !e.playable) continue;
        bool all = true;  // every word of the query, anywhere in the key
        for (const std::string& w : words)
            if (e.search_key.find(w) == std::string::npos) all = false;
        if (all) out.push_back(i);
    }
    if (f.sort == StartFilter::Sort::Territory)
        std::stable_sort(out.begin(), out.end(), [&](std::size_t a, std::size_t b) { return entries_[a].provinces > entries_[b].provinces; });
    return out;
}

const NationEntry* NationCatalog::find(std::string_view tag) const {
    for (const NationEntry& e : entries_)
        if (e.tag == tag) return &e;
    return nullptr;
}

std::vector<std::string> NationCatalog::regions() const {
    std::set<std::string> s;
    for (const NationEntry& e : entries_) s.insert(e.region);
    return {s.begin(), s.end()};
}

std::vector<std::string> NationCatalog::types() const {
    std::set<std::string> s;
    for (const NationEntry& e : entries_)
        if (!e.type.empty()) s.insert(e.type);
    return {s.begin(), s.end()};
}

std::size_t NationCatalog::playable_count() const {
    return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(), [](const NationEntry& e) { return e.playable; }));
}

std::optional<StartScreenRules> load_start_screen_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error("start_screen.missing", path.generic_string() + ": cannot read");
        return std::nullopt;
    }
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.contains("recommended")) {
        log.error("start_screen.format", path.generic_string() + ": not a start screen rules file");
        return std::nullopt;
    }
    StartScreenRules r;
    if (j.contains("titles"))
        for (const auto& [id, t] : j["titles"].items()) r.titles[id] = t.get<std::string>();
    const auto& rec = j["recommended"];
    r.recommended_count = rec.value("count", r.recommended_count);
    r.min_provinces = rec.value("min_provinces", r.min_provinces);
    if (rec.contains("symbol_status")) {
        r.symbol_status.clear();
        for (const auto& s : rec["symbol_status"]) {
            const std::string v = s.get<std::string>();
            for (const heraldry::HistoricalStatus h :
                 {heraldry::HistoricalStatus::VerifiedHistorically, heraldry::HistoricalStatus::DocumentedReconstruction,
                  heraldry::HistoricalStatus::UncertainPeriod, heraldry::HistoricalStatus::Unverified})
                if (heraldry::to_string(h) == v) r.symbol_status.push_back(h);
        }
    }
    return r;
}

std::vector<std::string> recommended_nations(const NationCatalog& catalog, const heraldry::Registry* registry, const StartScreenRules& rules) {
    std::vector<const NationEntry*> pool;
    for (const NationEntry& e : catalog.entries()) {
        if (!e.playable || e.provinces < rules.min_provinces) continue;
        const heraldry::Record* r = registry ? registry->find(e.entity) : nullptr;
        if (!r) continue;
        const heraldry::Symbol* s = heraldry::primary_symbol(*r);
        if (!s || s->role != heraldry::Role::State) continue;
        if (std::find(rules.symbol_status.begin(), rules.symbol_status.end(), s->historical) == rules.symbol_status.end()) continue;
        pool.push_back(&e);
    }
    std::stable_sort(pool.begin(), pool.end(), [](const NationEntry* a, const NationEntry* b) { return a->provinces > b->provinces; });
    std::vector<std::string> out;
    for (std::size_t i = 0; i < pool.size() && i < rules.recommended_count; ++i) out.push_back(pool[i]->tag);
    return out;
}

std::string random_nation(const NationCatalog& catalog, std::uint64_t seed) {
    std::vector<const NationEntry*> playable;
    for (const NationEntry& e : catalog.entries())
        if (e.playable) playable.push_back(&e);
    if (playable.empty()) return {};
    return playable[static_cast<std::size_t>(mix(seed) % playable.size())]->tag;
}

std::string incomplete_nations_report(const world::Campaign& campaign, const NationCatalog& catalog, const heraldry::Registry* registry) {
    std::size_t no_land = 0, no_capital = 0, no_ruler = 0, no_symbol = 0;
    std::ostringstream rows;
    for (const NationEntry& e : catalog.entries()) {
        const CardSymbol sym = card_symbol(registry, e.entity);
        std::vector<std::string> missing;
        if (e.provinces == 0) {
            missing.push_back("territorio");
            ++no_land;
        }
        if (e.capital.empty()) {
            missing.push_back("capitale");
            ++no_capital;
        }
        if (e.ruler.empty()) {
            missing.push_back("sovrano");
            ++no_ruler;
        }
        if (!sym.present) {
            missing.push_back("simbolo");
            ++no_symbol;
        }
        if (missing.empty()) continue;
        std::string m;
        for (const std::string& x : missing) m += (m.empty() ? "" : ", ") + x;
        rows << "| " << e.tag << " | " << e.name << " | " << e.provinces << " | " << m << " | " << (e.playable ? "sì" : "no: " + e.blocked_reason)
             << " |\n";
    }
    std::ostringstream o;
    o << "# Nazioni incomplete — " << campaign.name << "\n\n"
      << "Generato dal gioco con il comando di script `start report FILE` (docs/start-screen.md). Elenca i dati mancanti senza correggerli: nessun territorio, capitale, sovrano o simbolo è "
         "stato aggiunto per completare la schermata di selezione.\n\n"
      << "| | nazioni |\n|---|---:|\n"
      << "| Nazioni dello scenario | " << catalog.entries().size() << " |\n"
      << "| Avviabili (hanno province) | " << catalog.playable_count() << " |\n"
      << "| Senza territorio (non avviabili) | " << no_land << " |\n"
      << "| Senza capitale documentata | " << no_capital << " |\n"
      << "| Senza sovrano documentato | " << no_ruler << " |\n"
      << "| Senza simbolo (segnaposto) | " << no_symbol << " |\n\n"
      << "| sigla | nazione | province | dati mancanti | avviabile |\n|---|---|---:|---|---|\n"
      << rows.str();
    return o.str();
}

}  // namespace aeternum::game
