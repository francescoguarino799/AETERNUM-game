#include "sim/campaign_diagnostics.hpp"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

namespace aeternum::sim {

void CampaignDiagnostics::note_month_of(const std::string& tag, bool war, int day) {
    bool& was = was_at_war[tag];
    if (war && !was) war_starts[tag].push_back(day);
    was = war;
    if (war) last_war_day[tag] = day;
}

void CampaignDiagnostics::close_shortages() {
    for (auto& [good, provinces] : running)
        for (auto& [province, length] : provinces)
            if (length > 0) ++shortage_lengths[good][length];
    running.clear();
}

std::string CampaignDiagnostics::to_json() const {
    using nlohmann::json;
    json out = json::object();

    json list = json::array();
    for (const Disband& d : disbands) {
        int to_next_war = -1;
        if (const auto w = war_starts.find(d.tag); w != war_starts.end())
            if (const auto next = std::lower_bound(w->second.begin(), w->second.end(), d.day); next != w->second.end()) to_next_war = *next - d.day;
        list.push_back({{"day", d.day},
                        {"tag", d.tag},
                        {"army", d.army},
                        {"men", d.men},
                        {"regiments", d.regiments},
                        {"reason", d.reason},
                        {"province", d.province},
                        {"treasury", d.treasury},
                        {"debt", d.debt},
                        {"loans", d.loans},
                        {"income", d.income},
                        {"military", d.military},
                        {"reinforcement", d.reinforcement},
                        {"campaign", d.campaign},
                        {"balance", d.balance},
                        {"regiments_left", d.regiments_left},
                        {"days_since_war", d.days_since_war},
                        {"days_to_next_war", to_next_war},
                        {"days_since_recruit", d.days_since_recruit},
                        {"wood_stock", d.wood_stock},
                        {"cloth_stock", d.cloth_stock}});
    }
    out["disbands"] = std::move(list);

    json goods_out = json::object();
    for (const auto& [good, g] : goods) {
        json lengths = json::object();
        if (const auto it = shortage_lengths.find(good); it != shortage_lengths.end())
            for (const auto& [months_long, n] : it->second) lengths[std::to_string(months_long)] = n;
        std::vector<std::pair<int, std::string>> worst;
        if (const auto it = short_provinces.find(good); it != short_provinces.end())
            for (const auto& [province, n] : it->second) worst.emplace_back(n, province);
        std::sort(worst.begin(), worst.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        json top = json::array();
        for (std::size_t i = 0; i < worst.size() && i < 10; ++i) top.push_back({worst[i].second, worst[i].first});
        const auto count_of = [&](const auto& all) { const auto it = all.find(good); return it == all.end() ? std::size_t{0} : it->second.size(); };
        goods_out[good] = {{"asked", g.asked},
                           {"stock_before", g.stock_before},
                           {"bought", g.bought},
                           {"stock_after", g.stock_after},
                           {"unmet_no_stock", g.unmet_no_stock},
                           {"unmet_no_money", g.unmet_no_money},
                           {"army_months", g.army_months},
                           {"army_months_short", g.army_months_short},
                           {"prepared", g.prepared},
                           {"bought_in_market", g.bought_in_market},
                           {"all_asked", g.all_asked},
                           {"all_given", g.all_given},
                           {"shortage_lengths", std::move(lengths)},
                           {"provinces_short", worst.size()},
                           {"states_short", count_of(short_states)},
                           {"armies_short", count_of(short_armies)},
                           {"worst_provinces", std::move(top)},
                           {"world_stock_start", world_stock_start.count(good) ? world_stock_start.at(good) : 0},
                           {"world_stock_end", world_stock_end.count(good) ? world_stock_end.at(good) : 0}};
    }
    out["goods"] = std::move(goods_out);

    out["spent"] = spent;
    out["counters"] = counters;
    out["provisions"] = {{"bought", provisions_bought}, {"eaten", provisions_eaten}, {"returned", provisions_returned}, {"lost", provisions_lost}};

    json month_list = json::array();
    for (const Month& m : months)
        month_list.push_back({m.day, m.armies, m.men, m.in_quarters, m.with_loans, m.bankrupt, m.at_war, m.pay, m.campaign, m.reinforcement, m.income, m.balance});
    out["months_columns"] = {"day", "armies", "men", "in_quarters", "with_loans", "bankrupt", "at_war", "pay", "campaign", "reinforcement", "income", "balance"};
    out["months"] = std::move(month_list);
    return out.dump();
}

}  // namespace aeternum::sim
