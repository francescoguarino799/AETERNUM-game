#include "game/politics.hpp"

#include <algorithm>
#include <utility>

namespace aeternum::game {

std::string_view attribution_label(std::string_view a) {
    if (a == "attributed") return "attribuita";
    if (a == "uncertain") return "attribuzione incerta";
    if (a == "no_polity_identified") return "nessuna entità politica identificata";
    if (a == "tributary_peoples") return "popoli tributari";
    if (a == "contested_frontier") return "frontiera contesa";
    if (a == "fragmented") return "frammentata";
    if (a == "uninhabited") return "disabitata";
    if (a == "unresolved") return "non risolta";
    return "non definita";
}

std::string entity_type_label(std::string_view type) {
    static constexpr std::pair<std::string_view, std::string_view> kTypes[] = {
        {"kingdom", "regno"}, {"empire", "impero"}, {"republic", "repubblica"}, {"duchy", "ducato"},
        {"grand_duchy", "granducato"}, {"grand_principality", "granducato"}, {"principality", "principato"},
        {"county", "contea"}, {"marquisate", "marchesato"}, {"march", "margraviato"}, {"landgraviate", "langraviato"},
        {"electorate", "elettorato"}, {"lordship", "signoria"}, {"military_lordship", "signoria militare"},
        {"city_state", "città-stato"}, {"theocracy", "Stato ecclesiastico"}, {"prince_bishopric", "principato ecclesiastico"},
        {"military_order", "ordine militare"}, {"despotate", "despotato"}, {"sultanate", "sultanato"}, {"emirate", "emirato"},
        {"khanate", "khanato"}, {"beylik", "beilicato"}, {"shogunate", "shogunato"}, {"confederation", "confederazione"},
        {"tribal_confederation", "confederazione tribale"}, {"league", "lega"}, {"personal_union", "unione personale"},
        {"chiefdom", "potentato tribale"}, {"co_principality", "coprincipato"}, {"colony", "colonia"},
        {"merchant_company", "compagnia mercantile"}, {"alliance_empire", "alleanza egemonica"},
    };
    for (const auto& [id, label] : kTypes) {
        if (id == type) return std::string(label);
    }
    std::string out(type);
    std::replace(out.begin(), out.end(), '_', ' ');
    return out;
}

std::string_view relation_label(std::string_view type, bool subject) {
    if (type == "war") return "in guerra con";
    if (type == "civil_war") return "guerra civile:";
    if (type == "alliance") return "alleato di";
    if (type == "personal_union") return subject ? "in unione personale con" : "unione personale con";
    if (type == "dynastic") return "legame dinastico con";
    if (type == "vassal") return subject ? "vassallo di" : "signore di";
    if (type == "tributary") return subject ? "tributario di" : "riceve tributo da";
    if (type == "appanage") return subject ? "appannaggio di" : "concede appannaggio a";
    if (type == "nominal_suzerainty") return subject ? "sotto sovranità nominale di" : "sovranità nominale su";
    if (type == "confederation_member") return subject ? "membro di" : "comprende";
    if (type == "imperial_estate") return subject ? "Stato dell'Impero:" : "comprende lo Stato";
    if (type == "rivalry") return "rivale di";
    if (type == "ritual_war") return "guerre rituali con";
    if (type == "dominance") return subject ? "domina" : "dominato da";
    return "in relazione con";
}

std::string_view confidence_label(std::string_view c) {
    if (c == "high") return "alta";
    if (c == "medium") return "media";
    if (c == "low") return "bassa";
    return "-";
}

std::string_view status_label(std::string_view s) {
    if (s == "draft") return "bozza";
    if (s == "in_review") return "in revisione";
    if (s == "verified") return "verificato";
    if (s == "needs_revision") return "da rivedere";
    if (s == "disputed") return "conteso";
    if (s == "unknown") return "ignoto";
    return "-";
}

std::vector<std::string> province_sources(const world::Campaign& c, std::string_view province_id) {
    std::vector<std::string> lines;
    const world::ProvinceState* s = c.state(std::string(province_id));
    if (s == nullptr) return lines;
    lines.push_back("Storia: regola " + (s->rule.empty() ? std::string("-") : s->rule) + "   attribuzione " + s->attribution +
                    "   confidenza " + s->confidence + (s->gap.empty() ? "" : "   lacuna " + s->gap));
    for (std::size_t i = 0; i < s->sources.size() && i < 3; ++i) lines.push_back("  fonte: " + s->sources[i]);
    if (const world::Nation* n = c.nation(s->owner); n != nullptr) {
        lines.push_back("Entità " + n->tag + " (" + n->entity_id + "): stato " + n->status + ", confidenza " + n->confidence);
        for (std::size_t i = 0; i < n->sources.size() && i < 2; ++i) lines.push_back("  fonte: " + n->sources[i]);
    }
    return lines;
}

std::vector<CapitalMarker> capital_markers(const world::Campaign& c, const world::WorldMap& map) {
    std::vector<CapitalMarker> out;
    for (const world::Nation& n : c.nations) {
        if (n.capital.empty()) continue;
        const world::ProvinceRecord* p = map.province(n.capital);
        if (p == nullptr) continue;
        const world::ProvinceState* s = c.state(n.capital);
        const bool held = s != nullptr && (s->owner == n.tag || s->controller == n.tag || s->local_authority == n.tag);
        out.push_back({n.tag, n.capital_name.empty() ? p->name : n.capital_name, p->label_point, held});
    }
    return out;
}

}  // namespace aeternum::game
