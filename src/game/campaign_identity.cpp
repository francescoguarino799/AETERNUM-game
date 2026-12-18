#include "game/campaign_identity.hpp"

#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <set>

#include "game/save_catalog.hpp"

namespace aeternum::game {

std::string new_campaign_id() {
    std::random_device device;
    const auto clock = static_cast<std::uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    std::string out;
    for (int half = 0; half < 2; ++half) {
        std::uint64_t x = (static_cast<std::uint64_t>(device()) << 32) ^ device() ^ (clock + static_cast<std::uint64_t>(half) * 0x9e3779b97f4a7c15ULL);
        x ^= x >> 33, x *= 0xff51afd7ed558ccdULL, x ^= x >> 33, x *= 0xc4ceb9fe1a85ec53ULL, x ^= x >> 33;
        char buf[17];
        std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(x));
        out += buf;
    }
    return out;
}

std::string default_campaign_name(const std::string& nation_name, const std::string& scenario_name, const std::string& start_date) {
    const std::string who = !nation_name.empty() ? nation_name : !scenario_name.empty() ? scenario_name : std::string("Partita");
    if (start_date.size() < 4) return who + " — Campagna";
    return who + " — Campagna del " + start_date.substr(0, 4);
}

sim::CampaignIdentity new_campaign(const CampaignStart& start) {
    sim::CampaignIdentity c;
    c.id = new_campaign_id();
    c.created_at = start.created_at;
    c.origin.scenario = start.scenario;
    c.origin.scenario_version = start.scenario_version;
    c.origin.scenario_sha256 = start.scenario_sha256;
    c.origin.start_date = start.start_date;
    c.origin.nation = start.nation;
    c.origin.nation_name = start.nation_name;
    c.origin.seed = start.seed;
    c.name = default_campaign_name(start.nation_name, start.scenario_name, start.start_date);
    return c;
}

std::string campaign_display_name(const sim::SaveMeta& meta, const std::string& scenario_name) {
    const sim::CampaignIdentity& c = meta.campaign;
    if (!c.name.empty()) return c.name;
    // A legacy campaign does not know the name of its state at the start: the current one names it, as a name only.
    return default_campaign_name(!c.origin.nation_name.empty() ? c.origin.nation_name : meta.player_name, scenario_name,
                                 !c.origin.start_date.empty() ? c.origin.start_date : std::string());
}

std::string unique_campaign_name(const std::string& name, const std::string& id, const std::vector<sim::SaveInfo>& saves) {
    std::set<std::string> taken;
    for (const sim::SaveInfo& s : saves)
        if (s.loadable && s.meta.campaign.id != id) taken.insert(s.meta.campaign.name);
    if (!taken.contains(name)) return name;
    for (int k = 2;; ++k)
        if (const std::string n = name + " (" + std::to_string(k) + ")"; !taken.contains(n)) return n;
}

std::map<std::string, std::string> latest_campaign_names(const std::vector<sim::SaveInfo>& saves) {
    std::map<std::string, std::pair<std::string, std::string>> best;  // id -> (saved_at, name)
    for (const sim::SaveInfo& s : saves) {
        if (!s.loadable || s.meta.campaign.id.empty() || s.meta.campaign.name.empty()) continue;
        auto& b = best[s.meta.campaign.id];
        if (b.second.empty() || s.meta.saved_at > b.first) b = {s.meta.saved_at, s.meta.campaign.name};
    }
    std::map<std::string, std::string> out;
    for (const auto& [id, b] : best) out[id] = b.second;
    return out;
}

sim::SaveMeta with_latest_name(const sim::SaveMeta& meta, const std::map<std::string, std::string>& latest) {
    sim::SaveMeta m = meta;
    if (const auto it = latest.find(m.campaign.id); it != latest.end()) m.campaign.name = it->second;
    return m;
}

std::string campaign_line(const sim::SaveMeta& meta, const std::string& scenario_name) {
    const std::string name = campaign_display_name(meta, scenario_name);
    const std::string state = meta.player_name.empty() ? std::string("Osservatore") : meta.player_name;
    return name.find(state) == std::string::npos ? name + " · " + state : name;
}

CampaignNameCheck check_campaign_name(std::string_view text) {
    CampaignNameCheck out;
    std::size_t a = 0, b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t')) --b;
    out.name = std::string(text.substr(a, b - a));
    if (out.name.empty()) {
        out.reason = "Il nome è vuoto: scrivi un nome per la campagna.";
        return out;
    }
    const auto cps = decode_utf8(out.name);
    if (!cps) {
        out.reason = "Il nome contiene caratteri non validi.";
        return out;
    }
    if (cps->size() > kMaxCampaignNameChars) {
        out.reason = "Il nome è troppo lungo: al massimo " + std::to_string(kMaxCampaignNameChars) + " caratteri.";
        return out;
    }
    for (const char32_t c : *cps)
        if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) || c == 0x2028 || c == 0x2029) {
            out.reason = "Il nome contiene caratteri di controllo.";
            return out;
        }
    out.ok = true;
    return out;
}

bool rename_campaign(sim::CampaignIdentity& campaign, std::string_view text, std::string& reason) {
    const CampaignNameCheck check = check_campaign_name(text);
    if (!check.ok) {
        reason = check.reason;
        return false;
    }
    campaign.name = check.name;
    return true;
}

const char* campaign_status_label(sim::CampaignStatus status) {
    switch (status) {
        case sim::CampaignStatus::Complete: return "completa";
        case sim::CampaignStatus::Legacy: return "precedente alla 4.8";
        case sim::CampaignStatus::Damaged: return "dati della campagna danneggiati";
        case sim::CampaignStatus::Inconsistent: return "origine non coerente con il salvataggio";
    }
    return "";
}

std::vector<CampaignGroup> group_by_campaign(const std::vector<sim::SaveInfo>& saves) {
    std::vector<CampaignGroup> out;
    std::map<std::string, std::size_t> at;
    for (std::size_t i = 0; i < saves.size(); ++i) {
        const sim::SaveInfo& s = saves[i];
        if (!s.loadable || s.meta.campaign.id.empty()) continue;
        auto [it, fresh] = at.try_emplace(s.meta.campaign.id, out.size());
        if (fresh) out.push_back({s.meta.campaign.id, {}, false});
        CampaignGroup& g = out[it->second];
        if (!g.saves.empty()) {
            const sim::CampaignIdentity& first = saves[g.saves.front()].meta.campaign;
            const sim::CampaignIdentity& c = s.meta.campaign;
            if (first.created_at != c.created_at || first.origin.scenario != c.origin.scenario || first.origin.start_date != c.origin.start_date ||
                first.origin.nation != c.origin.nation)
                g.conflict = true;
        }
        g.saves.push_back(i);
    }
    return out;
}

std::size_t saves_of_campaign(const std::vector<sim::SaveInfo>& saves, const std::string& id) {
    std::size_t n = 0;
    for (const sim::SaveInfo& s : saves) n += s.loadable && !id.empty() && s.meta.campaign.id == id ? 1 : 0;
    return n;
}

}  // namespace aeternum::game
