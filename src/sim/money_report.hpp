#pragma once
// Where the states' money comes from and where it goes (aeternum_sim run --report,
// docs/audit/ECONOMY_DIAGNOSTICS.md). The report turns GameState::trace_money on and
// reads the state between days: the rules, the order of the systems and the checksum
// are the same with and without it.
//
// Every change of a treasury is traced by cause in the state's own currency, so for
// every state and every period the change of its treasury must equal the sum of its
// causes exactly ("reconciled"). Amounts are shown in ducati di conto at the rate of
// the end of the period; what moves the d.c. value of a treasury without changing it
// (the yearly rates) is shown apart as "valuation".

#include <map>
#include <string>
#include <vector>

#include "sim/simulation.hpp"

namespace aeternum::sim {

// What a traced cause does to the money of the world (P0.3.3): a transfer between the treasuries,
// the private economies and the merchants (its sum over them is 0 but for the rounding of
// conversions), money made or taken by a rule of the model, the d.c. value moved by the rates.
enum class MoneyKind { Transfer, Created, Destroyed, Valuation, Unknown };
[[nodiscard]] MoneyKind money_kind(const std::string& cause, bool private_economy);

struct MoneyReportOptions {
    int every_months = 12;                  // the length of a period
    std::vector<std::string> monthly_tags;  // states that also get a row every month
};

// One state over one period. National = the state's currency; dc = ducati di conto.
struct MoneyRow {
    std::string tag;
    int from_day = 0, to_day = 0;
    Money treasury_start_national = 0, treasury_end_national = 0;
    Money treasury_start_dc = 0, treasury_end_dc = 0;
    std::map<std::string, Money> causes_dc;  // traced changes, by cause
    Money residual_national = 0;             // change of treasury - sum of the causes: 0 when reconciled
    Money valuation_dc = 0;                  // change in d.c. not explained by the causes (rates)
    Ledger accounts_dc;                      // the monthly accounts of the period, item by item
    Money debt_end_dc = 0;                   // the bankers' loans (CountryEconomy::loans)
    Money finance_owed_dc = 0, finance_lent_dc = 0;  // loans between parties, outstanding at the end
    int months = 0, deficit_months = 0, bankruptcies = 0, provinces_end = 0, development_end = 0;
    std::map<std::string, Quantity> exported, imported;  // by good: what its provinces sent to and took from other markets
    // Its private economy (P0.3.2): the same, for the private account.
    Money private_start_national = 0, private_end_national = 0, private_start_dc = 0, private_end_dc = 0;
    std::map<std::string, Money> private_causes_dc;
    Money private_residual_national = 0, private_valuation_dc = 0;
    Money refused_dc = 0;  // purchases its people could not pay
    Money private_start_capital = 0;  // what the treasury paid in at the start (CountryEconomy::private_start), national
    // P0.3.3, treasury and private account together: what rules of the model made or took (the
    // taxes due, collected and uncollected are accounts_dc.tax, causes_dc["taxes"], accounts_dc.uncollected).
    Money created_dc = 0, destroyed_dc = 0;
};

// The whole world over one period.
struct MoneyWorldRow {
    int from_day = 0, to_day = 0;
    Money states_start_dc = 0, states_end_dc = 0;
    Money merchants_start_dc = 0, merchants_end_dc = 0;
    std::map<std::string, Money> causes_dc;  // summed over the states
    Money merchant_transport_dc = 0;         // carriage paid by the actors (leaves the economy)
    Money merchant_duties_dc = 0;            // duties paid by the actors (to states: "customs")
    int states_unreconciled = 0;
    // The actors' capital by cause (P0.3): every change traced in the actor's currency, so the
    // change of every actor's capital is the sum of its causes ("merchants_unreconciled" = 0).
    std::map<std::string, Money> merchant_causes_dc;
    Money merchant_valuation_dc = 0;          // what the rates moved in d.c.
    Money merchant_sold_dc = 0, merchant_bought_dc = 0, merchant_interest_paid_dc = 0, merchant_interest_received_dc = 0;
    int merchants_unreconciled = 0, merchants_founded = 0;
    // The private economies (P0.3.2), summed over the states.
    Money private_start_dc = 0, private_end_dc = 0, refused_dc = 0;
    std::map<std::string, Money> private_causes_dc;
    int private_unreconciled = 0, private_negative = 0;
    // P0.3.3, all the money of the world (treasuries + private economies + merchants): its change
    // = created + destroyed + the rounding of the transfers + valuation (+ any cause not classified);
    // `unexplained` is what is left, 0 when every account is reconciled.
    Money money_start_dc = 0, money_end_dc = 0, created_dc = 0, destroyed_dc = 0, transfer_rounding_dc = 0, valuation_dc = 0, unknown_dc = 0, unexplained_dc = 0;
    Money taxes_due_dc = 0, taxes_collected_dc = 0, taxes_uncollected_dc = 0;
    int states_short_of_taxes = 0;  // states whose people could not pay all their taxes in the period
};

class MoneyReport {
public:
    MoneyReport(GameState& s, MoneyReportOptions options);  // turns tracing on and takes the first picture
    void observe(const GameState& s);  // after every day: on the first of a month (after its systems) counts and closes periods
    void finish(const GameState& s);   // closes the last period, also when partial

    [[nodiscard]] const std::vector<MoneyRow>& rows() const { return rows_; }
    [[nodiscard]] const std::vector<MoneyRow>& monthly() const { return monthly_; }
    [[nodiscard]] const std::vector<MoneyWorldRow>& world() const { return world_; }
    [[nodiscard]] bool reconciled() const;
    [[nodiscard]] std::string json() const;
    [[nodiscard]] std::string markdown(const std::string& title) const;

private:
    struct Picture {
        Money treasury = 0, treasury_dc = 0;  // in its currency, and in d.c. at that day's rate
        Money private_money = 0, private_dc = 0, refused_dc = 0;
        std::map<std::string, Money> private_causes;
        std::map<std::string, Money> causes;
        Ledger accounts;
        int deficit_months = 0, bankruptcies = 0, months = 0;
        std::map<std::string, Quantity> exported, imported;
    };
    struct MerchantPicture {
        Money capital = 0, capital_dc = 0;
        std::map<std::string, Money> causes;
    };
    struct WorldPicture {
        Money merchants_dc = 0, transport_dc = 0, duties_dc = 0;
        Money sold_dc = 0, bought_dc = 0, interest_paid_dc = 0, interest_received_dc = 0;
        std::map<std::uint64_t, MerchantPicture> merchants;
    };
    [[nodiscard]] std::map<std::string, Picture> pictures(const GameState& s) const;
    [[nodiscard]] WorldPicture world_picture(const GameState& s) const;
    void close(const GameState& s, std::map<std::string, Picture>& since, int& since_day, std::vector<MoneyRow>& out, const std::vector<std::string>* only,
               bool world);

    MoneyReportOptions options_;
    std::map<std::string, int> deficit_months_;  // running counts, by tag
    std::map<std::string, std::map<std::string, Quantity>> exported_, imported_;  // running sums, by tag and good
    std::map<std::string, Picture> period_start_, month_start_;
    WorldPicture world_start_;
    int period_day_ = 0, month_day_ = 0, months_in_period_ = 0;
    std::uint64_t last_month_ = 0;
    std::vector<MoneyRow> rows_, monthly_;
    std::vector<MoneyWorldRow> world_;
};

}  // namespace aeternum::sim
