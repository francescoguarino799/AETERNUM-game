#pragma once
// National currencies (docs/currency.md, Trade phase 1). Every state has its own
// currency, with a stable id that a save keeps. Treasuries and debts are held in
// it; the rules of the economy (costs, income per development, interest) stay in
// the money of account of the simulation, the "ducato di conto", and are converted
// where they meet a treasury.
//
// Convention: a currency's rate is how many millionths of a ducato di conto one
// unit of it is worth (rate_micro). Between two currencies, 1 unit of A is worth
// rate_micro(A) / rate_micro(B) units of B. Values: nominal (the number written),
// exchange value (the rate) and purchasing power (price level, constant until the
// markets of phase 2) are kept apart. Integer arithmetic only, saturated, deterministic.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

inline constexpr std::int64_t kRateOne = 1'000'000;  // rate_micro of one ducato di conto

struct CurrencyRules {
    std::string reference_name = "ducato di conto", reference_plural = "ducati di conto", reference_symbol = "d.c.";
    int reference_gold_mg = 3526;  // fine gold of the money of account (the Venetian ducat's)
    // Credibility of the issuer (0..1000): its start, what moves it, how much it moves the rate.
    int credibility_start = 700, per_stability_point = 40, debt_year_penalty = 120, debt_penalty_max = 360, bankrupt_penalty = 300, arrears_penalty = 100;
    int rate_effect_permille = 500;  // a credibility change of 100 moves the rate by 5%
    int history = 24;                // yearly rates kept per currency
    // Price level (purchasing power): every year a third of the way towards
    // 1000 x intrinsic / rate, so domestic prices rise as the currency loses value.
    bool price_level_follows_rate = true;
    int price_level_min = 250, price_level_max = 4000;
    struct Entry {
        std::string tag, id, name, plural, symbol, unit, standard, metal, valuation, notes;
        int fine_mg = 0;
        std::vector<std::string> sources;
    };
    std::vector<Entry> catalog;
    // Documented gold:silver ratios (prepared, none in the data yet: docs/currency.md).
    // A silver currency takes its rate from its metal only when one covers the start
    // year and lists its state; otherwise it stays conventional.
    struct MetalRatio {
        int silver_per_gold_milli = 0;  // grams of silver worth one gram of gold, thousandths
        int from_year = 0, to_year = 0;
        std::vector<std::string> area;  // state tags the ratio applies to
        std::string context, source, licence;
    };
    std::vector<MetalRatio> metal_ratios;
    [[nodiscard]] const MetalRatio* ratio_for(const std::string& tag, int year) const;
    std::string fallback_name = "moneta di conto di {nation}", fallback_plural = "monete di conto di {nation}";
    [[nodiscard]] const Entry* entry(const std::string& tag) const;
};
// data/rules/currencies.json
[[nodiscard]] std::optional<CurrencyRules> load_currency_rules(const std::filesystem::path& path, geo::IssueLog& log);

// Builds the currencies the state lacks (new games, saves before format 10): every
// treasury, loan and payment held in ducati di conto until then is converted into
// its state's currency at the starting rate, once. Adds the yearly update of rates.
void install_currencies(Simulation& simulation, const CurrencyRules& rules);
void build_currencies(GameState& state, const CurrencyRules& rules);
// The yearly update: each issuer's credibility from what the economy knows
// (stability, debt against income, bankruptcy, arrears), and the rate from it.
void update_currencies(GameState& state, const CurrencyRules& rules);

[[nodiscard]] const Currency* currency_of(const GameState& state, const std::string& tag);

// a * b / c rounded to nearest (halves away from zero), saturated to the range of Money.
[[nodiscard]] Money muldiv(Money a, std::int64_t b, std::int64_t c);
// Between the money of account and a state's currency (identity without currencies).
[[nodiscard]] Money to_national(const GameState& state, const std::string& tag, Money account);
[[nodiscard]] Money to_account(const GameState& state, const std::string& tag, Money national);

// A sum and its currency: different currencies never add up by mistake.
struct Amount {
    Money value = 0;
    std::string currency;  // currency id; "" = ducati di conto
};
[[nodiscard]] std::optional<Amount> add(const Amount& a, const Amount& b);
// Converts through the money of account; unknown currency: nothing.
[[nodiscard]] std::optional<Amount> convert(const GameState& state, const Amount& a, const std::string& to);
// 1 unit of `from` in units of `to`, in millionths (rounded).
[[nodiscard]] std::optional<std::int64_t> exchange_micro(const GameState& state, const std::string& from, const std::string& to);
// "1.234,5 duc." / "1.234,5 d.c."
[[nodiscard]] std::string format_amount(const GameState& state, const Amount& a);
// A state's treasury with its currency.
[[nodiscard]] Amount treasury_of(const GameState& state, const std::string& tag);
// A sum in the currency of `tag`, with its symbol.
[[nodiscard]] std::string format_national(const GameState& state, const std::string& tag, Money national);
// The treasury of `tag` in ducati di conto, for comparisons with the rules and between states.
[[nodiscard]] Money treasury_account(const GameState& state, const std::string& tag);

}  // namespace aeternum::sim
