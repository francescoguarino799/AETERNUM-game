#include "sim/merchants.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <numeric>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/policy.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

__extension__ typedef __int128 Wide;

Money milli(double v) { return scaled_rule_value(v, 1000.0); }
int permille(double v) { return scaled_rule_int(v, 1000.0); }

MerchantResults& operator+=(MerchantResults& a, const MerchantResults& b) {
    a.bought += b.bought;
    a.sold += b.sold;
    a.transport += b.transport;
    a.interest_paid += b.interest_paid;
    a.interest_received += b.interest_received;
    a.dividends += b.dividends;
    a.moved += b.moved;
    a.operations += b.operations;
    a.unfunded += b.unfunded;
    a.duties += b.duties;
    return a;
}

int add_months(int day, int months) {
    const Date d = from_serial(day);
    const int m = d.month - 1 + months;
    return to_serial(Date{d.year + m / 12, m % 12 + 1, std::min(d.day, 28)});
}

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

// A party: a state's economy or a merchant, with its currency.
struct Party {
    CountryEconomy* state = nullptr;
    Merchant* merchant = nullptr;
    std::string tag;  // the state, or the merchant's nationality
    [[nodiscard]] bool valid() const { return state || merchant; }
    [[nodiscard]] const std::string& currency() const { return state ? state->currency : merchant->currency; }
    [[nodiscard]] Money cash() const { return state ? state->treasury : merchant->capital; }
    void add(const GameState& s, const char* cause, Money v) const {
        (state ? state->treasury : merchant->capital) += v;
        if (state) trace_treasury(s, *state, cause, v);
        else trace_capital(s, *merchant, cause, v);
    }
};

Party resolve(GameState& s, const std::string& party) {
    Party p;
    if (party.rfind("state:", 0) == 0) {
        p.tag = party.substr(6);
        if (const auto c = s.countries.find(p.tag); c != s.countries.end()) p.state = &c->second;
    } else if (party.rfind("merchant:", 0) == 0) {
        const auto it = s.merchants.find(std::stoull(party.substr(9)));
        if (it != s.merchants.end()) {
            p.merchant = &it->second;
            p.tag = it->second.state;
        }
    }
    return p;
}

Money in_account(const GameState& s, const std::string& currency, Money v) {
    const auto r = convert(s, {v, currency}, "");
    return r ? r->value : 0;
}
Money in_currency(const GameState& s, const std::string& currency, Money account) {
    const auto r = convert(s, {account, ""}, currency);
    return r ? r->value : 0;
}

// The yearly rate an actor pays on its debt: the highest of its active loans.
int borrowing_rate(const GameState& s, std::uint64_t id) {
    const std::string me = party_merchant(id);
    int rate = 0;
    for (const auto& [lid, l] : s.finance_loans)
        if (l.status == "active" && l.borrower == me) rate = std::max(rate, l.rate_permille);
    return rate;
}


std::size_t index_of(const GameState& s, const std::string& market) {
    std::size_t i = 0;
    for (const auto& [id, m] : s.markets) {
        if (id == market) return i;
        ++i;
    }
    return i;
}

// The markets an actor trades from and to.
std::vector<bool> reach_of(const GameState& s, const Merchant& m, const std::map<std::string, std::size_t>& index,
                           const std::vector<std::set<std::string>>& present) {
    std::vector<bool> r(s.markets.size(), false);
    if (m.kind == "house") {
        if (const auto it = index.find(m.home); it != index.end()) r[it->second] = true;
    } else if (m.kind == "guild") {
        for (const auto& [member, share] : m.members)
            if (const auto h = s.merchants.find(member); h != s.merchants.end())
                if (const auto it = index.find(h->second.home); it != index.end()) r[it->second] = true;
    } else {
        for (std::size_t i = 0; i < present.size(); ++i) r[i] = present[i].count(m.state) > 0;
    }
    return r;
}

}  // namespace

// P1.3.3: what a capital can pay, in d.c.: the most whose value in the capital's own currency is not
// more than the capital (the conversion rounds half away from zero: rounded, a capital could look a
// fraction of a thousandth richer in d.c. than it is, and spending all of it would leave it below zero).
Money spendable(const GameState& s, const std::string& currency, Money capital) {
    if (capital <= 0) return 0;
    Money cash = std::max<Money>(0, in_account(s, currency, capital));
    while (cash > 0 && in_currency(s, currency, cash) > capital) --cash;
    return cash;
}

std::optional<MerchantRules> load_merchant_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        MerchantRules r;
        const json& h = j.at("houses");
        r.house_capital_per_development = milli(h.at("capital_per_development").get<double>());
        r.house_capital_min = milli(h.at("capital_min").get<double>());
        const json& g = j.at("guilds");
        r.guild_min_houses = g.at("min_houses");
        r.guild_share_permille = permille(g.at("share_of_capital").get<double>());
        r.guild_payout_permille = permille(g.at("payout_of_yearly_profit").get<double>());
        const json& c = j.at("companies");
        r.company_capital_min = milli(c.at("capital_min").get<double>());
        r.companies_per_state = c.at("per_state");
        r.company_dividend_permille = permille(c.at("dividend_of_yearly_profit").get<double>());
        r.ai_company_treasury_months = c.at("ai_treasury_months");
        r.ai_company_share_permille = permille(c.at("ai_share_of_treasury").get<double>());
        r.max_operations = j.at("trade").at("max_operations");
        const json& l = j.at("loans");
        r.loan_rate_permille = permille(l.at("rate_yearly").get<double>());
        r.loan_months = l.at("months");
        r.loan_default_after = l.at("default_after_missed");
        r.credit_ban_months = l.at("credit_ban_months");
        r.leverage_permille = permille(l.at("max_debt_of_capital").get<double>());
        r.lend_share_permille = permille(l.at("lend_share_of_cash").get<double>());
        r.idle_use_permille = permille(l.at("idle_below_use").get<double>());
        const json& k = j.at("contracts");
        r.contract_margin_permille = permille(k.at("margin").get<double>());
        r.contract_months_max = k.at("months_max");
        r.contract_default_after = k.at("default_after_short");
        if (r.loan_months <= 0 || r.loan_default_after <= 0 || r.contract_default_after <= 0 || r.contract_months_max <= 0 || r.max_operations <= 0)
            throw std::runtime_error("mesi e limiti devono essere positivi");
        if (r.loan_rate_permille < 0 || r.guild_share_permille < 0 || r.guild_share_permille > 1000) throw std::runtime_error("tassi o quote non validi");
        return r;
    } catch (const std::exception& e) {
        log.error("merchants.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

std::string party_state(const std::string& tag) { return "state:" + tag; }
std::string party_merchant(std::uint64_t id) { return "merchant:" + std::to_string(id); }

std::string party_name(const GameState& s, const std::string& party) {
    if (party.rfind("state:", 0) == 0) return name_of(s, party.substr(6));
    if (party.rfind("merchant:", 0) == 0)
        if (const auto it = s.merchants.find(std::stoull(party.substr(9))); it != s.merchants.end()) return it->second.name;
    return party;
}

Money cash_of(const GameState& s, const std::string& party) {
    Party p = resolve(const_cast<GameState&>(s), party);  // read only
    return p.valid() ? in_account(s, p.currency(), p.cash()) : 0;
}

Money debt_of(const GameState& s, const std::string& party) {
    Money d = 0;
    for (const auto& [id, l] : s.finance_loans)
        if (l.status == "active" && l.borrower == party) d += in_account(s, l.currency, l.outstanding + l.arrears_interest);
    return d;
}

void build_merchants(GameState& s, const MerchantRules& r) {
    if (!s.merchants.empty()) return;
    // A house in every market with a state: the merchants of the market, of the state that holds most of it.
    std::map<std::string, std::vector<std::uint64_t>> by_state;
    for (const auto& [mid, m] : s.markets) {
        const std::string owner = market_owner(s, m);
        const auto c = s.countries.find(owner);
        if (owner.empty() || c == s.countries.end()) continue;
        int dev = 0;
        for (const std::string& p : m.provinces)
            if (const auto pe = s.provinces.find(p); pe != s.provinces.end()) dev += pe->second.development;
        Merchant h;
        h.id = s.next_merchant_id++;
        h.kind = "house";
        h.state = owner;
        h.home = mid;
        h.currency = c->second.currency;
        h.name = "mercanti del " + m.name;
        h.capital = in_currency(s, h.currency, std::max(r.house_capital_min, r.house_capital_per_development * dev));
        h.founded = s.today;
        by_state[owner].push_back(h.id);
        s.merchants[h.id] = std::move(h);
    }
    // A guild where a state has enough houses: each pays in a share of its capital.
    for (const auto& [tag, houses] : by_state) {
        if (static_cast<int>(houses.size()) < r.guild_min_houses) continue;
        Merchant g;
        g.id = s.next_merchant_id++;
        g.kind = "guild";
        g.state = tag;
        g.home = s.merchants.at(houses.front()).home;
        g.currency = s.countries.at(tag).currency;
        g.name = "gilda dei mercanti di " + name_of(s, tag);
        g.founded = s.today;
        for (const std::uint64_t id : houses) {
            Merchant& h = s.merchants.at(id);
            const Money share = h.capital * r.guild_share_permille / 1000;
            h.capital -= share;
            g.capital += share;  // same state, same currency
            g.members.push_back({id, in_account(s, h.currency, share)});
        }
        s.merchants[g.id] = std::move(g);
    }
}

TradeTotals merchant_trade(GameState& s, const GoodsRules& goods, const MerchantRules& r, const TradeRoutes& routes, TradeBook& book, const PolicyRules* policy) {
    const std::size_t n = s.markets.size(), gn = goods.catalog.size();
    TradeTotals totals;
    totals.imported.assign(n, std::vector<Quantity>(gn, 0));
    totals.exported.assign(n, std::vector<Quantity>(gn, 0));
    s.trade_flows.clear();
    for (auto& [id, m] : s.merchants) m.month = {};
    if (routes.markets() != n || book.offers.size() != n) return totals;
    TradeOpportunities o = trade_opportunities(s, goods, routes, book);

    std::map<std::string, std::size_t> index;
    std::vector<const Market*> markets;
    for (const auto& [id, m] : s.markets) {
        index[id] = markets.size();
        markets.push_back(&m);
    }
    std::vector<std::set<std::string>> present(n);  // states holding a province in each market
    for (std::size_t i = 0; i < n; ++i)
        for (const std::string& p : markets[i]->provinces)
            if (const world::ProvinceState* ps = s.campaign.state(p); ps && !ps->owner.empty()) present[i].insert(ps->owner);

    // The actors, by id, with the cash they may use this month (their instalments kept back).
    struct Actor {
        Merchant* m = nullptr;
        std::vector<bool> reach;
        Money cash = 0;  // d.c.
        int rate = 0;
    };
    std::vector<Actor> actors;
    for (auto& [id, m] : s.merchants) {
        if (m.status != "active") continue;
        Actor a;
        a.m = &m;
        a.reach = reach_of(s, m, index, present);
        // All its cash: a free trade buys and sells within the month and never loses (see operate),
        // so the instalments, paid after, find at least what there was (phase 6: keeping them back
        // froze an indebted actor into default).
        a.cash = spendable(s, m.currency, m.capital);
        a.rate = borrowing_rate(s, id);
        actors.push_back(std::move(a));
    }
    std::map<CountryEconomy*, Money> net;  // states (their private economies when there are), d.c.
    std::map<CountryEconomy*, Money> sold_value;  // d.c.: what each one's provinces sold to the actors (market dues)
    std::vector<Money> delta(actors.size(), 0);  // actors, d.c.
    std::map<std::uint64_t, Money> contract_due;  // buyers' payments, in the contract's currency, by contract
    std::map<CountryEconomy*, std::pair<Money, Money>> duties;  // states: duties collected and their base, d.c.
    std::int64_t unpaid_operations = 0, losing_operations = 0;  // P1.3.3 diagnostics: operations not made, by reason

    // One operation of an actor: buy up to `limit` of a candidate's good in the exporting
    // market, carry it, sell it to the importing provinces (only the buyer's for a contract).
    // Returns the quantity moved.
    const auto operate = [&](std::size_t ai, const TradeCandidate& c, Quantity limit, SupplyContract* contract, Money* paid_out) -> Quantity {
        Actor& a = actors[ai];
        auto& out = book.offers[c.from][c.good];
        auto& in = book.wants[c.to][c.good];
        const std::string& nation = a.m->state;
        std::vector<Quantity> offers, wants;
        std::vector<const std::string*> out_states, in_states;
        for (const TradeLot& lot : out) {
            // An actor does not trade with a state its own embargoes (or is embargoed by).
            const bool barred = lot.tag && book.forbidden.count({nation, *lot.tag});
            offers.push_back(barred ? 0 : lot.quantity);
            out_states.push_back(lot.tag);
        }
        for (const TradeLot& lot : in) {
            const bool barred = lot.tag && book.forbidden.count({nation, *lot.tag});
            const bool other = contract && (!lot.tag || *lot.tag != contract->buyer);
            wants.push_back(barred || other ? 0 : lot.quantity);
            in_states.push_back(lot.tag);
        }
        const std::string& good_id = goods.catalog[c.good].id;
        const std::string& from_id = markets[c.from]->id;
        const std::string& to_id = markets[c.to]->id;
        // Concessions (phase 5): with the grantor's provinces in its market, only the beneficiary trades the good.
        if (!s.concessions.empty()) {
            for (std::size_t j = 0; j < out.size(); ++j)
                if (out[j].tag)
                    if (const Concession* k = concession_for(s, from_id, good_id, *out[j].tag); k && k->beneficiary != a.m->id) offers[j] = 0;
            for (std::size_t j = 0; j < in.size(); ++j)
                if (in[j].tag)
                    if (const Concession* k = concession_for(s, to_id, good_id, *in[j].tag); k && k->beneficiary != a.m->id) wants[j] = 0;
        }
        const std::int64_t unit = o.value[c.from][c.good] + c.transport;  // what a unit costs the actor, landed
        // Duties (phase 5): the rates of a crossing for this actor, after treaties and its concessions;
        // a contract's goods enter free of the duty of the state that ordered them.
        const auto rates = [&](const std::string& exporter, const std::string& importer) {
            DutyRates d = policy ? duty_rates(s, *policy, exporter, importer, good_id) : DutyRates{};
            if (const Concession* k = concession_for(s, from_id, good_id, exporter); k && k->beneficiary == a.m->id) d.export_permille = 0;
            if (const Concession* k = concession_for(s, to_id, good_id, importer); k && k->beneficiary == a.m->id) d.import_permille = 0;
            if (contract && importer == contract->buyer) d.import_permille = 0;
            return d;
        };
        TradePairs forbidden = book.forbidden;
        bool levied = false;
        int most_export = 0, most_import = 0;
        if (policy) {
            std::set<std::string> sellers, buyers;
            for (std::size_t j = 0; j < out.size(); ++j)
                if (offers[j] > 0 && out[j].tag) sellers.insert(*out[j].tag);
            for (std::size_t j = 0; j < in.size(); ++j)
                if (wants[j] > 0 && in[j].tag) buyers.insert(*in[j].tag);
            for (const std::string& se : sellers)
                for (const std::string& bu : buyers) {
                    if (se == bu) continue;
                    const DutyRates d = rates(se, bu);
                    if (d.export_permille == 0 && d.import_permille == 0) continue;
                    levied = true;
                    most_export = std::max(most_export, d.export_permille);
                    most_import = std::max(most_import, d.import_permille);
                    // Free trade only where the margin pays the duties; a contract delivers anyway.
                    const std::int64_t duty = o.value[c.from][c.good] * d.export_permille / 1000 + unit * d.import_permille / 1000;
                    if (!contract && o.value[c.to][c.good] - unit - duty <= 0) forbidden.insert({se, bu});
                }
        }
        // Cash: everything is paid before the sale, duties too; a thousandth spare for each rounding up.
        const std::int64_t unit_cost = unit + o.value[c.from][c.good] * most_export / 1000 + unit * most_import / 1000;
        const Money spare = static_cast<Money>(out.size()) * 3 + 2;
        const Quantity affordable =
            a.cash > spare ? static_cast<Quantity>(static_cast<Wide>(a.cash - spare) * kRateOne / std::max<std::int64_t>(1, unit_cost)) : 0;
        limit = std::min(limit, affordable);
        if (limit <= 0) return 0;
        // A free trade must earn more than the roundings up can take: a thousandth for each lot
        // paid, one for the carriage, two more a lot with duties; otherwise tiny lots would be
        // bought at a loss. A contract delivers anyway.
        Money rounding = 1;
        for (const Quantity x : offers) rounding += x > 0 ? (levied ? 3 : 1) : 0;
        if (!contract && value_of(limit, o.value[c.to][c.good] - unit_cost) <= rounding) return 0;
        // Duties are owed by pair of states: with any, every deal is of one buyer state.
        // P1.3.3 (docs/merchants.md, "Cassa e arrotondamenti"): the deals are priced before anything
        // is paid. Every lot of every deal rounds its purchase and its duties up to a thousandth, and
        // with duties there is a deal per buyer state, so the roundings can pass the spare above
        // (one ducat-thousandth a lot, counted once): an actor then paid more than its cash, and a
        // free trade of a few thousandths of a unit could cost more than it sold (1472, Hordaland:
        // salt for 116 bought, carried and taxed for 228, the capital at -0.035). Now an operation
        // is made only if the actor can pay all of it with its cash and, for a free trade, sells for
        // more than it pays; otherwise its quantity is cut to what the cash pays (at most three
        // times) or it is not made. Nothing is bought, moved or taxed before that: all or nothing.
        struct LotLevy {
            CountryEconomy* owner;
            Money value, base;
        };
        struct Priced {
            std::vector<Deal> deals;
            std::vector<Money> purchase, carriage, levy;  // per deal
            std::vector<std::vector<Money>> paid;         // per deal, per offering lot
            std::vector<std::vector<Money>> carried;      // per deal, per offering lot
            std::vector<std::vector<LotLevy>> duties;     // per deal
            std::vector<std::vector<Money>> received;     // per deal, per wanting lot (account, or the contract's currency)
            Money costs = 0, sales = 0;                   // d.c.
        };
        const auto price = [&](Quantity amount) {
            Priced p;
            p.deals = allocate_deals(amount, offers, out_states, wants, in_states, forbidden, levied);
            for (const Deal& d : p.deals) {
                Quantity q = 0;
                for (const Quantity x : d.got) q += x;
                std::vector<Money> paid(out.size(), 0), received(in.size(), 0);
                std::vector<LotLevy> lot_duties;
                Money purchase = 0, levy = 0, carriage = 0;
                std::vector<Money> carried(out.size(), 0);
                if (q > 0) {
                    for (std::size_t j = 0; j < out.size(); ++j)
                        if (d.sold[j] != 0) purchase += paid[j] = cost_of(d.sold[j], o.value[c.from][c.good]);
                    carriage = cost_of(q, c.transport);
                    carried = share_by_largest_remainder(carriage, d.sold);
                    if (levied) {
                        const TradeLot* buyer = nullptr;
                        for (std::size_t j = 0; j < in.size() && !buyer; ++j)
                            if (d.got[j] > 0) buyer = &in[j];
                        for (std::size_t j = 0; buyer && buyer->tag && j < out.size(); ++j) {
                            if (d.sold[j] == 0 || !out[j].tag || *out[j].tag == *buyer->tag) continue;
                            const DutyRates dr = rates(*out[j].tag, *buyer->tag);
                            if (dr.export_permille > 0) {
                                const Money v = cost_of(d.sold[j], o.value[c.from][c.good] * dr.export_permille / 1000);
                                lot_duties.push_back({out[j].owner, v, value_of(d.sold[j], o.value[c.from][c.good])});
                                levy += v;
                            }
                            if (dr.import_permille > 0) {
                                const Money v = cost_of(d.sold[j], unit * dr.import_permille / 1000);
                                lot_duties.push_back({buyer->owner, v, value_of(d.sold[j], unit)});
                                levy += v;
                            }
                        }
                    }
                    for (std::size_t j = 0; j < in.size(); ++j) {
                        if (d.got[j] == 0) continue;
                        received[j] = contract ? cost_of(d.got[j], contract->price_micro) : cost_of(d.got[j], o.value[c.to][c.good]);
                        p.sales += contract ? in_account(s, contract->currency, received[j]) : received[j];
                    }
                }
                p.costs += purchase + carriage + levy;
                p.purchase.push_back(purchase);
                p.carriage.push_back(carriage);
                p.levy.push_back(levy);
                p.paid.push_back(std::move(paid));
                p.carried.push_back(std::move(carried));
                p.duties.push_back(std::move(lot_duties));
                p.received.push_back(std::move(received));
            }
            return p;
        };
        Priced p = price(limit);
        for (int tries = 0; tries < 3 && p.costs > a.cash && limit > 0; ++tries) {
            limit = static_cast<Quantity>(static_cast<Wide>(limit) * std::max<Money>(0, a.cash - spare) / std::max<Money>(1, p.costs));
            if (limit > 0) p = price(limit);
        }
        if (limit <= 0 || p.costs > a.cash) {
            ++unpaid_operations;  // diagnostics: what the cash could not pay
            return 0;
        }
        if (!contract && p.sales <= p.costs) {
            ++losing_operations;  // diagnostics: a free trade the roundings would have made a loss
            return 0;
        }
        Quantity moved = 0;
        Money sales = 0;
        for (std::size_t k = 0; k < p.deals.size(); ++k) {
            const Deal& d = p.deals[k];
            Quantity q = 0;
            for (const Quantity x : d.got) q += x;
            if (q <= 0) continue;
            // The actor pays the sellers their price and the carriage (their carriers).
            for (std::size_t j = 0; j < out.size(); ++j) {
                if (d.sold[j] == 0) continue;
                net[out[j].owner] += p.paid[k][j];
                sold_value[out[j].owner] += p.paid[k][j];
                out[j].quantity -= d.sold[j];
                out[j].flow->stock -= d.sold[j];
                out[j].flow->exported += d.sold[j];
            }
            for (std::size_t j = 0; j < out.size(); ++j) net[out[j].owner] += p.carried[k][j];
            // Duties at the border: export to the seller's state on the value at departure,
            // import to the buyer's state on the landed value; paid by the actor.
            for (const LotLevy& l : p.duties[k]) {
                duties[l.owner].first += l.value;
                duties[l.owner].second += l.base;
            }
            a.cash -= p.levy[k];
            delta[ai] -= p.levy[k];
            a.m->month.duties += p.levy[k];
            // The buyers pay the actor: the market's price, or the contract's.
            for (std::size_t j = 0; j < in.size(); ++j) {
                if (d.got[j] == 0) continue;
                in[j].quantity -= d.got[j];
                in[j].flow->imported += d.got[j];
                in[j].flow->consumed += d.got[j];
                in[j].flow->unmet -= d.got[j];
                if (contract) {
                    contract_due[contract->id] += p.received[k][j];  // in the contract's currency
                    sales += in_account(s, contract->currency, p.received[k][j]);
                } else {
                    net[in[j].owner] -= p.received[k][j];
                    sales += p.received[k][j];
                }
            }
            a.cash -= p.purchase[k] + p.carriage[k];
            delta[ai] -= p.purchase[k] + p.carriage[k];
            a.m->month.bought += p.purchase[k];
            a.m->month.transport += p.carriage[k];
            moved += q;
        }
        if (moved <= 0) return 0;
        a.cash += sales;
        delta[ai] += sales;
        a.m->month.sold += sales;
        a.m->month.moved += moved;
        ++a.m->month.operations;
        o.offered[c.from][c.good] -= moved;
        o.wanted[c.to][c.good] -= moved;
        use_route(s, o, *c.route, moved, goods.catalog[c.good].tonnes_per_unit_milli);
        totals.exported[c.from][c.good] += moved;
        totals.imported[c.to][c.good] += moved;
        if (paid_out) *paid_out += sales;
        return moved;
    };
    std::map<std::uint64_t, std::size_t> actor_of;
    for (std::size_t i = 0; i < actors.size(); ++i) actor_of[actors[i].m->id] = i;

    // 1. Supply contracts, by id.
    for (auto& [cid, k] : s.contracts) {
        if (k.status != "active") continue;
        if (s.today > k.end) {
            k.status = "completed";  // its term is over
            continue;
        }
        const auto seller = actor_of.find(k.seller);
        const std::size_t from = index_of(s, k.from), to = index_of(s, k.to);
        std::size_t good = gn;
        for (std::size_t g = 0; g < gn; ++g)
            if (goods.catalog[g].id == k.good) good = g;
        const auto buyer = s.countries.find(k.buyer);
        if (seller == actor_of.end() || from >= n || to >= n || good >= gn || buyer == s.countries.end()) {
            k.status = "defaulted";
            continue;
        }
        Quantity wanted = 0;
        for (const TradeLot& lot : book.wants[to][good])
            if (lot.tag && *lot.tag == k.buyer) wanted += lot.quantity;
        const Quantity due = std::min({k.per_month, k.total - k.delivered, wanted});
        Quantity q = 0;
        if (due > 0)
            if (const Route* route = find_route(routes, from, to)) {
                TradeCandidate c{0, good, from, to, route,
                                 static_cast<std::int64_t>(static_cast<Wide>(route->cost_micro) * goods.catalog[good].tonnes_per_unit_milli / 1000)};
                // The buyer pays only for what it can: its treasury limits the delivery.
                const Money can_pay = std::max<Money>(0, buyer->second.treasury);
                const Quantity payable = static_cast<Quantity>(static_cast<Wide>(can_pay) * kRateOne / std::max<std::int64_t>(1, k.price_micro));
                const Quantity limit = std::min({due, route_room(o, c, goods.catalog[good].tonnes_per_unit_milli), payable});
                if (limit > 0) q = operate(seller->second, c, limit, &k, nullptr);
            }
        k.delivered += q;
        k.last_month = q;
        k.last_due = due;
        if (due > 0) k.shortfalls = q < due ? k.shortfalls + 1 : 0;
        if (k.delivered >= k.total) k.status = "completed";
        else if (k.shortfalls >= r.contract_default_after) k.status = "defaulted";
    }

    // 2. Free trade: each candidate shared among the actors that can take it.
    for (const TradeCandidate& c : o.candidates) {
        const Quantity possible = std::min({o.offered[c.from][c.good], o.wanted[c.to][c.good], route_room(o, c, goods.catalog[c.good].tonnes_per_unit_milli)});
        if (possible <= 0) continue;
        const std::int64_t unit = o.value[c.from][c.good] + c.transport;
        const std::int64_t margin = o.value[c.to][c.good] - unit;
        std::vector<std::size_t> takers;
        std::vector<Quantity> budget;
        for (std::size_t i = 0; i < actors.size(); ++i) {
            const Actor& a = actors[i];
            if (!(a.reach[c.from] || a.reach[c.to]) || a.m->month.operations >= r.max_operations) continue;
            // Financing: the margin must pay the interest the actor's money costs for a month.
            if (static_cast<Wide>(margin) * 12'000 < static_cast<Wide>(unit) * a.rate) continue;
            takers.push_back(i);
            budget.push_back(a.cash > 0 ? static_cast<Quantity>(static_cast<Wide>(a.cash) * kRateOne / std::max<std::int64_t>(1, unit)) : 0);
        }
        if (takers.empty()) continue;
        const Quantity funded = std::accumulate(budget.begin(), budget.end(), Quantity{0});
        if (funded < possible) {
            // What more capital would have bought: the reason to borrow (finance_month).
            const Money missing = value_of(possible - funded, unit);
            const std::vector<Quantity> parts = share_by_largest_remainder(missing, std::vector<Quantity>(takers.size(), 1));
            for (std::size_t t = 0; t < takers.size(); ++t) actors[takers[t]].m->month.unfunded += parts[t];
        }
        const Quantity q = std::min(possible, funded);
        if (q <= 0) continue;
        const std::vector<Quantity> shares = share_by_largest_remainder(q, budget);
        Quantity moved = 0;
        Money paid = 0;
        for (std::size_t t = 0; t < takers.size(); ++t)
            if (shares[t] > 0) moved += operate(takers[t], c, shares[t], nullptr, &paid);
        // What an actor could not take (lots barred to it by an embargo or a concession) goes,
        // in a second round by id, to the others that can.
        for (std::size_t t = 0; t < takers.size() && moved < q; ++t) moved += operate(takers[t], c, q - moved, nullptr, &paid);
        if (moved > 0)
            s.trade_flows.push_back({goods.catalog[c.good].id, markets[c.from]->id, markets[c.to]->id, moved, paid, value_of(moved, c.transport),
                                     static_cast<int>(c.route->links.size())});
    }

    // Settlement: each party once, converted into its currency. With private economies
    // (P0.3.2) the sellers, their carriers and the buyers are the provinces' people, and the
    // sellers' economy pays its state the market dues on what it sold.
    for (const auto& [c, v] : net) {
        if (v == 0) continue;
        const Money national = in_currency(s, c->currency, v);
        c->trade_balance += national;
        if (s.private_economy) {
            c->private_money += national;
            trace_private(s, *c, "goods_with_merchants", national);
        } else {
            c->treasury += national;
            trace_treasury(s, *c, "goods_with_merchants", national);
        }
    }
    if (s.private_economy)
        for (const auto& [c, v] : sold_value) {
            const Money dues = in_currency(s, c->currency, v * goods.private_economy.market_dues_permille / 1000);
            if (dues <= 0) continue;
            c->private_money -= dues;
            c->treasury += dues;
            trace_private(s, *c, "market_dues", -dues);
            trace_treasury(s, *c, "market_dues", dues);
        }
    for (const auto& [c, v] : duties) {
        const Money national = in_currency(s, c->currency, v.first);
        c->treasury += national;
        c->customs += national;
        c->customs_base += v.second;
        trace_treasury(s, *c, "customs", national);
    }
    for (const auto& [cid, v] : contract_due) {
        SupplyContract& k = s.contracts.at(cid);
        CountryEconomy& b = s.countries.at(k.buyer);
        const auto national = convert(s, {v, k.currency}, b.currency);
        b.treasury -= national ? national->value : v;
        b.trade_balance -= national ? national->value : v;
        trace_treasury(s, b, "supply_contracts", -(national ? national->value : v));
        k.paid += v;
    }
    for (std::size_t i = 0; i < actors.size(); ++i)
        if (delta[i] != 0) {
            const Money v = in_currency(s, actors[i].m->currency, delta[i]);
            actors[i].m->capital += v;
            trace_capital(s, *actors[i].m, "trade", v);  // sales - purchases - carriage - duties (MerchantResults)
        }
    // P1.3.3 diagnostics (not saved, not in the checksum): operations not made because the cash could
    // not pay them, or because the roundings would have made a free trade a loss.
    if (unpaid_operations > 0) s.ai_diagnostics["merchant_operations_unpaid"] += unpaid_operations;
    if (losing_operations > 0) s.ai_diagnostics["merchant_operations_at_a_loss"] += losing_operations;
    return totals;
}

void finance_month(GameState& s, const MerchantRules& r) {
    // 1. Instalments: interest on what is left, then an equal part of the principal (all of
    // it at maturity); arrears first. What cannot be paid stays due; three months short: default.
    for (auto& [id, l] : s.finance_loans) {
        if (l.status != "active") continue;
        Party borrower = resolve(s, l.borrower), lender = resolve(s, l.lender);
        if (!borrower.valid() || !lender.valid()) {
            l.status = "defaulted";
            continue;
        }
        const Money interest = muldiv(l.outstanding, l.rate_permille, 12'000);
        const Money principal = s.today >= l.maturity ? l.outstanding - l.arrears_principal
                                                      : std::min(l.outstanding - l.arrears_principal, (l.principal + l.months - 1) / std::max(1, l.months));
        const Money due = l.arrears_interest + interest + l.arrears_principal + std::max<Money>(0, principal);
        const auto available = convert(s, {std::max<Money>(0, borrower.cash()), borrower.currency()}, l.currency);
        Money pay = std::min(due, available ? available->value : 0);
        // What the borrower gives, in its currency, must not exceed what it has (conversions round).
        const auto give = [&](Money v) {
            const auto g = convert(s, {v, l.currency}, borrower.currency());
            return g ? g->value : v;
        };
        Money given = give(pay);
        for (int tries = 0; tries < 4 && pay > 0 && given > borrower.cash(); ++tries) given = give(--pay);
        if (pay <= 0 || given > borrower.cash()) pay = given = 0;
        Money left = pay;
        const Money to_arrears_interest = std::min(left, l.arrears_interest);
        left -= to_arrears_interest;
        const Money to_interest = std::min(left, interest);
        left -= to_interest;
        const Money to_principal = std::min(left, l.arrears_principal + std::max<Money>(0, principal));
        l.arrears_interest += interest - to_interest - to_arrears_interest;
        l.arrears_principal = l.arrears_principal + std::max<Money>(0, principal) - to_principal;
        l.outstanding -= to_principal;
        l.paid_interest += to_interest + to_arrears_interest;
        l.paid_principal += to_principal;
        if (pay > 0) {
            borrower.add(s, "finance_instalment_paid", -given);
            lender.add(s, "finance_instalment_received", in_currency(s, lender.currency(), in_account(s, l.currency, pay)));
        }
        const Money interest_dc = in_account(s, l.currency, to_interest + to_arrears_interest);
        if (borrower.merchant) borrower.merchant->month.interest_paid += interest_dc;
        if (lender.merchant) lender.merchant->month.interest_received += interest_dc;
        l.missed = pay < due ? l.missed + 1 : 0;
        // A borrower one month from default that traded this year is given time, once (its cash may
        // all have gone into the last instalments, so last month alone would not tell):
        // what it owes is spread again over a full term from now (nothing is forgiven).
        if (l.status == "active" && !l.restructured && l.missed == r.loan_default_after - 1 && borrower.merchant && borrower.merchant->year.sold + borrower.merchant->month.sold > 0 &&
            l.outstanding > 0) {
            l.restructured = true;
            l.principal = l.outstanding;
            l.arrears_principal = 0;
            l.months = r.loan_months * 2;  // twice the term: half the instalment
            l.maturity = add_months(s.today, r.loan_months * 2);
            l.missed = 0;
            s.log.push_back({s.today, "loan_restructured", borrower.tag, "prestito n. " + std::to_string(id) + " di " + party_name(s, l.borrower) + " ristrutturato su " +
                                                                             std::to_string(r.loan_months * 2) + " mesi"});
        }
        if (l.outstanding <= 0 && l.arrears_interest <= 0) {
            l.status = "repaid";
        } else if (l.missed >= r.loan_default_after) {
            // Default: the lender loses what is left; no new loan for the borrower for a while.
            l.status = "defaulted";
            if (borrower.merchant) borrower.merchant->credit_until = add_months(s.today, r.credit_ban_months);
            s.log.push_back({s.today, "loan_default", borrower.tag,
                             party_name(s, l.borrower) + " non paga il prestito n. " + std::to_string(id) + " di " + party_name(s, l.lender) + ": insolvenza"});
        }
    }

    // 2. The credit market: an actor that lacked capital borrows from an idle one of its state.
    std::set<std::uint64_t> lent_this_month;
    for (auto& [bid, b] : s.merchants) {
        if (b.status != "active" || b.month.unfunded <= 0) continue;
        if (b.credit_until != 0 && b.credit_until > s.today) continue;
        for (auto& [lid, l] : s.merchants) {
            if (lid == bid || l.status != "active" || l.state != b.state || lent_this_month.count(lid)) continue;
            const Money cash = in_account(s, l.currency, l.capital);
            if (cash <= 0 || l.month.bought * 1000 >= static_cast<Money>(r.idle_use_permille) * cash) continue;
            const Money room = in_account(s, b.currency, b.capital) * r.leverage_permille / 1000 - debt_of(s, party_merchant(bid));
            const Money amount_dc = std::min({b.month.unfunded, cash * r.lend_share_permille / 1000, room});
            if (amount_dc <= 0) continue;
            const Money amount = in_currency(s, l.currency, amount_dc);
            if (lend(s, r, party_merchant(lid), party_merchant(bid), amount, nullptr, false).ok) {
                lent_this_month.insert(lid);
                break;
            }
        }
    }

    // 3. In January: the dividends of the companies and the shares of the guilds.
    if (s.date().month == 1) {
        for (auto& [id, m] : s.merchants) {
            if (m.status != "active") continue;
            MerchantResults year = m.year;
            year += m.month;
            const Money profit = year.profit();
            if (profit > 0 && m.kind == "company") {
                const auto owner = s.countries.find(m.state);
                const Money dividend = std::min(in_currency(s, m.currency, profit * r.company_dividend_permille / 1000), m.capital);
                if (owner != s.countries.end() && dividend > 0) {
                    m.capital -= dividend;
                    trace_capital(s, m, "dividend_paid", -dividend);
                    const Money received = in_currency(s, owner->second.currency, in_account(s, m.currency, dividend));
                    owner->second.treasury += received;
                    trace_treasury(s, owner->second, "dividends", received);
                    m.month.dividends += in_account(s, m.currency, dividend);
                    s.log.push_back({s.today, "dividend", m.state, m.name + " paga un dividendo di " + format_amount(s, {dividend, m.currency})});
                }
            }
            if (profit > 0 && m.kind == "guild" && !m.members.empty()) {
                const Money payout = std::min(in_currency(s, m.currency, profit * r.guild_payout_permille / 1000), m.capital);
                std::vector<Money> weights;
                for (const auto& [member, share] : m.members) weights.push_back(share);
                const std::vector<Money> parts = share_by_largest_remainder(payout, weights);
                Money given = 0;
                for (std::size_t i = 0; i < m.members.size(); ++i) {
                    const auto h = s.merchants.find(m.members[i].first);
                    if (h == s.merchants.end() || parts[i] <= 0) continue;
                    const Money received = in_currency(s, h->second.currency, in_account(s, m.currency, parts[i]));
                    h->second.capital += received;
                    trace_capital(s, h->second, "guild_payout_received", received);
                    given += parts[i];
                }
                m.capital -= given;
                trace_capital(s, m, "guild_payout_paid", -given);
                m.month.dividends += in_account(s, m.currency, given);
            }
        }
    }
    // The month into the year and the totals; the year starts again in January.
    for (auto& [id, m] : s.merchants) {
        if (s.date().month == 1) m.year = {};
        m.year += m.month;
        m.total += m.month;
    }
}

ActionResult can_found_company(const GameState& s, const MerchantRules& r, const std::string& tag, Money capital) {
    const auto c = s.countries.find(tag);
    if (tag.empty() || c == s.countries.end() || provinces_held(s, tag) == 0) return {false, "lo Stato non ha province"};
    int companies = 0;
    for (const auto& [id, m] : s.merchants) companies += m.kind == "company" && m.state == tag && m.status == "active" ? 1 : 0;
    if (companies >= r.companies_per_state) return {false, "lo Stato ha già " + std::to_string(companies) + (companies == 1 ? " compagnia" : " compagnie") + ": il massimo"};
    const Money minimum = in_currency(s, c->second.currency, r.company_capital_min);
    if (capital < minimum) return {false, "servono almeno " + format_national(s, tag, minimum) + " di capitale"};
    if (c->second.treasury < capital) return {false, "il tesoro ha " + format_national(s, tag, c->second.treasury) + ", non " + format_national(s, tag, capital)};
    bool market = false;
    for (const auto& [pid, pg] : s.province_goods)
        if (const world::ProvinceState* ps = s.campaign.state(pid); ps && ps->owner == tag && !pg.market.empty()) market = true;
    if (!market) return {false, "nessun mercato dove operare"};
    return {true, {}};
}

ActionResult found_company(GameState& s, const MerchantRules& r, const std::string& tag, Money capital, std::uint64_t* id, bool record) {
    if (auto check = can_found_company(s, r, tag, capital); !check.ok) return check;
    // Its home: the market of the capital province, else the market where the state has most development.
    std::string home;
    const world::Nation* n = s.campaign.nation(tag);
    if (n && !n->capital.empty())
        if (const auto pg = s.province_goods.find(n->capital); pg != s.province_goods.end()) home = pg->second.market;
    if (home.empty()) {
        std::map<std::string, int> dev;
        for (const auto& [pid, pg] : s.province_goods)
            if (const world::ProvinceState* ps = s.campaign.state(pid); ps && ps->owner == tag)
                if (const auto pe = s.provinces.find(pid); pe != s.provinces.end()) dev[pg.market] += pe->second.development;
        int most = -1;
        for (const auto& [m, d] : dev)
            if (d > most) {
                most = d;
                home = m;
            }
    }
    CountryEconomy& c = s.countries.at(tag);
    Merchant m;
    m.id = s.next_merchant_id++;
    m.kind = "company";
    m.state = tag;
    m.home = home;
    m.currency = c.currency;
    m.capital = capital;
    trace_capital(s, m, "founded_by_state", capital);
    m.founded = s.today;
    m.name = "compagnia di " + name_of(s, tag) + " n. " + std::to_string(m.id);
    c.treasury -= capital;  // the state's money becomes the company's capital: a transfer, not a loss
    trace_treasury(s, c, "company_capital", -capital);
    if (id) *id = m.id;
    if (record) s.log.push_back({s.today, "company", tag, name_of(s, tag) + " fonda la " + m.name + " con " + format_national(s, tag, capital)});
    s.merchants[m.id] = std::move(m);
    return {true, {}};
}

ActionResult can_lend(const GameState& s, const MerchantRules& r, const std::string& lender, const std::string& borrower, Money amount) {
    GameState& w = const_cast<GameState&>(s);  // read only
    const Party from = resolve(w, lender), to = resolve(w, borrower);
    if (!from.valid()) return {false, "chi presta non esiste"};
    if (!to.merchant || to.merchant->status != "active") return {false, "si presta solo a mercanti e compagnie attivi"};
    if (lender == borrower) return {false, "nessuno presta a sé stesso"};
    if (amount <= 0) return {false, "l'importo deve essere positivo"};
    if (from.cash() < amount) return {false, "fondi insufficienti: " + format_amount(s, {from.cash(), from.currency()}) + " disponibili"};
    if (to.merchant->credit_until != 0 && to.merchant->credit_until > s.today)
        return {false, to.merchant->name + " è insolvente: nessun prestito fino al " + format_it(from_serial(to.merchant->credit_until))};
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo" && ((t.a == from.tag && t.b == to.tag) || (t.a == to.tag && t.b == from.tag))) return {false, "embargo in vigore tra i due Stati"};
    const Money capital = in_account(s, to.merchant->currency, to.merchant->capital);
    const Money room = capital * r.leverage_permille / 1000 - debt_of(s, borrower);
    if (in_account(s, from.currency(), amount) > room) return {false, "debito oltre il limite: al massimo " + format_money(std::max<Money>(0, room)) + " d.c. ancora"};
    return {true, {}};
}

ActionResult lend(GameState& s, const MerchantRules& r, const std::string& lender, const std::string& borrower, Money amount, std::uint64_t* id, bool record) {
    if (auto check = can_lend(s, r, lender, borrower, amount); !check.ok) return check;
    Party from = resolve(s, lender), to = resolve(s, borrower);
    FinanceLoan l;
    l.id = s.next_finance_loan_id++;
    l.lender = lender;
    l.borrower = borrower;
    l.currency = from.currency();
    l.principal = l.outstanding = amount;
    l.rate_permille = r.loan_rate_permille;
    l.months = r.loan_months;
    l.start = s.today;
    l.maturity = add_months(s.today, r.loan_months);
    // Paid out once: from the lender's cash into the borrower's, through the money of account.
    from.add(s, "finance_lent", -amount);
    to.add(s, "finance_borrowed", in_currency(s, to.currency(), in_account(s, l.currency, amount)));
    if (id) *id = l.id;
    if (record)
        s.log.push_back({s.today, "finance_loan", from.tag, party_name(s, lender) + " presta " + format_amount(s, {amount, l.currency}) + " a " + party_name(s, borrower)});
    s.finance_loans[l.id] = std::move(l);
    return {true, {}};
}

ActionResult can_repay(const GameState& s, std::uint64_t loan, Money amount) {
    const auto it = s.finance_loans.find(loan);
    if (it == s.finance_loans.end() || it->second.status != "active") return {false, "prestito inesistente o chiuso"};
    const FinanceLoan& l = it->second;
    if (amount <= 0) return {false, "l'importo deve essere positivo"};
    if (amount > l.outstanding) return {false, "il debito residuo è " + format_amount(s, {l.outstanding, l.currency}) + ": non si rimborsa di più"};
    const Party b = resolve(const_cast<GameState&>(s), l.borrower);
    const auto need = convert(s, {amount, l.currency}, b.valid() ? b.currency() : std::string{});
    if (!b.valid() || !need || b.cash() < need->value) return {false, "fondi insufficienti per rimborsare"};
    return {true, {}};
}

ActionResult repay(GameState& s, std::uint64_t loan, Money amount, bool record) {
    if (auto check = can_repay(s, loan, amount); !check.ok) return check;
    FinanceLoan& l = s.finance_loans.at(loan);
    Party b = resolve(s, l.borrower), lender = resolve(s, l.lender);
    b.add(s, "finance_repaid", -convert(s, {amount, l.currency}, b.currency())->value);
    if (lender.valid()) lender.add(s, "finance_repayment_received", in_currency(s, lender.currency(), in_account(s, l.currency, amount)));
    l.outstanding -= amount;
    l.paid_principal += amount;
    l.arrears_principal = std::min(l.arrears_principal, l.outstanding);
    if (l.outstanding == 0 && l.arrears_interest == 0) l.status = "repaid";
    if (record) s.log.push_back({s.today, "finance_repay", b.tag, party_name(s, l.borrower) + " rimborsa " + format_amount(s, {amount, l.currency})});
    return {true, {}};
}

namespace {

// What a state's people lack of a good in a market now (its provinces there).
Quantity people_lack(const GameState& s, const GoodsRules& goods, const std::string& tag, const std::string& market, const GoodsRules::Good& g) {
    Quantity lack = 0;
    const auto m = s.markets.find(market);
    if (m == s.markets.end()) return 0;
    for (const std::string& p : m->second.provinces) {
        const world::ProvinceState* ps = s.campaign.state(p);
        if (!ps || ps->owner != tag) continue;
        const auto pg = s.province_goods.find(p);
        if (pg == s.province_goods.end()) continue;
        const auto f = pg->second.goods.find(g.id);
        if (f == pg->second.goods.end()) continue;
        const Quantity people = demand_of(s, goods, g, p);
        lack += std::max<Quantity>(0, people - (f->second.consumed - f->second.requisitioned));
    }
    return lack;
}

struct Offer {
    std::size_t from = 0;
    std::int64_t landed = 0;  // micro-d.c. per unit
    std::uint64_t seller = 0;
};

// The cheapest origin with goods to spare and a route open to `to`, and the actor with most
// cash that trades there and may deal with the buyer.
std::optional<Offer> best_offer(const GameState& s, const GoodsRules& goods, const TradeRules& trade, const std::string& buyer, const std::string& to,
                                const GoodsRules::Good& g, const TradeRoutes* cached) {
    (void)goods;
    // The routes of the system when given; otherwise over the links as this month left them.
    TradeRoutes local;
    if (!cached) local.rebuild(s, trade);
    const TradeRoutes& routes = cached ? *cached : local;
    std::map<std::string, std::size_t> index;
    std::vector<const Market*> markets;
    for (const auto& [id, m] : s.markets) {
        index[id] = markets.size();
        markets.push_back(&m);
    }
    const auto ti = index.find(to);
    if (ti == index.end()) return std::nullopt;
    const TradePairs forbidden = embargo_pairs(s);
    std::optional<Offer> best;
    for (std::size_t e = 0; e < markets.size(); ++e) {
        const Route* route = find_route(routes, e, ti->second);
        if (!route) continue;
        const auto mg = markets[e]->goods.find(g.id);
        if (mg == markets[e]->goods.end() || mg->second.supply <= mg->second.demand) continue;  // no surplus last month
        const std::string owner = market_owner(s, *markets[e]);
        if (forbidden.count({owner, buyer})) continue;
        const std::int64_t landed = exchange_value_micro(s, markets[e]->currency, nominal_price(s, *markets[e], g.id).value) +
                                    static_cast<std::int64_t>(static_cast<Wide>(route->cost_micro) * g.tonnes_per_unit_milli / 1000);
        // The seller: active, reaching the origin or the destination, free to deal with the buyer.
        std::uint64_t seller = 0;
        Money most = 0;
        for (const auto& [id, m] : s.merchants) {
            if (m.status != "active" || forbidden.count({m.state, buyer}) || forbidden.count({m.state, owner})) continue;
            bool reach = m.home == markets[e]->id || m.home == to;
            if (m.kind != "house")
                for (const std::string& p : markets[e]->provinces)
                    if (const world::ProvinceState* ps = s.campaign.state(p); ps && ps->owner == m.state) reach = true;
            if (!reach) continue;
            const Money cash = in_account(s, m.currency, m.capital);
            if (cash > most) {
                most = cash;
                seller = id;
            }
        }
        if (seller == 0) continue;
        if (!best || landed < best->landed) best = Offer{e, landed, seller};
    }
    return best;
}

}  // namespace

ActionResult can_sign_contract(const GameState& s, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& r, const std::string& buyer, const std::string& to,
                               const std::string& good, int months, const TradeRoutes* routes) {
    const auto b = s.countries.find(buyer);
    if (buyer.empty() || b == s.countries.end()) return {false, "nessuno Stato governato"};
    const GoodsRules::Good* g = goods.good(good);
    if (!g) return {false, "merce sconosciuta"};
    if (!s.markets.count(to)) return {false, "mercato sconosciuto"};
    if (months <= 0 || months > r.contract_months_max) return {false, "durata tra 1 e " + std::to_string(r.contract_months_max) + " mesi"};
    for (const auto& [id, k] : s.contracts)
        if (k.status == "active" && k.buyer == buyer && k.to == to && k.good == good) return {false, "c'è già un contratto in corso per questa merce e questo mercato"};
    if (people_lack(s, goods, buyer, to, *g) <= 0) return {false, "nessuna carenza di " + g->name + " nelle nostre province di questo mercato"};
    const auto offer = best_offer(s, goods, trade, buyer, to, *g, routes);
    if (!offer) return {false, "nessun mercato raggiungibile con " + g->name + " in eccedenza e un mercante che possa fornirlo"};
    return {true, {}};
}

ActionResult sign_contract(GameState& s, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& r, const std::string& buyer, const std::string& to,
                           const std::string& good, int months, std::uint64_t* id, bool record, const TradeRoutes* routes) {
    if (auto check = can_sign_contract(s, goods, trade, r, buyer, to, good, months, routes); !check.ok) return check;
    const GoodsRules::Good& g = *goods.good(good);
    const Offer offer = *best_offer(s, goods, trade, buyer, to, g, routes);
    const CountryEconomy& b = s.countries.at(buyer);
    SupplyContract k;
    k.id = s.next_contract_id++;
    k.buyer = buyer;
    k.seller = offer.seller;
    k.good = good;
    k.from = std::next(s.markets.begin(), static_cast<std::ptrdiff_t>(offer.from))->first;
    k.to = to;
    k.per_month = people_lack(s, goods, buyer, to, g);
    k.total = k.per_month * months;
    // The price: the landed cost now plus the margin, fixed in the buyer's currency.
    const std::int64_t price_dc = offer.landed * (1000 + r.contract_margin_permille) / 1000;
    k.currency = b.currency;
    k.price_micro = std::max<std::int64_t>(1, in_currency(s, b.currency, price_dc));
    k.start = s.today;
    k.end = add_months(s.today, months);
    if (id) *id = k.id;
    if (record)
        s.log.push_back({s.today, "contract", buyer,
                         "contratto con " + s.merchants.at(k.seller).name + ": " + format_quantity(k.per_month) + " " + g.unit_plural + " di " + g.name + " al mese per " +
                             std::to_string(months) + " mesi"});
    s.contracts[k.id] = std::move(k);
    return {true, {}};
}

ActionResult can_cancel_contract(const GameState& s, const std::string& buyer, std::uint64_t contract) {
    const auto it = s.contracts.find(contract);
    if (it == s.contracts.end()) return {false, "contratto inesistente"};
    if (it->second.buyer != buyer) return {false, "solo l'acquirente può annullare il contratto"};
    if (it->second.status != "active") return {false, "il contratto non è più in corso"};
    return {true, {}};
}

ActionResult cancel_contract(GameState& s, const std::string& buyer, std::uint64_t contract, bool record) {
    if (auto check = can_cancel_contract(s, buyer, contract); !check.ok) return check;
    s.contracts.at(contract).status = "cancelled";
    if (record) s.log.push_back({s.today, "contract_cancelled", buyer, "contratto n. " + std::to_string(contract) + " annullato"});
    return {true, {}};
}

void merchant_ai_states(GameState& s, const GoodsRules& goods, const TradeRules& trade, const MerchantRules& r) {
    // In January: a state with a large treasury founds a company with a share of it.
    if (s.date().month == 1)
        for (const auto& [tag, c] : s.countries) {
            if (tag == s.player || provinces_held(s, tag) == 0) continue;
            const Money income = c.last_month.income();
            if (income <= 0 || treasury_account(s, tag) < income * r.ai_company_treasury_months) continue;
            const Money capital = c.treasury * r.ai_company_share_permille / 1000;
            (void)found_company(s, r, tag, capital, nullptr, false);
        }
    // Every month: a state whose people lack grain signs a supply contract, one at a time.
    const GoodsRules::Good* grain = nullptr;
    for (const auto& g : goods.catalog)
        if (g.essential) {
            grain = &g;
            break;
        }
    if (!grain) return;
    std::set<std::string> signed_now;
    TradeRoutes routes;  // once for the month, over the links as the markets left them
    routes.rebuild(s, trade);
    for (const auto& [mid, m] : s.markets) {
        std::set<std::string> states;
        for (const std::string& p : m.provinces)
            if (const world::ProvinceState* ps = s.campaign.state(p); ps && !ps->owner.empty()) states.insert(ps->owner);
        for (const std::string& tag : states) {
            if (tag == s.player || signed_now.count(tag)) continue;
            if (can_sign_contract(s, goods, trade, r, tag, mid, grain->id, 12, &routes).ok && sign_contract(s, goods, trade, r, tag, mid, grain->id, 12, nullptr, false, &routes).ok)
                signed_now.insert(tag);
        }
    }
}

void install_merchants(Simulation& simulation, const MerchantRules& rules, const GoodsRules& goods, const TradeRules& trade) {
    build_merchants(simulation.state(), rules);
    simulation.add_system("finance", Phase::Monthly, [rules, goods, trade](GameState& st, Rng&) {
        finance_month(st, rules);
        merchant_ai_states(st, goods, trade, rules);
    });
}

}  // namespace aeternum::sim
