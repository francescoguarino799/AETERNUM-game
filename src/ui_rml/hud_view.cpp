#include "ui_rml/hud_view.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstdio>

#include "sim/currency.hpp"

namespace aeternum::ui_rml {

namespace {

// Thousandths of a point, signed, with the Italian comma: +1,2.
std::string points(std::int64_t milli) {
    char buf[32];
    const std::int64_t tenths = (milli >= 0 ? milli + 50 : milli - 50) / 100;
    std::snprintf(buf, sizeof buf, "%s%lld,%lld", tenths > 0 ? "+" : tenths < 0 ? "-" : "", static_cast<long long>(std::abs(tenths) / 10),
                  static_cast<long long>(std::abs(tenths) % 10));
    return buf;
}

std::string signed_money(sim::Money m) { return (m > 0 ? "+" : "") + sim::format_money(m); }

std::string status_text(const world::Nation& n) {
    std::string s = n.status == "verified"         ? "verificato"
                    : n.status == "in_review"      ? "in revisione"
                    : n.status == "needs_revision" ? "da rivedere"
                    : n.status == "disputed"       ? "conteso"
                    : n.status.empty()             ? "stato dei dati ignoto"
                                                   : "bozza";
    if (n.confidence == "high") s += ", certezza alta";
    if (n.confidence == "medium") s += ", certezza media";
    if (n.confidence == "low") s += ", certezza bassa";
    return s;
}

std::string ruler_text(const world::Nation& n) {
    if (n.head.empty()) return n.ruler.empty() ? "non documentato" : n.ruler;
    return n.head.title.empty() ? n.head.name : n.head.name + ", " + n.head.title;
}

}  // namespace

const HudTip* HudView::tip(const std::string& key) const {
    const auto it = std::find_if(tips.begin(), tips.end(), [&](const HudTip& t) { return t.key == key; });
    return it == tips.end() ? nullptr : &*it;
}

HudView make_hud_view(const HudSources& in) {
    HudView v;
    if (in.state == nullptr) return v;
    const sim::GameState& s = *in.state;
    v.tag = in.selected.empty() ? s.player : in.selected;
    v.played = !v.tag.empty() && v.tag == s.player;
    v.emblem = in.emblem;
    v.date = sim::format_it(s.date());
    if (in.clock != nullptr) {
        v.paused = in.clock->paused();
        v.speed = in.clock->speed();
        for (int i = 1; i <= in.clock->speed_count(); ++i) v.speed_levels.push_back(i);
    }
    v.pause_label = v.paused ? "In pausa" : "Pausa";

    const world::Nation* n = v.tag.empty() ? nullptr : s.campaign.nation(v.tag);
    if (n == nullptr) {
        v.state_name = v.tag.empty() ? "Osservatore" : v.tag;
        v.status = "nessuno Stato";
    } else {
        v.state_name = n->name;
        v.government = n->government.empty() ? n->entity_type : n->government;
        v.status = status_text(*n);
        v.capital = n->capital_name.empty() ? "non documentata" : n->capital_name;
        v.ruler = ruler_text(*n);
    }
    const int held = v.tag.empty() ? 0 : sim::provinces_held(s, v.tag);
    v.provinces = std::to_string(held);

    const auto country = s.countries.find(v.tag);
    if (in.economy != nullptr && country != s.countries.end()) {
        const sim::EconomyRules& r = *in.economy;
        const sim::CountryEconomy& c = country->second;
        const sim::Ledger l = sim::forecast(s, r, v.tag);
        v.has_economy = true;
        v.treasury = sim::format_national(s, v.tag, c.treasury);
        v.balance = signed_money(l.balance());
        v.balance_negative = l.balance() < 0;
        v.income = sim::format_money(l.income());
        v.expenses = sim::format_money(l.expenses());
        v.debt = sim::format_national(s, v.tag, c.debt());
        v.stability = points(c.stability);
        v.development = std::to_string(sim::total_development(s, v.tag));
        v.income_lines = {{"Tasse", sim::format_money(l.tax)}, {"Produzione", sim::format_money(l.production)}};
        if (l.uncollected > 0) v.income_lines.push_back({"Tasse non riscosse", sim::format_money(-l.uncollected)});
        v.expense_lines = {{"Corte", sim::format_money(l.court)},
                           {"Amministrazione", sim::format_money(l.administration)},
                           {"Interessi", sim::format_money(l.interest)},
                           {"Esercito", sim::format_money(l.military)},
                           {"Rinforzi", sim::format_money(l.reinforcement)},
                           {"Riscossione", sim::format_money(l.collection)},
                           {"Manutenzione", sim::format_money(l.upkeep)}};
        const std::int64_t per_point = r.income_per_stability_point_permille / 10;
        v.tips.push_back({"treasury", "Tesoro",
                          v.treasury + " (" + sim::format_money(sim::treasury_account(s, v.tag)) + " ducati di conto). Saldo previsto alla chiusura del mese, in ducati di conto: " + v.balance + " (entrate " + v.income + ", uscite " +
                              v.expenses + "). Mese scorso: " + signed_money(c.last_month.balance()) + "."});
        v.tips.push_back({"income", "Entrate del mese",
                          "Tasse " + sim::format_money(l.tax) + " e produzione " + sim::format_money(l.production) +
                              ", dallo sviluppo delle province e dalla stabilità."});
        v.tips.push_back({"stability", "Stabilità",
                          v.stability + " su una scala da " + points(r.stability_min) + " a " + points(r.stability_max) + ": ogni punto cambia tasse e produzione del " +
                              std::to_string(per_point) + " %. Tende a zero ogni mese; le tasse alte la riducono."});
        const std::int64_t points_per_regiment = r.regiments_per_development_permille > 0 ? 1000 / r.regiments_per_development_permille : 0;
        v.tips.push_back({"development", "Sviluppo",
                          v.development + " punti nelle " + v.provinces + " province: base di tasse e produzione e del limite dei reggimenti (uno ogni " +
                              std::to_string(points_per_regiment) + " punti)."});
        if (in.military != nullptr) {
            const int regiments = sim::regiments_of(s, v.tag), training = sim::regiments_in_training(s, v.tag);
            const int limit = sim::regiment_limit(s, r, v.tag);
            int armies = 0, commanders = 0;
            for (const auto& [id, a] : s.armies) armies += a.owner == v.tag ? 1 : 0;
            for (const auto& [id, k] : s.commanders) commanders += k.owner == v.tag ? 1 : 0;
            v.regiments = std::to_string(regiments) + " / " + std::to_string(limit);
            v.armies = std::to_string(armies);
            v.training = std::to_string(training);
            v.upkeep = sim::format_money(sim::military_upkeep(s, r, v.tag));
            v.commanders = std::to_string(commanders);
            v.tips.push_back({"forces", "Forze di terra",
                              std::to_string(regiments) + " reggimenti in " + v.armies + " eserciti, " + v.training + " in addestramento; limite " +
                                  std::to_string(limit) + " (compresi quelli in addestramento). Mantenimento " + v.upkeep + " ducati al mese."});
        }
    }
    if (in.military != nullptr)
        for (const std::string& e : sim::enemies_of(s, v.tag)) {
            const world::Nation* other = s.campaign.nation(e);
            v.wars.push_back("contro " + (other ? other->name : e));
        }

    v.tips.push_back({"state", "Stato mostrato",
                      std::string("Lo Stato selezionato sulla mappa; senza selezione, quello giocato") +
                          (s.player.empty() ? " (nessuno: modalità osservatore)." : ".")});
    v.tips.push_back({"manpower", "Uomini disponibili: non implementato",
                      "Il modello non ha popolazione né riserve di uomini: il limite dei reggimenti dipende dallo sviluppo. L'indicatore resta "
                      "vuoto finché quei dati non esisteranno."});
    v.tips.push_back({"date", "Data della campagna", "Avanza solo quando l'orologio non è in pausa, un giorno alla volta."});
    if (in.clock != nullptr) {
        const sim::Speed& sp = in.clock->current();
        char dps[32];
        std::snprintf(dps, sizeof dps, "%g", sp.days_per_second);
        const std::string speed_text = "velocità " + std::to_string(v.speed) + " di " + std::to_string(in.clock->speed_count()) + " («" + sp.name + "», " +
                                       dps + " giorni al secondo)";
        v.tips.push_back({"pause", v.paused ? "Tempo fermo" : "Tempo in corso",
                          v.paused ? "Clic o Spazio: il calendario riprende a " + speed_text + "."
                                   : "Il calendario avanza a " + speed_text + ". Clic o Spazio per fermarlo."});
        v.tips.push_back({"speed", "Velocità", "Ora " + speed_text + ". Clic su una tacca, oppure PagSu e PagGiù."});
    }
    if (n != nullptr) {
        v.tips.push_back({"status", "Affidabilità dei dati",
                          "Questo Stato è «" + v.status + "». Nessun dato storico del 1444 è stato ancora verificato da una persona."});
        std::string reign;
        if (!n->head.reign_start.empty()) reign = " In carica dal " + n->head.reign_start + (n->head.reign_end.empty() ? "" : " al " + n->head.reign_end) + ".";
        v.tips.push_back({"ruler", "Capo politico al 1º gennaio 1444",
                          v.ruler + "." + reign + (n->head.confidence.empty() ? "" : " Certezza: " + n->head.confidence + ".")});
    }
    v.tips.push_back({"diplomacy", "Diplomazia: non implementata",
                      "Relazioni, trattati e alleanze non esistono ancora nel motore: la scheda è predisposta per quando ci saranno."});
    return v;
}

}  // namespace aeternum::ui_rml
