#include "sim/currency.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

#include <nlohmann/json.hpp>

#include "sim/economy.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

constexpr Money kMax = std::numeric_limits<Money>::max(), kMin = std::numeric_limits<Money>::min();

std::string replace(std::string s, const std::string& key, const std::string& value) {
    for (std::size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + value.size())) s.replace(at, key.size(), value);
    return s;
}

// Rate from a credibility: the intrinsic value moved by the change since the start.
std::int64_t rate_of(const CurrencyRules& r, const Currency& c) {
    const std::int64_t factor = 1000 + static_cast<std::int64_t>(c.credibility - c.credibility_start) * r.rate_effect_permille / 1000;
    return std::max<std::int64_t>(1, muldiv(c.intrinsic_micro, std::max<std::int64_t>(1, factor), 1000));
}

}  // namespace

const CurrencyRules::MetalRatio* CurrencyRules::ratio_for(const std::string& tag, int year) const {
    for (const MetalRatio& m : metal_ratios)
        if (year >= m.from_year && year <= m.to_year && std::find(m.area.begin(), m.area.end(), tag) != m.area.end()) return &m;
    return nullptr;
}

const CurrencyRules::Entry* CurrencyRules::entry(const std::string& tag) const {
    for (const Entry& e : catalog)
        if (e.tag == tag) return &e;
    return nullptr;
}

std::optional<CurrencyRules> load_currency_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in);
        CurrencyRules r;
        const json& ref = j.at("reference");
        r.reference_name = ref.at("name");
        r.reference_plural = ref.at("plural");
        r.reference_symbol = ref.at("symbol");
        r.reference_gold_mg = ref.at("fine_gold_mg");
        const json& cr = j.at("credibility");
        r.credibility_start = cr.at("start");
        r.per_stability_point = cr.at("per_stability_point");
        r.debt_year_penalty = cr.at("per_year_of_income_in_debt");
        r.debt_penalty_max = cr.at("debt_penalty_max");
        r.bankrupt_penalty = cr.at("credit_suspended");
        r.arrears_penalty = cr.at("arrears");
        r.rate_effect_permille = cr.at("rate_effect_permille");
        r.history = j.value("history_years", 24);
        if (j.contains("price_level")) {
            const json& pl = j.at("price_level");
            r.price_level_follows_rate = pl.value("follows_rate", true);
            r.price_level_min = pl.value("min", 250);
            r.price_level_max = pl.value("max", 4000);
        }
        const json& fb = j.at("fallback");
        r.fallback_name = fb.at("name");
        r.fallback_plural = fb.at("plural");
        if (r.reference_gold_mg <= 0) throw std::runtime_error("reference.fine_gold_mg deve essere positivo");
        for (const json& m : j.value("metal_ratios", json::array())) {
            CurrencyRules::MetalRatio x;
            x.silver_per_gold_milli = static_cast<int>(std::llround(m.at("silver_per_gold").get<double>() * 1000.0));
            x.from_year = m.at("from_year");
            x.to_year = m.at("to_year");
            x.area = m.at("area").get<std::vector<std::string>>();
            x.context = m.value("context", "");
            x.source = m.at("source");
            x.licence = m.at("licence");
            if (x.silver_per_gold_milli <= 0 || x.to_year < x.from_year || x.source.empty())
                throw std::runtime_error("rapporto oro/argento non valido (valore, periodo o fonte)");
            r.metal_ratios.push_back(x);
        }
        for (const json& e : j.at("catalog")) {
            CurrencyRules::Entry x;
            x.tag = e.at("tag");
            x.id = e.value("id", "");
            x.name = e.at("name");
            x.plural = e.at("plural");
            x.symbol = e.at("symbol");
            x.unit = e.at("unit");
            x.standard = e.at("standard");
            x.metal = e.value("metal", "");
            x.fine_mg = e.value("fine_mg", 0);
            x.valuation = e.at("valuation");
            x.notes = e.value("notes", "");
            for (const json& s : e.at("sources")) x.sources.push_back(s.get<std::string>());
            if (x.sources.empty()) throw std::runtime_error("valuta di " + x.tag + " senza fonte");
            if (x.valuation == "metal" && ((x.metal != "gold" && x.metal != "silver") || x.fine_mg <= 0))
                throw std::runtime_error("valuta di " + x.tag + ": il cambio dal metallo richiede oro o argento con contenuto documentato");
            if (x.valuation != "metal" && x.valuation != "conventional") throw std::runtime_error("valuta di " + x.tag + ": valuation " + x.valuation);
            if (r.entry(x.tag)) throw std::runtime_error("valuta di " + x.tag + " ripetuta");
            r.catalog.push_back(x);
        }
        return r;
    } catch (const std::exception& e) {
        log.error("currency.rules", path.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

Money muldiv(Money a, std::int64_t b, std::int64_t c) {
    if (c == 0) return a >= 0 ? kMax : kMin;
    const bool negative = (a < 0) != (b < 0) ? c > 0 : c < 0;
    // Magnitudes in unsigned 64 bits: a = q*c + rem, so a*b/c = q*b + rem*b/c.
    const auto mag = [](std::int64_t v) { return v < 0 ? static_cast<std::uint64_t>(-(v + 1)) + 1 : static_cast<std::uint64_t>(v); };
    const std::uint64_t ua = mag(a), ub = mag(b), uc = mag(c);
    const std::uint64_t q = ua / uc, rem = ua % uc;
    std::uint64_t high = 0, low = 0;
    if (__builtin_mul_overflow(q, ub, &high)) return negative ? kMin : kMax;
    // rem < c: rem * b fits when b and c are below 2^32 (rates and divisors are); otherwise saturate.
    if (__builtin_mul_overflow(rem, ub, &low)) return negative ? kMin : kMax;
    const std::uint64_t frac = (low + uc / 2) / uc;  // round half away from zero
    std::uint64_t total = 0;
    if (__builtin_add_overflow(high, frac, &total) || total > static_cast<std::uint64_t>(kMax)) return negative ? kMin : kMax;
    return negative ? -static_cast<Money>(total) : static_cast<Money>(total);
}

const Currency* currency_of(const GameState& s, const std::string& tag) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end() || c->second.currency.empty()) return nullptr;
    const auto it = s.currencies.find(c->second.currency);
    return it == s.currencies.end() ? nullptr : &it->second;
}

Money to_national(const GameState& s, const std::string& tag, Money account) {
    const Currency* c = currency_of(s, tag);
    return c ? muldiv(account, kRateOne, c->rate_micro) : account;
}

Money to_account(const GameState& s, const std::string& tag, Money national) {
    const Currency* c = currency_of(s, tag);
    return c ? muldiv(national, c->rate_micro, kRateOne) : national;
}

std::optional<Amount> add(const Amount& a, const Amount& b) {
    if (a.currency != b.currency) return std::nullopt;
    Money sum = 0;
    if (__builtin_add_overflow(a.value, b.value, &sum)) return std::nullopt;
    return Amount{sum, a.currency};
}

namespace {
std::optional<std::int64_t> rate_micro_of(const GameState& s, const std::string& id) {
    if (id.empty()) return kRateOne;
    const auto it = s.currencies.find(id);
    if (it == s.currencies.end()) return std::nullopt;
    return it->second.rate_micro;
}
}  // namespace

std::optional<Amount> convert(const GameState& s, const Amount& a, const std::string& to) {
    const auto from_rate = rate_micro_of(s, a.currency), to_rate = rate_micro_of(s, to);
    if (!from_rate || !to_rate) return std::nullopt;
    if (a.currency == to) return a;
    return Amount{muldiv(a.value, *from_rate, *to_rate), to};
}

std::optional<std::int64_t> exchange_micro(const GameState& s, const std::string& from, const std::string& to) {
    const auto f = rate_micro_of(s, from), t = rate_micro_of(s, to);
    if (!f || !t) return std::nullopt;
    return muldiv(kRateOne, *f, *t);
}

std::string format_amount(const GameState& s, const Amount& a) {
    std::string symbol = "d.c.";
    if (!a.currency.empty())
        if (const auto it = s.currencies.find(a.currency); it != s.currencies.end()) symbol = it->second.symbol;
    return format_money(a.value) + " " + symbol;
}

Amount treasury_of(const GameState& s, const std::string& tag) {
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return {};
    return {c->second.treasury, c->second.currency};
}

std::string format_national(const GameState& s, const std::string& tag, Money national) {
    const auto c = s.countries.find(tag);
    return format_amount(s, {national, c == s.countries.end() ? std::string{} : c->second.currency});
}

Money treasury_account(const GameState& s, const std::string& tag) {
    const auto c = s.countries.find(tag);
    return c == s.countries.end() ? 0 : to_account(s, tag, c->second.treasury);
}

void build_currencies(GameState& s, const CurrencyRules& r) {
    if (!s.currencies.empty()) return;
    for (const world::Nation& n : s.campaign.nations) {
        Currency c;
        c.id = "cur_" + n.tag;
        c.issuer = n.tag;
        c.credibility = c.credibility_start = r.credibility_start;
        if (const CurrencyRules::Entry* e = r.entry(n.tag)) {
            if (!e->id.empty()) c.id = e->id;
            c.name = e->name;
            c.plural = e->plural;
            c.symbol = e->symbol;
            c.unit = e->unit;
            c.standard = e->standard;
            c.metal = e->metal;
            c.fine_mg = e->fine_mg;
            c.valuation = e->valuation;
            c.sources = e->sources;
            c.notes = e->notes;
            c.status = e->valuation == "metal" ? "documented" : "named";
            if (e->valuation == "metal" && e->metal == "gold") c.intrinsic_micro = muldiv(e->fine_mg, kRateOne, r.reference_gold_mg);
            if (e->valuation == "metal" && e->metal == "silver") {
                // Silver through a documented ratio for its state and year; without one, conventional.
                if (const CurrencyRules::MetalRatio* m = r.ratio_for(n.tag, s.date().year)) {
                    c.intrinsic_micro = std::max<std::int64_t>(1, muldiv(static_cast<std::int64_t>(e->fine_mg) * 1000, kRateOne,
                                                                         static_cast<std::int64_t>(m->silver_per_gold_milli) * r.reference_gold_mg));
                    c.sources.push_back(m->source);
                } else {
                    c.valuation = "conventional";
                    c.status = "named";
                    c.notes += " Nessun rapporto oro/argento documentato per il " + std::to_string(s.date().year) + ": cambio convenzionale.";
                }
            }
        } else {
            // No verified currency: a money of account of the state, said to be so, at par.
            c.name = replace(r.fallback_name, "{nation}", n.name);
            c.plural = replace(r.fallback_plural, "{nation}", n.name);
            c.symbol = n.tag;
            c.unit = "moneta di conto";
            c.standard = "unknown";
            c.valuation = "conventional";
            c.status = "fallback";
            c.notes = "Nessuna valuta storica verificata nei dati: moneta di conto del gioco, vale per convenzione un ducato di conto.";
        }
        c.rate_micro = rate_of(r, c);
        c.rate_updated = s.today;
        c.rates.push_back({s.today, c.rate_micro});
        s.currencies[c.id] = c;
    }
    // Treasuries, loans and payments were held in ducati di conto: converted once, at the starting rate.
    for (auto& [tag, ce] : s.countries) {
        const auto it = std::find_if(s.currencies.begin(), s.currencies.end(), [&](const auto& kv) { return kv.second.issuer == tag; });
        if (it == s.currencies.end()) continue;
        ce.currency.clear();  // read the old values as ducati di conto
        const std::int64_t rate = it->second.rate_micro;
        ce.treasury = muldiv(ce.treasury, kRateOne, rate);
        for (Money& l : ce.loans) l = muldiv(l, kRateOne, rate);
        for (MonthRecord& m : ce.history) m.treasury = muldiv(m.treasury, kRateOne, rate);
        ce.currency = it->first;
    }
    for (auto& [id, rec] : s.recruitments)
        if (const Currency* c = currency_of(s, rec.owner)) rec.paid = muldiv(rec.paid, kRateOne, c->rate_micro);
}

void update_currencies(GameState& s, const CurrencyRules& r) {
    for (auto& [id, c] : s.currencies) {
        const auto ce = s.countries.find(c.issuer);
        if (ce == s.countries.end()) continue;
        const CountryEconomy& e = ce->second;
        // What the economy knows of the issuer: stability, debt against a year of income,
        // a bankruptcy that closed credit, arrears in the treasury.
        int target = c.credibility_start + static_cast<int>(e.stability / 1000) * r.per_stability_point;
        const Money yearly = std::max<Money>(1, to_national(s, c.issuer, e.last_month.income()) * 12);
        target -= static_cast<int>(std::min<Money>(r.debt_penalty_max, muldiv(e.debt(), r.debt_year_penalty, yearly)));
        if (!e.credit_open(s.today)) target -= r.bankrupt_penalty;
        if (e.treasury < 0) target -= r.arrears_penalty;
        target = std::clamp(target, 0, 1000);
        c.credibility += (target - c.credibility) / 3;  // trust is lost and won over years
        c.rate_micro = rate_of(r, c);
        if (r.price_level_follows_rate) {
            const auto level = static_cast<int>(std::clamp<std::int64_t>(muldiv(1000, c.intrinsic_micro, c.rate_micro), r.price_level_min, r.price_level_max));
            c.price_level += (level - c.price_level) / 3;
        }
        c.rate_updated = s.today;
        c.rates.push_back({s.today, c.rate_micro});
        if (static_cast<int>(c.rates.size()) > r.history) c.rates.erase(c.rates.begin());
    }
}

void install_currencies(Simulation& simulation, const CurrencyRules& rules) {
    build_currencies(simulation.state(), rules);
    simulation.add_system("currencies", Phase::Yearly, [rules](GameState& st, Rng&) { update_currencies(st, rules); });
}

}  // namespace aeternum::sim
