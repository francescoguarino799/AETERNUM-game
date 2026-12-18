#pragma once
// The campaign simulation (docs/simulation.md): one state of the world, a
// calendar that only moves in whole days, systems run in a fixed order, events
// scheduled on dates, randomness derived from a recorded seed. No graphics: the
// game draws what this state says and changes it only through its rules.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "sim/army_campaign.hpp"
#include "sim/army_fatigue.hpp"
#include "sim/campaign_diagnostics.hpp"
#include "sim/chronicle.hpp"
#include "sim/decision_telemetry.hpp"
#include "sim/logistics_stats.hpp"
#include "sim/war_stats.hpp"
#include "sim/war_state.hpp"
#include "sim/strategy.hpp"
#include "sim/climate_exposure.hpp"
#include "sim/date.hpp"
#include "sim/random.hpp"
#include "world/campaign.hpp"

namespace aeternum::world {
struct WorldMap;
}

namespace aeternum::sim {

// Something that will happen on a day: a documented fact of the scenario or a
// consequence of the rules. Same day: higher priority first, then in the order
// scheduled (id). An event runs once: it leaves the queue when it runs or is
// cancelled, and a keyed event is never scheduled twice.
struct ScheduledEvent {
    std::uint64_t id = 0;  // unique in the campaign, never reused
    int day = 0;           // serial day
    int priority = 0;
    std::string kind;     // handler name, e.g. "reign_end"
    std::string key;      // optional identity: "" or e.g. "reign_end:OTT"
    std::string subject;  // usually a nation tag
    std::string text;
    std::string source;   // citation when the event comes from the dataset
};
struct EventOrder {
    bool operator()(const ScheduledEvent& a, const ScheduledEvent& b) const {
        if (a.day != b.day) return a.day < b.day;
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.id < b.id;
    }
};
struct EventSpec {
    int day = 0;
    std::string kind, subject, text, source;
    int priority = 0;
    std::string key;
};
enum class EventStatus { Pending, Done, Cancelled, Unknown };

// What changed during an advance, for the interface to refresh what depends on
// it (borders and labels on holders, cards on rulers). Set by the rules.
struct Changes {
    bool owners = false;  // holders or controllers of provinces
    bool heads = false;   // heads of state
};
struct AdvanceReport {
    int days = 0, months = 0, years = 0, events = 0;
    Changes changes;
    bool finished = false;  // the end date has been reached
};

// What happened, in order: the history of this campaign.
struct LogEntry {
    int day = 0;
    std::string kind, subject, text;
};

// --- economy (phase 3.4, docs/economy.md) ------------------------------------
// Money in thousandths of a ducat and stability in thousandths of a point:
// integers, so every machine computes the same campaign.
using Money = std::int64_t;
inline constexpr Money kDucat = 1000;

struct ProvinceEconomy {
    int development = 0;
    bool coastal = false;
    // Share of its income a province yields after last month's supply of essential
    // goods (docs/goods.md), thousandths: 1000 = no shortage, set by the markets.
    int supply_permille = 1000;
};

// One month of a state's accounts, item by item.
struct Ledger {
    Money tax = 0, production = 0;                   // income
    Money court = 0, administration = 0, interest = 0;  // expenses
    Money military = 0;                                 // upkeep of regiments and commanders (docs/military.md)
    Money reinforcement = 0;                            // men replaced in the regiments this month
    Money collection = 0;  // what the collectors keep of the taxes they raise (P0.3, docs/economy.md)
    Money upkeep = 0;      // upkeep of the development above the base: towns, roads, harbours (P0.3)
    // P0.3.3: `tax` is what the taxes come to (due); with private economies they are paid out of
    // the people's money, and what it could not cover is `uncollected` (lost, not owed later).
    // A forecast has none: it is known only when the month closes.
    Money uncollected = 0;
    Money campaign = 0;  // E4.4: what its armies needed beyond pay and rations, bought last month (sim/army_campaign.hpp)
    Money war = 0;       // E4.5: scorched earth carried out, rebuilding, what armies bought in cities, last month (sim/war_city.hpp)
    [[nodiscard]] Money income() const { return tax + production - uncollected; }
    [[nodiscard]] Money expenses() const { return court + administration + interest + military + reinforcement + collection + upkeep + campaign + war; }
    [[nodiscard]] Money balance() const { return income() - expenses(); }
};

struct MonthRecord {
    int day = 0;  // first day of the month that followed
    Money treasury = 0, income = 0, expenses = 0;
};

// A national currency (docs/currency.md). Its rate (rate_micro) is the millionths of
// a ducato di conto one unit is worth; the treasury and loans of its issuer are held
// in it. Fields marked "prepared" exist for the monetary policy of later phases and
// do not act yet.
struct Currency {
    std::string id;        // stable: "cur_<tag>", never reused
    std::string issuer;    // nation tag
    std::string name, plural, symbol;
    std::string unit;      // what one unit is (a coin, a money of account)
    std::string standard;  // gold | silver | billon | money_of_account | unknown
    std::string metal;     // gold | silver | "" (not documented)
    int fine_mg = 0;       // fine metal in one unit, milligrams; 0 = not documented
    std::string valuation; // metal (rate from the gold content) | conventional (one ducato di conto)
    std::string status;    // documented | named | fallback
    std::vector<std::string> sources;
    std::string notes;
    std::int64_t intrinsic_micro = 1'000'000;  // value from the metal (or the convention), ducati di conto x1e6
    std::int64_t rate_micro = 1'000'000;       // exchange value now
    int credibility = 700, credibility_start = 700;  // of the issuer, thousandths
    int price_level = 1000;   // prepared: purchasing power = 1 / price level (constant until markets)
    int seigniorage = 0;      // prepared: thousandths kept by the mint
    int rate_updated = 0;     // serial day
    std::vector<std::pair<int, std::int64_t>> rates;  // (day, rate_micro), the yearly history
};
struct CountryEconomy {
    std::string currency;      // id in GameState::currencies; "" = held in ducati di conto
    Money treasury = 0;        // in the state's currency
    std::vector<Money> loans;  // principal of each loan, in the state's currency
    Money trade_balance = 0;   // last month's net sales of goods to other states, in the state's currency
    Money customs = 0;         // last month's duties collected, in the state's currency (docs/trade_policy.md)
    Money customs_base = 0;    // d.c.: the value of the goods those duties were levied on
    Money imports_year = 0, exports_year = 0;  // d.c. at base prices, non-essential goods, since January (the AI's duties)
    int tax_level = 1;         // index in the rules' tax levels (0 low, 1 normal, 2 high)
    std::int64_t stability = 0;  // thousandths of a point
    Ledger last_month;
    std::vector<MonthRecord> history;  // the last 24 months, oldest first
    int bankruptcies = 0;
    int credit_until = 0;  // serial day: after a bankruptcy no banker lends before it (0 = never suspended)
    // The private economy of its provinces (P0.3.2, GameState::private_economy): producers and
    // consumers as one account, in the state's currency. It is paid for what they sell, pays
    // for what they buy, receives what the state spends on its people; never below zero.
    Money private_money = 0;
    Money private_start = 0;  // what the treasury paid in to start it, in the state's currency
    // P0.3.3: the taxes of the month closed today, still to be paid by the people after the
    // markets of the same day (collect_taxes); always 0 between days, so never saved.
    Money tax_pending = 0;
    // Diagnostics only (aeternum_sim run --report, sim/money_report.hpp): every change of
    // the treasury and of the private account by cause, in the state's currency, the monthly
    // accounts summed in d.c., the purchases its people could not pay (d.c.). Written only
    // while GameState::trace_money is on; not saved, not in the checksum.
    struct Trace {
        std::map<std::string, Money> national, private_national;
        Ledger accounts;
        Money refused_dc = 0;
        Money uncollected_national = 0;  // taxes due its people could not pay (P0.3.3)
    } trace;
    // Serial days before 1970 are negative: 0 cannot be compared, it means "never".
    [[nodiscard]] bool credit_open(int today) const { return credit_until == 0 || credit_until <= today; }
    [[nodiscard]] Money debt() const {
        Money d = 0;
        for (const Money l : loans) d += l;
        return d;
    }
};

// --- goods and regional markets (Trade phase 2, docs/goods.md) ---------------------
// Physical quantities, never money: thousandths of the good's unit (a tonne of
// grain, a piece of cloth, ...), integers like money.
using Quantity = std::int64_t;
inline constexpr Quantity kUnit = 1000;

// One good in one province over the last month (stock is now).
struct GoodFlow {
    Quantity stock = 0;
    Quantity produced = 0;
    Quantity demand = 0;       // potential: what the province (and the armies in it) would consume
    Quantity consumed = 0;     // what it did consume, from its stock and what it bought
    Quantity requisitioned = 0;  // taken by armies standing in it (part of consumed)
    Quantity bought = 0, sold = 0;
    Quantity unmet = 0;        // demand - consumed
    Quantity spoiled = 0;      // decay and stock above the storage limit
    Quantity imported = 0, exported = 0;  // from and to other markets (Trade phase 3, docs/trade.md)
    // P1.1: what the armies standing there wanted of it this month (part of demand); derived by the
    // markets every month and read the same day by the armies' supply: not saved.
    Quantity troops = 0;
    // P1.2.7: taken from its stock the same day for armies standing elsewhere in its market: an outflow
    // beside sold and exported, not its people's consumption (docs/audit/MILITARY_REGIONAL_SUPPLY.md);
    // derived every month, not saved.
    Quantity foraged = 0;
};

// The goods of a province and where it trades. The geography is copied from the
// map when the markets are built, so a save does not depend on the map.
struct ProvinceGoods {
    std::string market;     // id in GameState::markets
    bool located = false;   // geography known (from the map)
    int lat_milli = 0, lon_milli = 0;  // thousandths of a degree of its seed point
    std::string continent;
    std::map<std::string, GoodFlow> goods;  // by good id
};

// One good in one regional market. The price is real: millionths of a ducato di
// conto per unit at the purchasing power of the money of account; nominal prices
// come from it, the market's currency and its price level (sim/goods.hpp).
struct MarketGood {
    std::int64_t price_micro = 0;
    Quantity supply = 0, demand = 0, traded = 0;  // last month, whole market
    Quantity imported = 0, exported = 0;          // last month, from and to other markets
};

struct Market {
    std::string id;        // stable: "mkt_" + the smallest province id it was built with
    int lat_milli = 0, lon_milli = 0;  // centre: mean of its provinces' points (set with the trade network)
    std::string name;
    std::string currency;  // the currency its prices are quoted in ("" = ducati di conto)
    std::vector<std::string> provinces;  // sorted
    std::map<std::string, MarketGood> goods;
};

// A link of the trade network between two markets (docs/trade.md). The topology,
// lengths, costs and capacities are built once from the map and saved; open,
// closed and used are this month's.
struct TradeLink {
    std::string id;     // stable: "lnk_<market a>_<market b>_<mode>", a < b
    std::string a, b;   // market ids
    std::string mode;   // land | sea
    int km = 0;         // between the centres of the two markets
    std::int64_t cost_micro = 0;  // real millionths of d.c. per tonne
    Quantity capacity = 0;        // thousandths of a tonne per month
    std::vector<std::uint32_t> zones;  // sea zones it sails through (indices in the map)
    bool open = true;
    std::string closed;  // why: "war", "blockade"
    Quantity used = 0;   // last month
};
// A transfer between two markets last month.
struct TradeFlow {
    std::string good, from, to;  // good id, market ids
    Quantity quantity = 0;
    Money paid = 0, transport = 0;  // d.c.: all the importers paid, of which for the transport
    int links = 0;
};

// --- merchants, companies and finance (Trade phase 4, docs/merchants.md) -----------
// An economic actor with its own capital, apart from any treasury: a house of the
// merchants of a market (an aggregate, not a person), a guild pooling houses of one
// state, a company founded by a state. Parties of loans and contracts are written
// "state:<TAG>" or "merchant:<id>".
struct MerchantResults {
    Money bought = 0, sold = 0, transport = 0;  // d.c.
    Money interest_paid = 0, interest_received = 0, dividends = 0;  // d.c.
    Quantity moved = 0;                         // thousandths of units carried
    int operations = 0;
    Money unfunded = 0;                         // d.c. of goods it would have bought with more capital
    Money duties = 0;                           // d.c. paid to states at their borders (docs/trade_policy.md)
    [[nodiscard]] Money profit() const { return sold - bought - transport - duties - interest_paid + interest_received; }
};
struct Merchant {
    std::uint64_t id = 0;     // stable, never reused
    std::string name;
    std::string kind;         // house | guild | company
    std::string state;        // nationality: tag
    std::string home;         // market id (houses trade from and to it)
    std::string currency;     // of its capital
    Money capital = 0;        // cash, in `currency`
    std::string status = "active";  // active | dissolved
    std::vector<std::pair<std::uint64_t, Money>> members;  // guild: member house and its share (d.c. paid in)
    int founded = 0;
    int credit_until = 0;     // after a default: no new loan before this day (0 = never)
    MerchantResults month, year, total;
    // Diagnostics only, like CountryEconomy::trace: every change of the capital by cause, in
    // `currency`, while GameState::trace_money is on; not saved, not in the checksum.
    std::map<std::string, Money> trace;
};
// A loan between two parties, in the lender's currency.
struct FinanceLoan {
    std::uint64_t id = 0;
    std::string lender, borrower;  // "state:TAG" | "merchant:ID"
    std::string currency;
    Money principal = 0, outstanding = 0;   // in `currency`
    int rate_permille = 0;                  // a year
    int months = 0;                         // to repay the principal, in equal parts
    int start = 0, maturity = 0;            // serial days
    std::string status = "active";          // active | repaid | defaulted
    Money paid_principal = 0, paid_interest = 0;
    Money arrears_interest = 0, arrears_principal = 0;
    int missed = 0;                          // months in a row not paid in full
    bool restructured = false;               // its term was extended once (docs/merchants.md)
};
// A supply contract: a merchant delivers a good from one market to the provinces of
// a state in another, every month, at a price fixed when signed.
struct SupplyContract {
    std::uint64_t id = 0;
    std::string buyer;                // state tag
    std::uint64_t seller = 0;         // merchant id
    std::string good, from, to;       // good id, market ids
    Quantity total = 0, per_month = 0, delivered = 0;
    std::int64_t price_micro = 0;     // per unit, millionths of `currency`
    std::string currency;             // the buyer's
    int start = 0, end = 0;           // serial days
    std::string status = "active";    // active | completed | cancelled | defaulted
    Money paid = 0;                   // in `currency`
    int shortfalls = 0;               // months in a row delivered less than due
    Quantity last_month = 0, last_due = 0;
};

// --- trade policy (Trade phase 5, docs/trade_policy.md) ---------------------------
// A state's duties, in thousandths of the value: on goods entering from another state
// (import) and leaving for another state (export), with rates of its own for some goods.
struct TradePolicy {
    int import_permille = 0, export_permille = 0;
    std::map<std::string, std::pair<int, int>> goods;  // good -> (import, export)
    int since = 0;                                      // serial day of the last change
};
// A trading privilege granted by a state to an actor: alone among merchants it may buy
// from or sell to the grantor's provinces in a market a good, free of the grantor's duties.
struct Concession {
    std::uint64_t id = 0;
    std::string grantor;          // state tag
    std::uint64_t beneficiary = 0;  // merchant id
    std::string market, good;
    int since = 0, until = 0;
    std::string status = "active";  // active | expired | revoked
    Money fee = 0;                  // paid once by the beneficiary, in the grantor's currency
};

// --- economic crises (Trade phase 6, docs/economy_integration.md) -------------------
// A crisis recognised from an imbalance of the simulation, with its cause; it adds no
// penalty of its own (sim/crises.hpp).
struct Crisis {
    std::uint64_t id = 0;
    std::string kind;     // supply | financial | commercial | monetary
    std::string subject;  // "state:TAG" | "merchant:ID" | a currency id
    std::string stage;    // financial: late | insolvent; the others: active
    std::string cause;    // in words, with the numbers that caused it
    int started = 0, ended = 0;  // serial days
    int months = 0;
    std::string status = "active";  // active | recovered
    std::int64_t measure = 0;   // its indicator now (share, value, price level)
    std::int64_t baseline = 0;  // commercial: the mean trade when it began
    int calm = 0;               // months in a row past the recovery threshold
};
// What the crises watch month by month, by state.
struct CrisisWatch {
    int supply_months = 0;      // in a row above the shortage threshold
    std::vector<Money> trade;   // d.c. of goods to and from other markets, the last months
};

// --- armies (docs/military.md) -------------------------------------------------
// A movement order. The path is computed from the current province, the destination
// and the world (sim/movement_graph.hpp) when the order is given, and found again
// only when a province on it can no longer be entered. Since format 35 (ED-3.7B) it
// is saved with the destination, the province the army is marching into, the days
// already marched towards it and, under the environment of E4.1, the share of the
// leg they covered: found again after a load, on another day and season, it could
// go another way and the game would drift from the one never saved.
struct ArmyOrder {
    std::string destination;        // "" = no order
    std::string next;               // province being entered ("" before the first day)
    int days_marched = 0;           // towards `next`
    std::int64_t leg_progress = 0;  // E4.1: billionths of the leg done, by the conditions of each day; 0 without the environment
    MarchPace pace = MarchPace::Ordinary;  // E4.2: belongs to the order, and ends with it
    std::vector<std::string> path;  // provinces still to enter, `next` first (saved since format 35)
};

// A regiment: the unit of the land forces. Its type points into the unit
// catalogue of data/rules/military.json; full strength, full morale and speed
// are copied at recruitment, so a regiment keeps its own values.
struct Regiment {
    std::uint64_t id = 0;  // unique in the campaign, never reused
    std::string type;      // infantry | cavalry | ...
    int men = 0, max_men = 0;
    std::int64_t morale = 0, max_morale = 0;  // thousandths of a point
    int experience = 0;                       // battles fought
    double km_per_day = 20;
};

struct Army {
    std::uint64_t id = 0;  // unique in the campaign, never reused
    std::string owner;     // nation tag
    std::string province;  // where it stands
    std::vector<Regiment> regiments;
    double km_per_day = 20;  // marching speed: the slowest regiment
    ArmyOrder order;
    std::uint64_t commander = 0;  // 0 = none
    std::uint64_t battle = 0;     // the battle it is fighting, 0 = none
    bool retreating = false;      // marching away from a lost battle: cannot be engaged
    int arrived = 0;              // serial day it entered its province (who held the field first)
    // P1.1: thousandths of what it needs that it got at the last close of the month (docs/military.md,
    // "Rifornimenti"): 1000 in friendly lands, what it could requisition elsewhere.
    int supply_permille = 1000;
    ArmyFatigue fatigue;  // E4.2: of the whole army (sim/army_fatigue.hpp)
    ArmyExposure exposure;  // E4.3: to cold and heat (sim/climate_exposure.hpp)
    ArmyCampaign campaign;  // E4.4: quarters, preparation, what it asked for this month (sim/army_campaign.hpp)
    [[nodiscard]] bool moving() const { return !order.destination.empty(); }
    [[nodiscard]] int men() const {
        int n = 0;
        for (const Regiment& r : regiments) n += r.men;
        return n;
    }
};

// A regiment in training: paid at the start, ready after its training days.
struct Recruitment {
    std::uint64_t id = 0;
    std::string owner, province, type;
    int days_left = 0;
    Money paid = 0;
};

// A commander generated by the rules (the 1444 dataset documents none).
struct Commander {
    std::uint64_t id = 0;
    std::string name, owner;
    int skill = 0;       // adds commander_bonus x skill to the power of the army
    int battles = 0;     // experience
    std::uint64_t army = 0;  // 0 = not assigned
    bool historical = false;  // true only for documented persons (none yet)
};

// A land battle in a province between two states at war (docs/military.md).
struct Battle {
    std::uint64_t id = 0;
    std::string province;
    std::string attacker, defender;  // nation tags
    std::vector<std::uint64_t> attackers, defenders;  // army ids
    int start_day = 0, days = 0;
    int attacker_losses = 0, defender_losses = 0;
    // Men each side brought to the field: its armies when the battle began, and every army that
    // joined it later, as they were when they came. For the panel of the battle; not in the checksum.
    int attacker_engaged = 0, defender_engaged = 0;
};

// What changed in a province during play (docs/cartography.md, evolution map):
// recorded when it happens, never sampled. kind "development": before/after
// points; kind "controller": from/to tags ("" = the owner holds it).
struct ProvinceChange {
    int day = 0;
    std::string kind;
    int before = 0, after = 0;
    std::string from, to;
};
struct ProvinceTimeline {
    int initial_development = -1;  // at the first recorded change (-1: none recorded)
    std::vector<ProvinceChange> changes;  // oldest first, at most kProvinceHistoryMax
};
inline constexpr std::size_t kProvinceHistoryMax = 96;

// ED-3.5 (sim/territory.hpp): the territorial chronology and the registry of claims. ProvinceState::owner, controller
// and claims stay the only truth; these records say how and why they changed. Not in the checksum.
struct TerritorialChange {
    std::string province, owner_before, owner_after, controller_before, controller_after;  // controller "" = the owner holds it
};
struct TerritorialEvent {
    std::uint64_t id = 0;
    int day = 0;
    std::string kind;      // cession, annexation, independence, secession, fragmentation, unification, restoration,
                           // incorporation, occupation, liberation, rebel_control, control_returned, rebel_withdrawal,
                           // capital_moved, transfer
    std::string category;  // military | diplomatic | political | administrative | dynastic
    std::string state;     // the state that loses or acts
    std::string recipient; // the state that gains ("" none)
    std::string cause;     // readable
    std::string treaty;    // the treaty, when one decided it
    std::uint64_t political_event = 0;  // PoliticalEvent::id, when one decided it
    std::string source;    // simulation | treaty | migration | developer
    std::string capital_before, capital_after;  // the capital of `state`, when it moved because of this event
    std::vector<TerritorialChange> changes;      // one per province, in the order they happened
};
struct ClaimRecord {
    std::uint64_t id = 0;
    std::string tag, province;
    std::string origin;  // scenario | founding | registry | developer | migration | treaty | restoration | succession (ED-3.6)
    std::string reason;
    int created = 0, expires = 0;  // expires 0: never
    std::string status = "active";  // active | resolved | expired | void
    int resolved = 0;
    std::string resolution;
};
inline constexpr std::size_t kTerritoryEventsMax = 20000;  // the oldest go beyond it (docs/reports/ED_3_5_TERRITORIAL_REPORT.md)
struct TerritoryState {
    std::vector<TerritorialEvent> events;  // oldest first
    std::vector<ClaimRecord> claims;       // by id
    std::uint64_t next_event_id = 1, next_claim_id = 1;
    bool built = false;  // the registry of claims covers ProvinceState::claims (build_territory)
    int open = -1;       // transient: index in `events` of the event a TerritoryScope is building (not saved)
};

struct GameState;
// Appends a change (the oldest goes beyond the limit; the initial development stays).
void record_province_change(GameState& state, const std::string& province, ProvinceChange change);

// An occupation under way: an army of `tag` standing in a province its enemy holds (docs/military.md).
// An open province is taken after `days` (occupation.days); a fortified one (P1.1: the capitals)
// only by a siege, whose `progress` grows with the besiegers' strength against the garrison and
// with their supplies, and pauses while they fight there.
struct Occupation {
    std::string tag;
    int days = 0;
    bool fortified = false;  // a siege (P1.1)
    int progress = 0;        // thousandths of the siege done (fortified only)
    // P1.3.2 (sieges only): millionths of progress beyond `progress` (0..999), the men of the garrison
    // the siege has worn down, the days the city has been closed.
    int progress_rest = 0;
    int garrison_losses = 0;
    int blockade_days = 0;
    // E4.5: what the place and the season allow today, thousandths; the garrison's grain and fuel, weighed each month.
    int pace = 1000;
    bool famine = false;
    int wear = 1000;
};

// After a peace two states may not fight again before `until` (serial day,
// docs/diplomacy.md).
struct Truce {
    std::string a, b;
    int until = 0;
};

// --- courts (docs/dynasties.md) -----------------------------------------------------
// A person of a court: a ruler, an heir, a relative. Links are ids (`father`),
// never names. `historical`: from the 1444 dataset; otherwise generated by the
// rules and said so wherever the character is shown.
struct Character {
    std::uint64_t id = 0;
    std::string nation;     // court the character belongs to
    std::string given;      // given name
    std::string name;       // full name as shown
    std::string dynasty;    // id in GameState::dynasties
    char sex = 'm';         // 'm' | 'f'
    int birth = 0;          // serial day the simulation uses (ages of heirs, mortality)
    bool birth_estimated = false;  // `birth` is the game's estimate, not a documented day
    int death = 0;          // serial day, 0 = alive
    std::vector<std::string> traits;  // ids of data/rules/dynasty.json
    std::uint64_t father = 0;         // 0 = not in the game
    bool historical = false;
    std::string note;       // where the character comes from
    // Documented identity of a historical person (docs/rulers.md); empty = unknown.
    // Shown as it is, never estimated: the age comes from `birth_date`, not `birth`.
    std::string person;                       // Wikidata Q-id
    std::string short_name, full_name;
    std::string birth_date, birth_calendar;   // partial ISO date; "julian" | "gregorian"
    std::string religion, culture;
    [[nodiscard]] bool alive() const { return death == 0; }
};
struct Dynasty {
    std::string id, name;  // name "" = not recorded in the data
    std::string nation;    // where it reigns first
    bool generated = false;
    // Phase 3.1 (docs/reports/phase-3.1/PHASE_3_1_REPORT.md): a house is not the state. Founder and founding are known only
    // for houses founded during the game (0 = not recorded: never estimated for the houses of the 1444 dataset).
    std::uint64_t founder = 0;
    int founded = 0;  // serial day, 0 = before the game or not recorded
    int extinct = 0;  // serial day the last member died or the house lost every claim, 0 = active
};
struct Court {
    std::uint64_t ruler = 0, heir = 0;  // character ids, 0 = none
    std::string law;                    // male_preference | agnatic | elective | designated (phase 3.1)
    std::string title;                  // "re", "duca", "doge"...
    int reign_start = 0;                // serial day the ruler was crowned (0 = before the game, see the dataset)
    // Phase 3.1: legitimacy of the reigning house's claim, thousandths; apart from the regime's legitimacy
    // (Polity::legitimacy). Rules and range in data/rules/statehood.json, "dynastic_legitimacy".
    int dynastic_legitimacy = -1;  // -1 = to set from `claim` by the rules (a new court, a new kind of claim)
    std::string claim;             // on what the reigning house holds the throne: documented | generated | lawful | crisis | elected | usurper
};

// --- phase 3.1: the state, its government and what happens to them --------------------------
// A change of the political order, recorded once, structured (docs/reports/phase-3.1/PHASE_3_1_REPORT.md): the base of the
// world chronology of phase 3.7. Kinds: government | regime | succession | dynasty_extinct | rename | ideology | institution.
struct PoliticalEvent {
    std::uint64_t id = 0;
    std::string state;  // tag: the stable id of the state, never its name
    std::string kind;
    int day = 0;        // serial day of the simulation
    std::uint64_t government_before = 0, government_after = 0;
    std::string regime_before, regime_after;
    std::string dynasty_before, dynasty_after;
    std::uint64_t ruler_before = 0, ruler_after = 0;  // character ids
    std::string name_before, name_after;
    std::string ideology_before, ideology_after;
    std::string cause;         // why, in Italian
    std::vector<std::string> consequences;  // what changed, in Italian
    // ED-3.2: the movement and the civil war an event of a rebellion belongs to (0 = none). Kinds of ED-3.2:
    // movement_founded | movement_spread | movement_lost_support | movement_merged | movement_split | movement_ended |
    // insurrection | rebel_army | civil_war | rebel_battle | province_taken | province_retaken | negotiation | concession |
    // repression | amnesty | autonomy | arrest | stalemate | government_victory | rebel_victory | compromise; ED-3.2B:
    // movement_reactivated (an autonomous region takes up its cause again).
    std::uint64_t movement = 0, conflict = 0;
    std::string province;  // the province it happened in, "" = the state as a whole
    // ED-3.3: a change of the map of states. Kinds: state_founded | independence | secession | territory_lost |
    // exile | state_dissolved | successor | unification | absorbed | annexation | restoration | capital_moved |
    // recognition | recognition_refused | independence_war. `source`: independence | war | treaty | agreement |
    // dissolution | fusion | restoration | collapse.
    std::string predecessor;               // tag of the state it comes from (founding, restoration) or merged into
    std::vector<std::string> successors;   // tags of the states that take its place (dissolution, fragmentation)
    std::vector<std::string> provinces;    // provinces concerned, sorted
    std::string capital_before, capital_after, source, outcome;
};
// --- ED-3.2: rebellions and civil wars (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md) --------------------
// The discontent of a province: a value moved every month towards what the conditions of the simulation ask
// (`target`), never drawn. The causes of the last month are kept with their weight, the largest first.
struct Discontent {
    int value = 0;       // 0..1000
    int target = 0;      // what the conditions asked last month
    int resentment = 0;  // left by repression, fades every month
    int relief = 0;      // left by concessions, fades every month
    int autonomy = 0;    // serial day an autonomy was granted, 0 = none
    std::vector<std::pair<std::string, int>> causes;  // cause id -> thousandths of discontent, largest first
};
// A movement of opposition of a state, before and during an armed revolt. Stage: opposition (organised discontent),
// movement (a rebel movement), insurrection (in arms), civil_war (a civil war), ended. Its armies are Army entries
// whose owner is side() ("~R<id>"), never a state: they march, fight and besiege through sim/military.
struct RebelMovement {
    std::uint64_t id = 0;
    std::string state;                // tag of the state it rises in (never changed)
    std::string name, kind, stage;    // kind: popular | independence | dynastic | religious | feudal | political | military
    int founded = 0, stage_since = 0, ended = 0, last_action = 0;
    std::vector<std::string> causes;  // cause ids that made it, the heaviest first
    std::vector<std::string> goals;   // goal ids (data/rules/rebellion.json)
    std::string ideology;             // id of statehood.json, "" = none stated
    std::string origin;               // province it was born in
    std::vector<std::string> provinces;  // provinces supporting it, sorted
    int organization = 0, support = 0;   // thousandths
    std::uint64_t leader = 0;         // character id, 0 = none known
    std::uint64_t claimant = 0;       // dynastic: the pretender it fights for
    std::string relation = "hostile";  // hostile | negotiating | truce
    std::vector<std::uint64_t> linked;  // movements merged into it or split from it
    std::uint64_t civil_war = 0;
    int raised = 0;                   // men raised since it took up arms
    int weak_months = 0;              // months in a row below the support it needs
    int strong_months = 0;            // months in a row with the strength to win (outcomes.win_men_ratio)
    std::string outcome;              // when ended
    [[nodiscard]] std::string side() const { return "~R" + std::to_string(id); }
    [[nodiscard]] bool armed() const { return stage == "insurrection" || stage == "civil_war"; }
    [[nodiscard]] bool active() const { return stage != "ended"; }
};
// A civil war: the government of a state against one or more of its movements in arms.
struct CivilWar {
    std::uint64_t id = 0;
    std::string state, cause, status;  // status: active | stalemate | ended
    int started = 0, ended = 0, last_change = 0;  // last_change: the last battle or province changing hands
    std::uint64_t government = 0;      // government in office when it began (phase 3.1)
    std::vector<std::uint64_t> movements;
    std::vector<std::string> goals;
    std::string rival_government;      // the rebels' government, "" = none (a provisional government, a pretender's court)
    std::uint64_t rival_leader = 0;
    int government_losses = 0, rebel_losses = 0;  // men lost in battle
    std::string outcome;
};
// A name the state has borne. The current official name is Nation::name (its only owner); this keeps the history.
struct StateName {
    int from = 0;  // serial day it was taken, 0 = the scenario's
    std::string official, short_name, title;
    std::string cause;
};
// The identity of a state, apart from its government and its house. The tag is the permanent id; the name may change.
struct StateIdentity {
    std::string short_name;          // "" = not specified
    bool short_derived = false;      // read from the official name by a rule ("Regno di Francia" -> "Francia"), not documented
    std::string title;               // the form of state in the name ("regno", "repubblica"...), "" = not stated
    std::vector<StateName> names;    // oldest first; the last is the current one
    std::string symbol;              // heraldic entity id (data/heraldry): the symbolic identity, not the government's
    std::vector<std::string> past_symbols;  // symbolic identities no longer used (phase 3.4)
    std::string ideology;            // id of data/rules/statehood.json "ideologies"
    int ideology_since = 0;          // serial day, 0 = the scenario's (a default of the game, not documented)
    std::uint64_t government = 0;    // id of the government in office
    int government_since = 0;        // serial day it took office, 0 = before the game
    std::string government_cause;    // how it took office
    int dissolved = 0;               // serial day the state ceased to exist, 0 = exists (phase 3.3)
    // ED-3.3 (docs/reports/phase-ed-3.3/ED_3_3_REPORT.md): birth, continuity and end of the state. Empty for the states
    // of the scenario until something happens to them.
    bool dynamic = false;            // founded during the game (its tag is "N" + a number, never reused)
    int founded = 0;                 // serial day of the founding (dynamic states)
    std::string origin;              // independence | civil_war | secession | fragmentation | successor | unification | restoration
    std::string origin_note;         // how it was born, in Italian
    std::uint64_t origin_movement = 0, origin_civil_war = 0;
    std::vector<std::string> predecessors, successors;  // tags
    std::string continuity;          // new | continuing | restored | claimed; "" = a state of the scenario
    std::string continuity_of;       // the state whose legal continuity it holds, restores or claims
    std::string name_kind;           // historical | reconstruction | generated (how its current name was made)
    std::string emblem_kind;         // historical | reconstruction | original | provisional (dynamic states)
    std::string emblem_note;         // where its emblem comes from
    std::array<std::uint8_t, 3> colors{0, 0, 0};  // second national colour (the first is Nation::color)
    bool ever_held = false;          // held a province at some point of the game
    int landless_since = 0;          // serial day it lost its last province in play, 0 = holds land or never held any
    std::string dissolution_cause;   // why it ceased to exist
    std::string absorbed_by;         // the state it was merged into
    std::vector<std::string> recognized_by, refused_by;  // dynamic states: who recognises it and who refuses (sorted)
};

// --- ED-3.4: heraldic identity (docs/reports/phase-ed-3.4/ED_3_4_REPORT.md) -------------------------------------
// A version of the visual identity of a state: what it shows (an image of the registry, data/heraldry, by entity id, or
// an original composition of the catalogue, heraldry::Composition::key), where it comes from, when and why it was
// adopted, and the versions before and after it. Versions are never rewritten: a change adds one and closes the last.
struct HeraldicVersion {
    std::uint64_t id = 0;        // permanent, never reused ("H" + id in the interface)
    std::uint64_t identity = 0;  // the heraldic identity it belongs to
    std::string state;           // tag of the state that adopted it
    int adopted = 0;             // serial day; 0 with `initial` = in use at the start of the campaign
    bool initial = false;
    bool closed = false;
    int ended = 0;               // serial day it ceased (when closed)
    // historical | reconstruction | original | provisional | derived | restored (the five categories of the report,
    // "restored" being a historical/derived version taken back)
    std::string provenance;
    std::string asset;           // registry entity whose state symbol it shows ("" = a composition)
    std::string composition;     // heraldry::Composition::key ("" = an asset)
    std::string flag;            // composition key of the flag | "registry" (the entity's documented flag) | "" = none documented
    std::string ornament;        // external ornament of the regime: crown | wreath | swords | ""
    // initial | founding | provisional_end | dynastic | institutional_variant | new_emblem | restoration | unification |
    // succession | movement
    std::string change;
    std::string cause;           // in Italian
    std::uint64_t event = 0;     // the political event that caused it (0 = none)
    std::string regime, dynasty; // at adoption ("" = none)
    std::uint64_t government = 0;
    std::uint64_t previous = 0, next = 0;  // versions of the same identity
    std::uint64_t restored_from = 0;       // the version a restoration took back
    std::string derived_from;              // what it derives from, in words of the game (a state tag, "movimento N")
    std::string end_cause;                 // why it ceased
};
// The heraldic identity: apart from the state's technical tag (a restored state continues the identity of the one it
// restores), it keeps every version, never deleted (dissolution and annexation close it, never erase it).
struct HeraldicIdentity {
    std::uint64_t id = 0;
    std::vector<std::string> states;       // tags that carried it, in order
    std::string tradition;                 // symbolic tradition (data/heraldry/catalog.json "traditions")
    std::vector<std::uint64_t> versions;   // oldest first
};
// The arms of a house founded or raised to a throne in play (original), or the record that its arms are the registry's
// (asset = entity id of a dynastic symbol). Extinction keeps them.
struct DynasticArms {
    std::string dynasty;
    std::string composition, asset;
    std::string provenance;   // original | historical | reconstruction | none
    int adopted = 0;
    int extinct = 0;          // serial day, 0 = alive
    bool restored = false;    // came back to a throne after losing it
};
// A house on a throne: the dynastic chronology of a state, apart from its arms.
struct DynasticTenure {
    std::string state, dynasty;
    int from = 0, to = 0;
    bool initial = false, closed = false;
    bool contested = false;   // came to the throne in a crisis or by usurpation
    std::string cause;
};
// The symbol of a movement, once it has a political structure (an insurrection, an autonomous region).
struct MovementSymbol {
    std::uint64_t movement = 0;
    std::string composition;
    std::string orientation;  // the movement's kind
    std::string territory;    // its first province
    int adopted = 0;
};
struct HeraldryState {
    bool built = false;
    std::uint64_t next_identity = 1, next_version = 1;
    std::uint64_t last_event = 0;    // last political event read
    std::uint64_t revision = 0;      // grows at every change (the interface's caches)
    std::uint64_t months_seen = 0;   // last month the provisional versions were checked
    std::map<std::uint64_t, HeraldicIdentity> identities;
    std::map<std::string, std::uint64_t> of_state;  // tag -> identity
    std::map<std::uint64_t, HeraldicVersion> versions;
    std::map<std::string, DynasticArms> houses;
    std::vector<DynasticTenure> tenures;
    std::map<std::uint64_t, MovementSymbol> movements;
};

// --- internal politics (docs/politics/README.md) --------------------------------------
// The political side of a Character: the person keeps its identity in
// GameState::characters; here are its place, its interests and its temper.
struct PoliticalProfile {
    std::string polity;     // tag of the state it plays in
    std::string faction;    // faction id in that polity ("" = none)
    std::string body, office;  // where it sits ("" = no seat)
    int ambition = 0, loyalty = 0;  // 0..100: loyalty to the regime
    int administration = 0, diplomacy = 0, military = 0;  // 0..20
    int prestige = 0;               // 0..1000
    std::vector<std::string> interests;  // ids of data/rules/politics.json
    std::uint64_t rival = 0;             // character id, 0 = none
    int appointed = 0;                   // serial day of the current office
    bool exiled = false;
    std::vector<std::string> career;     // "1444: cancelliere", the offices held, oldest first
};
// The political side of a Dynasty: a house, a lineage, a family of the city.
struct PoliticalFamily {
    std::string id;         // = Dynasty id
    std::string polity, faction;
    std::string rank;       // noble | patrician | ministerial | military | tribal | burgher | clerical
    std::string tradition;  // naming tradition (data/rules/political_names.json)
    std::string origin;     // province id
    int prestige = 0, wealth = 0, influence = 0;  // 0..1000
    int loyalty = 500;                            // to the regime, thousandths
    std::vector<std::string> allies, rivals;      // family ids
    std::vector<std::string> offices;             // "1444-01-01 cancelliere: Name", latest last (capped)
    int founded = 0;                              // serial day, 0 = before the game
    bool extinct = false, exiled = false;
};
struct Faction {
    std::string id, name, kind;
    int power = 0;                   // thousandths of the political power of the state
    int support_government = 500;    // thousandths
    int support_regime = 500;
    int loyalty = 500;               // of its members to the regime (mean)
    int mobilization = 0, organization = 0, army_influence = 0;  // thousandths
    std::string goal = "keep";       // keep | change_government | reform_regime | overthrow_regime
    int centralization = 0, tradition = 0;  // positions, -1000..1000
    std::vector<std::string> interests;
    std::uint64_t leader = 0;        // character id
    int concessions = 0, repression = 0, promises = 0;  // memory, fading every month
    int grievance = 0;               // what went wrong lately (scandals, losses), fading
    bool excluded = false;           // no seat in the institutions (e.g. the popolo minuto)
    bool in_government = false;
};
struct Seat {
    std::string office;      // office id, or "seat_N" for an assembly
    std::string title;       // as shown: "cancelliere", "seggio"
    std::uint64_t holder = 0;  // character id, 0 = vacant
    std::string faction;
    std::string member_of;   // for a college of states: the tag whose ruler sits
};
struct PoliticalBody {
    std::string id, name, kind;  // council | assembly | college | magistracy
    std::string selection;       // appointed | apportioned | elected | elected_by | member_states | coalition
    std::vector<Seat> seats;
    int threshold = 500;
    int last_election = 0;
};
struct Government {
    std::uint64_t leader = 0;
    std::vector<std::string> coalition;  // faction ids
    int formed = 0;
    int strain = 0, stability = 0;       // thousandths (ElectoralSim: strain x1000, stability 0..1000)
    int support = 0;                     // thousandths of the power behind it
};
struct PoliticalCrisis {
    int level = 0;          // 0 none, 1 government, 2 control, 3 revolutionary
    std::string kind, text;
    int since = 0;
};
struct Revolution {
    bool active = false;
    std::string goal;                 // change_government | reform_regime | overthrow_regime
    std::vector<std::string> factions;
    int since = 0, months = 0, duration = 0;
    int rebels = 0, loyal = 0;        // men on each side
    bool civil_war = false;
    std::string outcome;              // of the last one
    int ended = 0;                    // serial day the last one ended
};
// A social group of a state (docs/politics/README.md, "Società"): its share of the
// society's weight, derived every year from what the game knows (development of
// the provinces, the coasts, wars, armies, debt, administration), never from
// population figures the data do not have. It changes the power of the factions
// that draw on it.
struct SocialGroup {
    std::string id;
    int share = 0;     // thousandths of the society
    int baseline = 0;  // share at the start: the factions' power moves with share / baseline
    int trend = 0;     // change in the last year, thousandths
    std::string cause; // the driver that weighs most on it now
};
struct Polity {
    std::string tag, regime;
    std::vector<SocialGroup> society;
    int war_months = 0;  // months at war in the last twelve (rolling)
    std::vector<PoliticalBody> bodies;
    std::vector<Faction> factions;
    Government government;
    PoliticalCrisis crisis;
    Revolution revolution;
    int legitimacy = 600, centralization = 0;   // thousandths; centralization -1000..1000
    int army_loyalty = 700;                     // thousandths
    int tax_permille = 1000;                    // effect on the state's taxes
    bool reforms_blocked = false;
    std::string head_title;                     // republics: "doge", "gonfaloniere di giustizia"
    int head_term = 0;                          // months, 0 = for life
    std::vector<std::string> history;           // what happened, latest last (capped)
};

// --- treaties and proposals (docs/diplomacy.md) ----------------------------------------
// ED-3.6 (docs/reports/ED_3_6_DIPLOMATIC_REPORT.md): one thing a treaty binds its parties to. Structured, never text:
// `kind` says what, the other fields only what that kind needs.
struct TreatyClause {
    // mutual_defence | no_war | dynastic_tie | embargo | duty_exemption | tariff_reduction | passage | guarantee |
    // end_hostilities | truce | and the kinds of PeaceClause applied by a peace (cede_province, independence, ...)
    std::string kind;
    std::string party, other;              // who is bound, and towards whom ("" = both parties, each to the other)
    std::vector<std::string> provinces;    // territorial clauses
    int months = 0;                        // a duration of its own, 0 = the treaty's
    std::string obligation;                // what the bound party must do or not do, in Italian
    std::string on_violation;              // what follows when it does not
};
struct Treaty {
    std::uint64_t id = 0;
    // non_aggression | royal_marriage | embargo (a promulgates it against b: docs/trade.md) | trade_exemption |
    // tariff_reduction (docs/trade_policy.md); ED-3.6: alliance (documents the relation "alliance") | military_access
    // (a grants b passage) | guarantee (a guarantees b) | peace (the peace that made a truce; until = its end)
    std::string type;
    std::string a, b;
    int since = 0, until = 0;  // serial days: in force from, term (0 = none)
    // ED-3.6: its life. GameState::treaties holds the treaties in force; an ended one goes to DiplomacyState::archive.
    int proposed = 0;                 // serial day it was proposed (= since when signed at once)
    std::string status = "active";    // active | expired | terminated | violated | annulled
    int ended = 0;                    // serial day it stopped binding
    std::string end_reason{};         // why, in Italian
    std::string cause{};              // why it was signed, in Italian
    std::string source = "game";      // game | scenario | migration (how the record came to be)
    std::uint64_t political_event = 0;
    std::vector<TreatyClause> clauses{};
};
// A proposal waiting for the player's answer (the AI decides its own at once).
struct Proposal {
    std::uint64_t id = 0;
    // alliance | peace | non_aggression | royal_marriage; ED-3.6: recognition (from asks to be recognised by to) |
    // military_access (from asks passage in to's lands) | guarantee (from offers to guarantee to)
    std::string kind;
    std::string from, to;
    int day = 0, expires = 0;
};
// ED-3.6: a recognition given, refused, withdrawn or asked, as it happened. The truth stays in StateIdentity's lists.
struct RecognitionRecord {
    std::uint64_t id = 0;
    int day = 0;
    std::string by, of;          // who decides, about whom
    std::string kind;            // recognized | refused | revoked | requested
    std::string cause, source;   // why; source: founding | judgement | player | treaty | migration
    std::uint64_t treaty = 0, political_event = 0;
};
// ED-3.6: a treaty broken. Always names an existing treaty (in force or archived) and one of its clauses.
struct TreatyViolation {
    std::uint64_t id = 0;
    std::uint64_t treaty = 0;
    std::string treaty_type, clause;   // the clause's kind
    std::string by, against;           // responsible, harmed
    int day = 0;
    std::string event;                 // what caused it, in Italian
    std::vector<std::string> consequences;
};
struct DiplomacyState {
    static constexpr std::size_t kArchiveMax = 5000, kRecordsMax = 5000;
    std::vector<Treaty> archive;                    // ended treaties, oldest first (capped: the oldest leave)
    std::vector<RecognitionRecord> recognitions;    // oldest first (capped)
    std::vector<TreatyViolation> violations;        // oldest first (capped)
    std::map<std::string, int> trust;               // "A>B": how far A trusts B's word, -100..100; absent = 0
    std::map<std::string, int> cooldowns;           // "kind:A>B": no new proposal of that kind before this serial day
    std::uint64_t next_recognition_id = 1, next_violation_id = 1;
    bool built = false;                             // the records of a game started or saved before ED-3.6 are made
};
// The diplomatic history of a pair of states, as structured records.
struct DiploRecord {
    int day = 0;
    std::string kind, a, b, text;
};

struct GameState {
    // Political layer of the world: nations, holders and controllers of the
    // provinces, relations. The only owner of these facts during a campaign.
    world::Campaign campaign;
    std::string scenario;  // data/campaigns/<id>
    std::string player;    // tag of the state played, "" = observer
    std::uint64_t seed = 0;
    int start_day = 0, end_day = 0, today = 0;
    std::uint64_t next_event_id = 1;
    std::set<ScheduledEvent, EventOrder> schedule;  // pending events, in execution order
    std::set<std::uint64_t> cancelled;               // ids cancelled before running
    std::set<std::string> fired_keys;                // keys of keyed events that ran
    Changes changes;                                 // since the start of the current advance
    std::vector<LogEntry> log;
    std::uint64_t days_run = 0, months_run = 0, years_run = 0;
    // Economy: by province id and by nation tag (empty until install_economy).
    std::map<std::string, ProvinceEconomy> provinces;
    std::map<std::string, CountryEconomy> countries;
    // National currencies by id (empty until install_currencies; docs/currency.md).
    std::map<std::string, Currency> currencies;
    // Goods by province and regional markets (empty until install_goods; docs/goods.md).
    std::map<std::string, ProvinceGoods> province_goods;
    std::map<std::string, Market> markets;
    // Trade network (empty until install_goods with trade rules; docs/trade.md).
    std::map<std::string, TradeLink> trade_links;
    std::map<std::uint32_t, std::string> naval_blockades;  // sea zone -> the state blockading it
    std::vector<TradeFlow> trade_flows;                     // last month, not saved
    // Merchants, loans between parties and supply contracts (empty until install_merchants).
    std::map<std::uint64_t, Merchant> merchants;
    std::uint64_t next_merchant_id = 1;
    std::map<std::uint64_t, FinanceLoan> finance_loans;
    std::uint64_t next_finance_loan_id = 1;
    std::map<std::uint64_t, SupplyContract> contracts;
    std::uint64_t next_contract_id = 1;
    // Trade policy: duties by state, concessions (empty until set; docs/trade_policy.md).
    std::map<std::string, TradePolicy> trade_policies;
    std::map<std::uint64_t, Concession> concessions;
    std::uint64_t next_concession_id = 1;
    // Economic crises and what they watch (empty until install_crises).
    std::map<std::uint64_t, Crisis> crises;
    std::uint64_t next_crisis_id = 1;
    std::map<std::string, CrisisWatch> crisis_watch;
    // Armies by id (ordered: every system visits them in the same order).
    std::map<std::uint64_t, Army> armies;
    std::uint64_t next_army_id = 1;
    std::uint64_t next_regiment_id = 1;
    std::map<std::uint64_t, Recruitment> recruitments;
    std::uint64_t next_recruitment_id = 1;
    std::map<std::uint64_t, Commander> commanders;
    std::uint64_t next_commander_id = 1;
    // P1.1: the standing armies of the scenario were raised (raise_starting_armies), once per
    // campaign; saves from before format 17 count as raised (their armies are their own).
    bool starting_armies_raised = false;
    std::map<std::uint64_t, Battle> battles;
    std::uint64_t next_battle_id = 1;
    std::map<std::string, Occupation> occupations;  // by province
    // P1.2.1: for a province whose controller took it in play, the state that held it then (its
    // owner's tag when taken from the owner). Absent for the controls of the scenario's data. A
    // peace reads it to end the controls its war justified (docs/military.md, "Pace e occupazioni").
    std::map<std::string, std::string> taken_from;
    // P1.2.5: what the military AI decided, by kind ("capital_advised", ...), for the reports
    // (aeternum_sim --military-report). Diagnostics only: not saved, not in the checksum, read by nothing.
    std::map<std::string, std::int64_t> ai_diagnostics;
    // E4.3: men lost by each state, by cause. A record: saved, read by no rule, not in the checksum.
    struct LossLedger {
        std::int64_t battle = 0, supply = 0, cold = 0, heat = 0;
    };
    std::map<std::string, LossLedger> losses_by_cause;
    // E4.4: by state, what its armies bought and owes at the next close of the accounts, and what the last one paid, by component.
    std::map<std::string, CampaignCosts> campaign_due, campaign_paid;
    // E4.4.1: for the reports (sim/campaign_diagnostics.hpp). Null unless asked for; not saved, not in the checksum.
    std::shared_ptr<CampaignDiagnostics> campaign_diagnostics;
    std::shared_ptr<WarStats> war_stats;  // E4.5.1: likewise (sim/war_stats.hpp)
    std::shared_ptr<LogisticsStats> logistics_stats;  // E4.5.2: likewise (sim/logistics_stats.hpp)
    std::shared_ptr<DecisionTelemetry> telemetry;     // phase 1.6: likewise; it draws no random number (sim/decision_telemetry.hpp)
    // E4.5 (sim/war_state.hpp): why each war was begun, treaties at work, the armies of peace, the hurt cities, the crowns.
    std::vector<WarRecord> war_records;
    std::vector<PeaceOffer> peace_offers;
    std::uint64_t next_peace_offer_id = 1;
    std::vector<Reparation> reparations;
    std::map<std::string, Establishment> establishments;
    std::map<std::string, std::string> ceded_from;  // province -> who gave it up by treaty, last
    std::map<std::string, CityState> cities;
    std::map<std::string, CrownState> crowns;
    std::map<std::uint64_t, Prisoner> prisoners;
    std::map<std::string, Money> war_due;           // by state, at the next close of the accounts
    std::vector<CapitalFall> capital_falls;         // today's; not saved
    std::string scorch_confirming;                  // the province whose total devastation the player was asked to confirm; not saved
    // E4.5.1 (sim/succession.hpp): unions of crowns, contested thrones, rulers who outlived their reign.
    std::vector<CrownUnion> crown_unions;
    std::map<std::string, SuccessionContest> contests;
    std::map<std::uint64_t, FormerRuler> former_rulers;
    std::map<std::string, std::vector<PeaceClause>> peace_drafts;  // the player's treaty being written, by enemy; not saved
    std::shared_ptr<const struct DynastyRules> dynasty_rules;       // set when the courts are installed; not saved
    std::shared_ptr<const struct DiplomacyRules> diplomacy_rules;   // ED-3.6: set by install_treaties; not saved
    // Set when the rules are installed, for the accounts, which do not read them. Not saved.
    struct {
        int town_development = 0;  // 0: no city refits regiments
        int refit_integrity = 0;
    } war_city_config;
    // P1.2.7: the armies' supply at the last close of the month ("asked:grain", "regional:grain",
    // "market:<id>:grain", ...), for the reports. Diagnostics only: not saved, not in the checksum.
    std::map<std::string, std::int64_t> supply_diagnostics;
    // What happened in play changes what a state thinks of another: points by
    // "A>B" (A's opinion of B), fading every month (sim/diplomacy.hpp).
    std::map<std::string, int> opinion_events;
    std::vector<Truce> truces;
    std::vector<Treaty> treaties;
    std::uint64_t next_treaty_id = 1;
    std::vector<Proposal> proposals;
    std::uint64_t next_proposal_id = 1;
    std::vector<DiploRecord> diplomatic_history;
    // ED-3.6: the archive of ended treaties, recognitions, violations, trust, cooldowns (sim/treaties.hpp).
    DiplomacyState diplomacy;
    // ED-3.6: the map of the provinces, for the AI's view of continuity (territory_shape). Set by
    // install_engine_systems; null in a game without a map. Not saved, not in the checksum.
    const world::WorldMap* geography = nullptr;
    // Courts by nation tag, their characters and houses (empty until install_dynasties).
    std::map<std::string, Court> courts;
    std::map<std::uint64_t, Character> characters;
    std::map<std::string, Dynasty> dynasties;
    std::uint64_t next_character_id = 1;
    // Internal politics by tag, the political side of characters and houses
    // (empty until install_politics; docs/politics/README.md).
    std::map<std::string, Polity> polities;
    std::map<std::uint64_t, PoliticalProfile> political;
    std::map<std::string, PoliticalFamily> families;
    // Phase 3.1: the identity of every state by tag, and the structured record of political changes (empty until
    // install_statehood; sim/statehood.hpp).
    std::map<std::string, StateIdentity> identities;
    std::vector<PoliticalEvent> political_events;
    std::uint64_t next_political_event_id = 1, next_government_id = 1;
    // ED-3.2: discontent of the provinces, movements of opposition and civil wars.
    std::map<std::string, Discontent> discontent;
    std::map<std::uint64_t, RebelMovement> movements;
    std::map<std::uint64_t, CivilWar> civil_wars;
    std::uint64_t next_movement_id = 1, next_civil_war_id = 1;
    // ED-3.3: the number of the next state founded in play (its tag "N" + number); never goes back, so a tag is never reused.
    std::uint64_t next_state_number = 1;
    // ED-3.4: the heraldic identities of the states, their versions, the arms of houses and of movements (empty until
    // install_heraldry; sim/heraldry_evolution.hpp). Not in the checksum: the heraldry never changes the simulation.
    HeraldryState heraldry;
    // Changes of development and control by province id, since the start of the
    // game or since a save older than format 7 was loaded.
    std::map<std::string, ProvinceTimeline> province_history;
    // ED-3.5: the territorial chronology and the registry of claims (sim/territory.hpp). Not in the checksum.
    TerritoryState territory;
    // ED-3.7: the memory of the world (sim/chronicle.hpp), append-only. Not in the checksum, read by no rule.
    ChronicleState chronicle;
    // ED-3.8 (sim/strategy.hpp): the strategic goal of each state the AI governs. Saved (format 36), in the checksum.
    std::map<std::string, StrategicPlan> strategies;
    // ED-3.8: what each state remembers, derived from the chronicle (read up to its end when asked). Never saved.
    mutable StrategicMemory strategic_memory;
    std::shared_ptr<const StrategyRules> strategy_rules;  // set by install_strategy; not saved
    // ED-3.9: province id -> its name on the world map, for the names the simulation writes (new states, capitals).
    // Set by install_engine_systems from the map, not saved; without a map the id is turned into words.
    std::shared_ptr<const std::unordered_map<std::string, std::string>> place_names;
    // P0.3.2: the states' private economies hold the money of goods bought and sold and receive
    // the state's spending on its people (set by install_goods with the rules' private_economy).
    bool private_economy = false;
    // Diagnostics: CountryEconomy::trace is written only while this is on (not saved).
    bool trace_money = false;
    [[nodiscard]] Date date() const { return from_serial(today); }
};

// A change of `c`'s treasury, `national` in its currency, recorded under `cause` for the
// diagnostic report; nothing when tracing is off. Called next to the change itself.
inline void trace_treasury(const GameState& s, CountryEconomy& c, const char* cause, Money national) {
    if (s.trace_money && national != 0) c.trace.national[cause] += national;
}
// The same for the private account of `c`, `national` in the state's currency.
inline void trace_private(const GameState& s, CountryEconomy& c, const char* cause, Money national) {
    if (s.trace_money && national != 0) c.trace.private_national[cause] += national;
}
// A payment of the state to its own people (P0.3.2): out of the treasury into its private
// account, the same amount on both sides; without a private economy it leaves the model as
// before. Returns nothing: the caller already checked the treasury.
inline void spend_on_people(GameState& s, CountryEconomy& c, const char* cause, Money national) {
    c.treasury -= national;
    trace_treasury(s, c, cause, -national);
    if (s.private_economy) {
        c.private_money += national;
        trace_private(s, c, cause, national);
    }
}
// The same for a merchant's capital, `v` in the merchant's currency.
inline void trace_capital(const GameState& s, Merchant& m, const char* cause, Money v) {
    if (s.trace_money && v != 0) m.trace[cause] += v;
}

// ED-3.3: a state that ceased to exist keeps its tag, its identity and its history, but is no actor any more.
inline bool is_dissolved(const GameState& s, const std::string& tag) {
    const auto it = s.identities.find(tag);
    return it != s.identities.end() && it->second.dissolved != 0;
}

struct Setup {
    std::string scenario;
    std::string player;
    std::uint64_t seed = 1444;
    std::optional<Date> start;  // default: the campaign's start date
    std::optional<Date> end;    // default: 1821-12-31 (data/rules/time.json passes its own)
};

enum class Phase { Daily, Monthly, Yearly };
using Update = std::function<void(GameState&, Rng&)>;
using Handler = std::function<void(GameState&, const ScheduledEvent&)>;

class Simulation {
public:
    Simulation(world::Campaign campaign, const Setup& setup);

    [[nodiscard]] const GameState& state() const { return state_; }
    [[nodiscard]] GameState& state() { return state_; }

    // Systems run every day, on the first day of each month or of each year, in
    // the order they were added (daily, then monthly, then yearly).
    void add_system(std::string name, Phase phase, Update update);
    [[nodiscard]] std::vector<std::string> system_names() const;
    void on_event(const std::string& kind, Handler handler);
    // Returns the id of the event; a key already pending returns that event's id
    // (no duplicate), a key that already ran returns 0 (refused).
    std::uint64_t schedule(EventSpec spec);
    std::uint64_t schedule(int day, std::string kind, std::string subject, std::string text, std::string source = {});
    bool cancel(std::uint64_t id);  // false when it already ran, was cancelled or does not exist
    [[nodiscard]] EventStatus event_status(std::uint64_t id) const;
    [[nodiscard]] std::vector<ScheduledEvent> upcoming(int until_day) const;  // pending up to that day, in order

    // Moves the calendar by up to `days` whole days (never past the end date).
    // One day, in this order: the date moves; the events of that date run; the
    // daily systems; on the first of a month the monthly ones; on 1 January the
    // yearly ones. The interface reads the state only after run() returns.
    AdvanceReport run(int days);
    int advance(int days) { return run(days).days; }
    [[nodiscard]] bool finished() const { return state_.today >= state_.end_day; }

    // Fingerprint of the dynamic state: two runs with the same seed and orders
    // must give the same value (determinism tests, bug reports).
    [[nodiscard]] std::uint64_t checksum() const;

    // What step() is running now, for the message of an error that interrupts it; empty between days.
    [[nodiscard]] const std::string& running() const { return running_; }

private:
    int step();  // returns the events that ran
    struct System {
        std::string name;
        Phase phase;
        Update update;
    };
    GameState state_;
    std::vector<System> systems_;
    std::vector<std::pair<std::string, Handler>> handlers_;
    std::string running_;
};

// Rules that exist now (docs/simulation.md): "message" events are written to the
// log; "reign_end" closes a documented reign. Unknown kinds are logged as such.
void install_core_rules(Simulation& simulation);

// Events of the scenario data: the ends of the reigns documented in the
// campaign. An exact date is applied that day; a year or a month only on the
// first day after it ("1447" -> 1 January 1448), and the log says so: no day is
// invented.
struct DataEvents {
    int scheduled = 0, imprecise = 0, outside = 0;  // imprecise: scheduled at the end of their period
};
DataEvents schedule_documented_events(Simulation& simulation);

}  // namespace aeternum::sim
