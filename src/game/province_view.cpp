#include "game/province_view.hpp"

#include <algorithm>
#include <cstdio>

#include "game/politics.hpp"
#include "sim/date.hpp"
#include "sim/territory.hpp"
#include "world/seasonal_climate.hpp"

namespace aeternum::game {

namespace {

std::string thousands(long long n) {
    std::string digits = std::to_string(n < 0 ? -n : n), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += '.';
        out += digits[i];
    }
    return n < 0 ? "-" + out : out;
}

std::string percent(int thousandths) { return std::to_string((thousandths + 5) / 10) + "%"; }

std::string nation_name(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c != nullptr && !tag.empty() ? c->nation(tag) : nullptr;
    return n != nullptr ? n->name : tag;
}

std::string join(const std::vector<std::string>& items, const char* sep = ", ") {
    std::string out;
    for (const std::string& s : items) out += (out.empty() ? "" : sep) + s;
    return out;
}

const char* terrain_name(int k) {
    switch (k) {
        case world::kPlain: return "pianura";
        case world::kHill: return "collina";
        case world::kPlateau: return "altopiano";
        case world::kMountain: return "montagna";
        default: return "non classificato";
    }
}

const char* climate_name(char main) {
    switch (main) {
        case 'A': return "tropicale";
        case 'B': return "arido";
        case 'C': return "temperato";
        case 'D': return "continentale";
        case 'E': return "polare";
        default: return nullptr;
    }
}

void add_environment(ProvinceView& v, const world::EnvironmentDb* env, const world::ProvinceRecord& p) {
    if (env == nullptr) {
        v.geography.push_back({"minimap.map", "Terreno", "non caricato", "", "I dati dell'ambiente (data/geo/build/environment.aeenv) non sono stati letti.", true});
        return;
    }
    const world::ProvinceEnvironment* e = nullptr;
    for (const world::ProvinceEnvironment& x : env->provinces)
        if (x.id == p.id) e = &x;
    if (e == nullptr) {
        v.geography.push_back({"minimap.map", "Terreno", "non nei dati", "", "La provincia non è nel file dell'ambiente.", true});
        return;
    }
    if (e->terrain.status != world::DataStatus::Missing) {
        // The two largest classes above a tenth of the area.
        std::vector<std::pair<int, int>> shares;
        for (int k = 0; k < 4; ++k) shares.push_back({e->terrain.share[static_cast<std::size_t>(k)], k});
        std::sort(shares.rbegin(), shares.rend());
        std::string value = terrain_name(shares[0].second), note = percent(shares[0].first) + " " + terrain_name(shares[0].second);
        if (shares[1].first >= 100) {
            value += ", " + std::string(terrain_name(shares[1].second));
            note += ", " + percent(shares[1].first) + " " + terrain_name(shares[1].second);
        }
        v.geography.push_back({"minimap.map", "Terreno", value, note, "Quote ETOPO 2022 e rilievo entro 7 km, classi per area (docs/environment.md); geografia di oggi."});
    }
    if (e->elevation.status != world::DataStatus::Missing)
        v.geography.push_back({"", "Altitudine", std::to_string(e->elevation.mean) + " m in media",
                               "da " + std::to_string(e->elevation.min) + " a " + std::to_string(e->elevation.max) + " m", "ETOPO 2022, celle di 30″ dentro la provincia."});
    if (e->climate.status != world::DataStatus::Missing && e->climate.kg[0] != 0) {
        if (const char* name = climate_name(world::koppen_main_of_code(e->climate.kg[0])))
            v.geography.push_back({"", "Clima", name, percent(e->climate.share[0]) + " dell'area",
                                   "Classe principale di Köppen-Geiger 1980–2016 (Beck et al. 2018): un clima di oggi, non del 1444."});
    }
    if (e->surface.status != world::DataStatus::Missing) {
        std::vector<std::string> parts;
        if (e->surface.wetland >= 50) parts.push_back(percent(e->surface.wetland) + " zone umide");
        if (e->surface.bare >= 100) parts.push_back(percent(e->surface.bare) + " suolo nudo o deserto");
        if (e->surface.snow_ice >= 50) parts.push_back(percent(e->surface.snow_ice) + " neve e ghiaccio");
        if (!parts.empty()) v.geography.push_back({"", "Suolo", join(parts), "", "ESA WorldCover 2021: solo le classi fisiche (geografia di oggi)."});
    }
}

}  // namespace

const char* continent_name(const std::string& id) {
    static const std::pair<const char*, const char*> names[] = {
        {"europe", "Europa"},           {"asia", "Asia"},          {"africa", "Africa"},       {"north_america", "America settentrionale"},
        {"south_america", "America meridionale"}, {"oceania", "Oceania"}, {"antarctica", "Antartide"}, {"australia", "Australia"},
    };
    for (const auto& [key, name] : names)
        if (id == key) return name;
    return id.c_str();
}

ProvinceView province_view(const ProvinceContext& ctx, std::uint32_t index) {
    ProvinceView v;
    if (index >= ctx.map.provinces.size()) return v;
    const world::ProvinceRecord& p = ctx.map.provinces[index];
    const world::Campaign* c = ctx.campaign;
    const world::ProvinceState* st = c != nullptr ? c->state(p.id) : nullptr;
    const sim::GameState* s = ctx.state;
    v.valid = true;
    v.index = index;
    v.id = p.id;
    v.name = p.name;

    // --- who holds it ---
    if (st != nullptr) {
        v.owner = st->owner;
        v.owner_name = nation_name(c, st->owner);
        if (!st->controller.empty() && st->controller != st->owner) {
            v.controller = st->controller;
            v.controller_name = nation_name(c, st->controller);
            v.occupied = true;
        }
        if (const world::Nation* n = st->owner.empty() || c == nullptr ? nullptr : c->nation(st->owner)) v.capital = n->capital == p.id;
    }
    v.own = !ctx.player.empty() && v.owner == ctx.player;
    if (s != nullptr) {
        if (const auto e = s->provinces.find(p.id); e != s->provinces.end()) v.coastal = e->second.coastal;
    } else {
        v.coastal = !p.sea_zones.empty();
    }
    v.place = continent_name(p.continent);
    if (!p.region.empty()) v.place = p.region + " · " + v.place;
    v.place += v.coastal ? " · costiera" : " · interna";

    // --- territory ---
    if (st != nullptr) {
        if (!st->local_authority.empty() && st->local_authority != st->owner)
            v.territory.push_back({"nav.government", "Autorità locale", nation_name(c, st->local_authority), "sotto il titolare", "Un potere locale che governa sotto il titolare."});
        if (!st->culture.empty()) v.territory.push_back({"nav.society", "Cultura", st->culture});
        if (!st->religion.empty()) v.territory.push_back({"nav.society", "Religione", st->religion});
        if (st->population) v.territory.push_back({"nav.society", "Popolazione", thousands(*st->population)});
        if (!st->peoples.empty())
            v.territory.push_back({"nav.society", "Popoli", join(st->peoples), "senza uno Stato nel modello", "Popoli registrati dallo scenario che non formano uno Stato della partita."});
        // ED-3.5: what it is now (derived), who claims it and why, how it came to be so.
        if (s != nullptr) {
            const sim::TerritorialStatus ts = sim::territorial_status(*s, p.id);
            std::vector<std::string> flags;
            if (ts.contested) flags.push_back("contesa");
            if (ts.autonomous) flags.push_back("autonoma");
            v.territory.push_back({"hud.wars", "Stato territoriale", ts.label, join(flags),
                                   "Sovranità e controllo sono distinti: un'occupazione cambia chi la tiene, non a chi appartiene."});
        }
        if (!st->claims.empty()) {
            std::vector<std::string> names, origins;
            for (const std::string& t : st->claims) {
                names.push_back(nation_name(c, t));
                if (s == nullptr) continue;
                for (const sim::ClaimRecord* r : sim::claims_on(*s, p.id))
                    if (r->tag == t)
                        origins.push_back(nation_name(c, t) + ": " + sim::claim_origin_name(r->origin) + ", dal " + sim::format_iso(sim::from_serial(r->created)) +
                                          (r->expires != 0 ? ", scade il " + sim::format_iso(sim::from_serial(r->expires)) : std::string()));
            }
            v.territory.push_back({"hud.wars", "Rivendicata da", join(names), origins.empty() ? std::string() : origins.front() + (origins.size() > 1 ? " (+" + std::to_string(origins.size() - 1) + ")" : ""),
                                   origins.empty() ? std::string("Stati che rivendicano la provincia secondo lo scenario.") : join(origins)});
        }
        if (s != nullptr) {
            const auto events = sim::territorial_events_of_province(*s, p.id, 4);
            for (const sim::TerritorialEvent* e : events) {
                std::string what;
                for (const sim::TerritorialChange& ch : e->changes) {
                    if (ch.province != p.id) continue;
                    if (ch.owner_before != ch.owner_after) what = "da " + nation_name(c, ch.owner_before) + " a " + nation_name(c, ch.owner_after);
                    else what = ch.controller_after.empty() ? "il titolare riprende il controllo" : "controllo a " + nation_name(c, ch.controller_after);
                }
                v.territory.push_back({"nav.journal", sim::format_iso(sim::from_serial(e->day)), sim::territorial_kind_name(e->kind) + ": " + what,
                                       sim::territorial_category_name(e->category) + (e->treaty.empty() ? std::string() : " · " + e->treaty),
                                       e->cause.empty() ? std::string("Mutamento territoriale registrato dalla simulazione.") : e->cause});
            }
            if (events.empty()) v.territory.push_back({"nav.journal", "Mutamenti territoriali", "nessuno in questa partita", "", "Nessun cambio di titolare o di controllo registrato.", true});
        }
        v.territory.push_back({"nav.journal", "Attribuzione", std::string(attribution_label(st->attribution)), std::string(confidence_label(st->confidence)),
                               st->notes.empty() ? std::string("Come lo scenario attribuisce la provincia al titolare, e con quale affidabilità.") : st->notes});
    } else {
        v.territory.push_back({"nav.journal", "Attribuzione", "non nello scenario", "", "La campagna non registra questa provincia.", true});
    }
    if (p.area_km2 > 0) v.territory.push_back({"", "Superficie", thousands(static_cast<long long>(p.area_km2 + 0.5)) + " km²", "", "Calcolata sui confini della provincia nel modello."});
    // Culture, religion and population per province: the scenario of 1444 does not record them (the court's are on the
    // state's panel). Said once, so the absence is not taken for an error.
    if (st != nullptr && st->culture.empty() && st->religion.empty() && !st->population)
        v.territory.push_back({"", "Cultura, religione, popolazione", "non registrate per provincia", "", "Lo scenario le registra per la corte dello Stato, non per le province: vedi il pannello dello Stato.", true});

    // --- economy (only with a game running) ---
    if (s != nullptr) {
        if (const auto e = s->provinces.find(p.id); e != s->provinces.end()) {
            v.economy.push_back({"hud.provinces", "Sviluppo", std::to_string(e->second.development), "", "Sviluppo della provincia nella simulazione: fa le entrate e i costi di mantenimento."});
            if (e->second.supply_permille < 1000)
                v.economy.push_back({"hud.debt", "Rifornimento", percent(e->second.supply_permille), "mancano beni essenziali", "Quota di entrate che la provincia rende dopo la mancanza di beni del mese scorso (docs/goods.md)."});
        }
        if (ctx.economy != nullptr && !v.owner.empty()) {
            const sim::Ledger l = sim::province_income(*s, *ctx.economy, p.id);
            if (l.tax != 0 || l.production != 0)
                v.economy.push_back({"hud.treasury", "Entrate del mese", sim::format_money(l.income()) + " d.c.",
                                     "tasse " + sim::format_money(l.tax) + ", produzione " + sim::format_money(l.production),
                                     "Ducati di conto che la provincia dà al titolare questo mese, con le sue tasse e la sua stabilità."});
        }
    } else {
        v.economy.push_back({"", "Economia", "nessuna partita in corso", "", "Lo sviluppo e le entrate esistono solo nella simulazione.", true});
    }

    // --- military situation ---
    if (s != nullptr) {
        int armies = 0, men = 0;
        std::vector<std::string> who;
        for (const auto& [id, a] : s->armies) {
            if (a.province != p.id) continue;
            ++armies;
            men += a.men();
            const std::string n = nation_name(c, a.owner);
            if (std::find(who.begin(), who.end(), n) == who.end()) who.push_back(n);
        }
        if (armies > 0)
            v.military.push_back({"hud.army", "Eserciti presenti", std::to_string(armies) + (armies == 1 ? " esercito" : " eserciti") + ", " + thousands(men) + " uomini",
                                  join(who), "Eserciti in questa provincia ora (un clic sul segnalino li seleziona)."});
        else
            v.military.push_back({"hud.army", "Eserciti presenti", "nessuno"});
        if (v.occupied)
            v.military.push_back({"hud.wars", "Controllo", "occupata da " + v.controller_name, "titolare: " + (v.owner_name.empty() ? std::string("nessuno") : v.owner_name),
                                  "Occupata: il titolare resta lo stesso finché una pace non la cede."});
        else
            v.military.push_back({"hud.wars", "Controllo", v.owner.empty() ? std::string("nessuno") : std::string("il titolare")});
        if (ctx.military != nullptr) {
            if (const auto siege = sim::siege_view(*s, *ctx.military, p.id))
                v.military.push_back({"hud.wars", "Assedio", percent(siege->progress) + " · " + sim::siege_phase_name(siege->phase),
                                      nation_name(c, siege->besieger) + ", " + std::to_string(siege->days) + " giorni; guarnigione " + thousands(siege->garrison),
                                      "Un assedio si ferma durante le battaglie e senza almeno tanti uomini quanti la guarnigione."});
            else if (const auto o = s->occupations.find(p.id); o != s->occupations.end() && !o->second.fortified)
                v.military.push_back({"hud.wars", "Occupazione in corso", nation_name(c, o->second.tag),
                                      std::to_string(o->second.days) + " giorni su " + std::to_string(ctx.military->occupation_days), "Non è ancora occupata."});
            if (sim::fortified(*s, *ctx.military, p.id))
                v.military.push_back({"hud.army", "Piazzaforte", "guarnigione di " + thousands(sim::garrison_of(*s, *ctx.military, p.id)) + " uomini", "",
                                      "Si prende solo con un assedio."});
        }
    }

    // --- geography ---
    add_environment(v, ctx.environment, p);
    for (const std::uint32_t z : p.sea_zones)
        if (z < ctx.map.sea_zones.size()) v.seas.push_back(ctx.map.sea_zones[z].name);
    for (const std::uint32_t n : p.neighbors) {
        if (n >= ctx.map.provinces.size()) continue;
        const world::ProvinceRecord& q = ctx.map.provinces[n];
        ProvinceNeighbour nb;
        nb.index = n;
        nb.name = q.name;
        if (const world::ProvinceState* qs = c != nullptr ? c->state(q.id) : nullptr) {
            nb.owner = qs->owner;
            nb.owner_name = nation_name(c, qs->owner);
            if (!qs->controller.empty() && qs->controller != qs->owner) {
                nb.controller = qs->controller;
                nb.controller_name = nation_name(c, qs->controller);
                nb.occupied = true;
            }
        }
        v.neighbours.push_back(std::move(nb));
    }
    std::sort(v.neighbours.begin(), v.neighbours.end(), [](const ProvinceNeighbour& a, const ProvinceNeighbour& b) { return a.name < b.name; });

    // --- tooltip: the name, whose, and the few facts that change the reading ---
    v.tooltip.push_back(v.name);
    v.tooltip.push_back(v.owner.empty() ? std::string("Nessuno Stato titolare nello scenario") : "Stato: " + v.owner_name + (v.capital ? " · capitale" : ""));
    if (v.occupied) v.tooltip.push_back("Occupata da " + v.controller_name);
    for (const ProvinceFact& f : v.economy)
        if (f.label == "Sviluppo") v.tooltip.push_back("Sviluppo " + f.value);
    for (const ProvinceFact& f : v.military)
        if ((f.label == "Eserciti presenti" && f.value != "nessuno") || f.label == "Assedio" || f.label == "Occupazione in corso")
            v.tooltip.push_back(f.label + ": " + f.value);
    for (const ProvinceFact& f : v.geography)
        if (f.label == "Terreno" && !f.missing) v.tooltip.push_back("Terreno: " + f.value);
    return v;
}

}  // namespace aeternum::game
