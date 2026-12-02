#pragma once
// E4.4.1: what the armies' campaigns did, for the reports (aeternum_sim run --campaign-report FILE).
// Off by default (GameState::campaign_diagnostics is null). Read by no rule, not saved, not in the
// checksum: turning it on changes nothing in the game.

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace aeternum::sim {

struct CampaignDiagnostics {
    // One army disbanded, and why the state did it.
    struct Disband {
        int day = 0;
        std::string tag;
        std::uint64_t army = 0;
        int men = 0, regiments = 0;
        std::string reason;  // structural, reinforcement, campaign_bill, player_order
        std::int64_t treasury = 0, debt = 0, income = 0, military = 0, reinforcement = 0, campaign = 0, balance = 0;
        int loans = 0;
        int regiments_left = 0;       // of the state, after it
        int days_since_war = -1;      // -1: no war seen in this run
        int days_since_recruit = -1;  // -1: it raised none in this run
        std::int64_t wood_stock = 0, cloth_stock = 0;  // where the army stood
        std::string province;
    };
    std::vector<Disband> disbands;

    // A good the campaigns ask of the provinces, in milli-units.
    struct GoodTally {
        std::int64_t asked = 0, stock_before = 0, bought = 0, stock_after = 0;
        std::int64_t unmet_no_stock = 0, unmet_no_money = 0;
        std::int64_t army_months = 0, army_months_short = 0;
        std::int64_t prepared = 0;  // bought in advance, beside what was asked for this month
        std::int64_t bought_in_market = 0;  // of `bought`, from other provinces of its market
        std::int64_t all_asked = 0, all_given = 0;  // of every army that month, even those fully supplied (grain only)
    };
    std::map<std::string, GoodTally> goods;

    // Months in a row a province could not give what armies asked of it.
    std::map<std::string, std::map<std::string, int>> running;     // good -> province -> months so far
    std::map<std::string, std::map<int, int>> shortage_lengths;    // good -> months -> how many spells
    std::map<std::string, std::map<std::string, int>> short_provinces;  // good -> province -> months
    std::map<std::string, std::set<std::string>> short_states;
    std::map<std::string, std::set<std::uint64_t>> short_armies;
    std::map<std::string, std::int64_t> world_stock_start, world_stock_end;

    // Money, thousandths of a d.c., as it went on the bill.
    std::map<std::string, std::int64_t> spent;

    // Preparations made, by kind and situation; quarters in and out; and what became of the provisions.
    std::map<std::string, std::int64_t> counters;
    struct OpenPreparation {
        std::string kind;
        int days_needed = 0;
    };
    std::map<std::uint64_t, std::vector<OpenPreparation>> open_preparations;
    std::int64_t provisions_bought = 0, provisions_eaten = 0, provisions_returned = 0, provisions_lost = 0;

    // A picture every month, for means over the whole run instead of its last month.
    struct Month {
        int day = 0, armies = 0, men = 0, in_quarters = 0, with_loans = 0, bankrupt = 0, at_war = 0;
        std::int64_t pay = 0, campaign = 0, reinforcement = 0, income = 0, balance = 0;
    };
    std::vector<Month> months;

    // For the proximity of a disbanding to a war.
    std::map<std::string, int> last_war_day, last_recruit_day;
    std::map<std::string, std::vector<int>> war_starts;
    std::map<std::string, bool> was_at_war;

    void note_month_of(const std::string& tag, bool war, int day);
    void close_shortages();  // ends the spells still open, at the end of a run
    [[nodiscard]] std::string to_json() const;
};

}  // namespace aeternum::sim
