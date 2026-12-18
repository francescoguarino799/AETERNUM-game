#pragma once
// E4.5: what a war leaves behind (docs/military.md, "Guerra e pace", "Città e terra bruciata", "Destino della
// Corona"). Plain data, saved with the game. A war itself stays what it was, a relation "war" of the campaign:
// a WarRecord says why it was begun and how it went. Rules: sim/war_rules.hpp.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace aeternum::sim {

// territory | claim | reconquest | dynastic | defend_ally | vassalize | liberate | independence | reparations | ransom | status_quo;
// unstated: a war of the scenario's data, whose motive the game does not know and does not invent.
struct WarRecord {
    std::string a, b;  // a began it
    std::string goal = "unstated";
    std::vector<std::string> provinces;  // what the goal names, when it names provinces
    std::string for_state;               // the state defended or to be freed
    int start = 0;                       // serial day
    int battles_a = 0, battles_b = 0;    // won
    std::int64_t losses_a = 0, losses_b = 0;  // men, in battle
    // E4.5.1: what the war has done to each side, month by month (sim/war_peace.cpp).
    int weariness_a = 0, weariness_b = 0;     // thousandths: 1000, it cannot go on
    int capacity_a = 0, capacity_b = 0;       // men it could keep under arms when the war began, or the most it has had
    std::int64_t counted_a = 0, counted_b = 0;  // losses already weighed
    int score_sample = 0, score_then = 0;     // a's score half a year ago, and the half year before
    int last_action = 0;                      // serial day of the last battle, siege or occupation between the two; 0: none yet
    std::string bond;                         // vassal | tributary | personal_union the war has suspended; for_state is the subject
};

// One thing a treaty does. Each kind reads only the fields it needs.
struct PeaceClause {
    std::string kind;  // cede_province | return_province | reparations | liberate_state | independence | vassalize | personal_union | common_ruler | abdication | annex | release_prisoner | ransom | renounce_claim (ED-3.6) | status_quo
    std::string province;
    std::string tag;              // the state concerned: freed, made independent
    std::int64_t money = 0;       // reparations: d.c. a month; ransom: d.c. once
    int months = 0;               // reparations
    std::uint64_t character = 0;  // release_prisoner, ransom
    PeaceClause() = default;
    PeaceClause(std::string kind_, std::string province_ = {}, std::string tag_ = {}, std::int64_t money_ = 0, int months_ = 0, std::uint64_t character_ = 0)
        : kind(std::move(kind_)), province(std::move(province_)), tag(std::move(tag_)), money(money_), months(months_), character(character_) {}
};
struct PeaceOffer {
    std::uint64_t id = 0;
    std::string from, to;
    std::vector<PeaceClause> clauses;
    int day = 0, expires = 0;
    std::uint64_t counter_of = 0;  // the offer it answers, 0 = none
    std::string note;              // E4.5.1: why it answers as it does, in its own words
};
// What a treaty makes one state pay another, month by month.
struct Reparation {
    std::string payer, payee;
    std::int64_t monthly = 0;  // d.c.
    int months_left = 0;
};

// How large a state wants its army in peace, and since when (the AI's; the player is never cut).
struct Establishment {
    int target = -1;      // regiments; -1: not weighed yet
    int peace_since = 0;  // serial day the state's last war ended; 0: none seen
    int threat = 0;       // thousandths: what the neighbours add to its needs, for the diagnostics
    bool at_war = false;  // last time it was looked at: how the end of a war is seen, whoever ended it
};

// A province that a war has hurt, or that its owner has ordered to burn. Absent: whole, nothing ordered.
struct CityState {
    int integrity = 1000;  // thousandths of its structures standing
    int development_lost = 0;  // what the devastation took off ProvinceEconomy::development and rebuilding can give back
    int level = 0;         // the worst devastation it has undergone and not yet recovered from (1..4)
    int devastated_on = 0;
    std::string devastated_by;
    int order_level = 0;   // an order under way: 0 none, 1..4
    int order_ready = 0;   // the serial day it is carried out
    std::string order_by;
    bool invest = false;   // its owner pays to rebuild it faster
    std::int64_t spent_rebuilding = 0;
    std::int64_t destroyed_stock = 0, evacuated_stock = 0;  // milli-units, all goods: a record
};

// The ruler before the fall of the capital.
struct CrownState {
    std::string decision;       // "" | stay | fled
    int decided_on = 0;
    int stay_until = 0;         // the bonus of its presence ends here
    std::string seat;           // where the court is, "" = the capital
    int seat_arrival = 0;       // the court is on the road until this serial day; 0 = settled
    std::uint64_t regent = 0;   // an heir governing for a ruler in captivity; 0 = none, or a council
    bool regency = false;
    int coordination_until = 0;  // the court on the road, or just arrived: morale of the state's armies recovers less
};
// A capital that fell today: read and forgotten by sim/war_crown.cpp the same day, not saved.
struct CapitalFall {
    std::string province, owner, by;
    bool surrendered = false;
    int blockade_days = 0;
};
// E4.5.1: two crowns on one head (sim/succession.hpp). personal: the junior follows the senior abroad and they cannot
// fight each other; common_ruler: one person, two foreign policies. Neither gives the senior a province of the junior.
struct CrownUnion {
    std::string junior, senior, kind = "personal";
    int since = 0;
};
// A throne claimed by someone other than who sits on it. Opened only when the realm's conditions call for it.
struct SuccessionContest {
    std::uint64_t claimant = 0;
    std::string backer;          // a foreign state behind the claimant, "" = none
    std::string cause;           // what opened it, for the interface
    int since = 0, support = 0;  // thousandths of what the claimant needs
    bool civil_war = false;
    int war_since = 0;
};
// A ruler who has lost the throne and lives: a claimant in waiting, unlike a dead one.
struct FormerRuler {
    std::string nation, how;  // how: abdication | captivity | deposed | union
    int since = 0;
};
struct Prisoner {
    std::uint64_t character = 0;
    std::string nation;  // whose ruler it was
    std::string holder;
    int since = 0;
    std::int64_t ransom = 0;  // d.c. asked
};

}  // namespace aeternum::sim
