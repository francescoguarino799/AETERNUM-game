#include "sim/money_report.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"

namespace aeternum::sim {
namespace {

using Json = nlohmann::json;

Money dc(const GameState& s, const Currency* c, Money national) {
    if (!c) return national;
    const auto a = convert(s, {national, c->id}, "");
    return a ? a->value : national;
}

// Provinces and development held by every tag, in one pass over the map.
struct Holdings {
    std::map<std::string, int> provinces, development;
};
Holdings holdings(const GameState& s) {
    Holdings h;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner.empty()) continue;
        ++h.provinces[p.owner];
        if (const auto e = s.provinces.find(id); e != s.provinces.end()) h.development[p.owner] += e->second.development;
    }
    return h;
}

void add(Ledger& a, const Ledger& b, int sign) {
    a.tax += sign * b.tax;
    a.production += sign * b.production;
    a.court += sign * b.court;
    a.administration += sign * b.administration;
    a.interest += sign * b.interest;
    a.military += sign * b.military;
    a.campaign += sign * b.campaign;
    a.war += sign * b.war;
    a.reinforcement += sign * b.reinforcement;
    a.collection += sign * b.collection;
    a.upkeep += sign * b.upkeep;
    a.uncollected += sign * b.uncollected;
}

Json ledger_json(const Ledger& l) {
    return {{"tax", l.tax},           {"production", l.production}, {"court", l.court},
            {"administration", l.administration}, {"interest", l.interest}, {"military", l.military}, {"campaign", l.campaign}, {"war", l.war},
            {"reinforcement", l.reinforcement}, {"collection", l.collection}, {"upkeep", l.upkeep},
            {"uncollected", l.uncollected}};
}

}  // namespace

// What a cause does to the money of the world (P0.3.3): moves it between the treasuries, the
// private economies and the merchants, or makes or takes it from outside the model.
MoneyKind money_kind(const std::string& cause, bool private_economy) {
    static const std::set<std::string> transfers = {
        "taxes", "state_spending", "market_dues", "private_start", "goods_in_market", "goods_with_merchants", "goods_between_markets", "customs",
        "supply_contracts", "dividends", "dividend_paid", "company_capital", "founded_by_state", "guild_payout_paid", "guild_payout_received",
        "concession_fee", "concession_fee_paid", "payment_sent", "payment_received", "trade"};
    // Paid to the state's people only when there are private economies; before, they left the model.
    static const std::set<std::string> to_people = {"investment", "recruitment", "commander_hire", "recruitment_refund"};
    static const std::set<std::string> created = {"production", "loan", "forced_loan", "bankruptcy_write_off", "accounts"};
    static const std::set<std::string> destroyed = {"interest", "loan_repaid", "gift", "civil_war"};
    if (cause == "valuation") return MoneyKind::Valuation;
    if (transfers.count(cause) || cause.rfind("finance_", 0) == 0) return MoneyKind::Transfer;
    if (to_people.count(cause)) return private_economy ? MoneyKind::Transfer : (cause == "recruitment_refund" ? MoneyKind::Created : MoneyKind::Destroyed);
    if (created.count(cause)) return MoneyKind::Created;
    if (destroyed.count(cause)) return MoneyKind::Destroyed;
    return MoneyKind::Unknown;
}

namespace {

Json row_json(const MoneyRow& r) {
    return {{"tag", r.tag},
            {"from", format_iso(from_serial(r.from_day))},
            {"to", format_iso(from_serial(r.to_day))},
            {"months", r.months},
            {"treasury_start_national", r.treasury_start_national},
            {"treasury_end_national", r.treasury_end_national},
            {"treasury_start_dc", r.treasury_start_dc},
            {"treasury_end_dc", r.treasury_end_dc},
            {"causes_dc", r.causes_dc},
            {"residual_national", r.residual_national},
            {"valuation_dc", r.valuation_dc},
            {"accounts_dc", ledger_json(r.accounts_dc)},
            {"debt_end_dc", r.debt_end_dc},
            {"finance_owed_dc", r.finance_owed_dc},
            {"finance_lent_dc", r.finance_lent_dc},
            {"deficit_months", r.deficit_months},
            {"bankruptcies", r.bankruptcies},
            {"provinces_end", r.provinces_end},
            {"development_end", r.development_end},
            {"exported_units_milli", r.exported},
            {"imported_units_milli", r.imported},
            {"private_start_national", r.private_start_national},
            {"private_end_national", r.private_end_national},
            {"private_start_dc", r.private_start_dc},
            {"private_end_dc", r.private_end_dc},
            {"private_causes_dc", r.private_causes_dc},
            {"private_residual_national", r.private_residual_national},
            {"private_valuation_dc", r.private_valuation_dc},
            {"refused_dc", r.refused_dc},
            {"private_start_capital_national", r.private_start_capital},
            {"created_dc", r.created_dc},
            {"destroyed_dc", r.destroyed_dc}};
}

std::string fm(Money m) { return format_money(m); }

}  // namespace

MoneyReport::MoneyReport(GameState& s, MoneyReportOptions options) : options_(std::move(options)) {
    options_.every_months = std::max(1, options_.every_months);
    s.trace_money = true;
    period_start_ = month_start_ = pictures(s);
    world_start_ = world_picture(s);
    period_day_ = month_day_ = s.today;
    last_month_ = s.months_run;
}

std::map<std::string, MoneyReport::Picture> MoneyReport::pictures(const GameState& s) const {
    std::map<std::string, Picture> out;
    for (const auto& [tag, c] : s.countries) {
        Picture& p = out[tag];
        p.treasury = c.treasury;
        p.treasury_dc = dc(s, c.currency.empty() ? nullptr : &s.currencies.at(c.currency), c.treasury);
        p.causes = c.trace.national;
        p.accounts = c.trace.accounts;
        p.bankruptcies = c.bankruptcies;
        p.private_money = c.private_money;
        p.private_dc = dc(s, c.currency.empty() ? nullptr : &s.currencies.at(c.currency), c.private_money);
        p.private_causes = c.trace.private_national;
        p.refused_dc = c.trace.refused_dc;
        if (const auto d = deficit_months_.find(tag); d != deficit_months_.end()) p.deficit_months = d->second;
        if (const auto e = exported_.find(tag); e != exported_.end()) p.exported = e->second;
        if (const auto i = imported_.find(tag); i != imported_.end()) p.imported = i->second;
    }
    return out;
}

MoneyReport::WorldPicture MoneyReport::world_picture(const GameState& s) const {
    WorldPicture w;
    for (const auto& [id, m] : s.merchants) {
        const auto a = convert(s, {m.capital, m.currency}, "");
        const Money v = a ? a->value : m.capital;
        if (m.status == "active") w.merchants_dc += v;
        w.transport_dc += m.total.transport;  // every closed month, also the one that closed today
        w.duties_dc += m.total.duties;
        w.sold_dc += m.total.sold;
        w.bought_dc += m.total.bought;
        w.interest_paid_dc += m.total.interest_paid;
        w.interest_received_dc += m.total.interest_received;
        w.merchants[id] = {m.capital, v, m.trace};
    }
    return w;
}

void MoneyReport::observe(const GameState& s) {
    if (s.months_run == last_month_) return;
    last_month_ = s.months_run;
    // A month closed today: its accounts are in last_month for every state with land.
    const Holdings h = holdings(s);
    for (const auto& [tag, c] : s.countries)
        if (h.provinces.count(tag) && c.last_month.balance() < 0) ++deficit_months_[tag];
    // The goods each state's provinces sent to and took from other markets this month.
    for (const auto& [id, pg] : s.province_goods) {
        const auto p = s.campaign.provinces.find(id);
        if (p == s.campaign.provinces.end() || p->second.owner.empty()) continue;
        for (const auto& [good, f] : pg.goods) {
            if (f.exported) exported_[p->second.owner][good] += f.exported;
            if (f.imported) imported_[p->second.owner][good] += f.imported;
        }
    }
    ++months_in_period_;
    if (!options_.monthly_tags.empty()) {
        int day = month_day_;
        close(s, month_start_, day, monthly_, &options_.monthly_tags, false);
        month_day_ = day;
    }
    if (months_in_period_ >= options_.every_months) {
        close(s, period_start_, period_day_, rows_, nullptr, true);
        months_in_period_ = 0;
    }
}

void MoneyReport::finish(const GameState& s) {
    if (s.today > period_day_) close(s, period_start_, period_day_, rows_, nullptr, true);
    months_in_period_ = 0;
}

void MoneyReport::close(const GameState& s, std::map<std::string, Picture>& since, int& since_day, std::vector<MoneyRow>& out,
                        const std::vector<std::string>* only, bool world) {
    std::map<std::string, Picture> now = pictures(s);
    const Holdings h = holdings(s);
    // Loans between parties, outstanding, by state.
    std::map<std::string, Money> owed, lent;
    for (const auto& [id, l] : s.finance_loans) {
        if (l.status != "active") continue;
        const auto a = convert(s, {l.outstanding, l.currency}, "");
        const Money v = a ? a->value : l.outstanding;
        if (l.borrower.rfind("state:", 0) == 0) owed[l.borrower.substr(6)] += v;
        if (l.lender.rfind("state:", 0) == 0) lent[l.lender.substr(6)] += v;
    }
    MoneyWorldRow w;
    w.from_day = since_day;
    w.to_day = s.today;
    for (const auto& [tag, p] : now) {
        if (only && std::find(only->begin(), only->end(), tag) == only->end()) continue;
        const Picture& b = since[tag];
        const CountryEconomy& c = s.countries.at(tag);
        const Currency* cur = c.currency.empty() ? nullptr : &s.currencies.at(c.currency);
        MoneyRow r;
        r.tag = tag;
        r.from_day = since_day;
        r.to_day = s.today;
        r.months = 0;
        r.treasury_start_national = b.treasury;
        r.treasury_end_national = p.treasury;
        // The start in d.c. at the rate of the end too: what the rates did is the valuation below.
        r.treasury_end_dc = dc(s, cur, p.treasury);
        // The causes of a period: their change since the start, in the currency and in d.c.
        const auto changes = [&](const std::map<std::string, Money>& to, const std::map<std::string, Money>& from, std::map<std::string, Money>& out_dc, Money& sum_dc) {
            Money sum = 0;
            std::set<std::string> keys;
            for (const auto& [k, v] : to) keys.insert(k);
            for (const auto& [k, v] : from) keys.insert(k);
            for (const std::string& k : keys) {
                const auto e = to.find(k), f = from.find(k);
                const Money d = (e == to.end() ? 0 : e->second) - (f == from.end() ? 0 : f->second);
                if (d == 0) continue;
                sum += d;
                out_dc[k] = dc(s, cur, d);
                sum_dc += out_dc[k];
            }
            return sum;
        };
        Money sum_dc = 0;
        const Money sum = changes(p.causes, b.causes, r.causes_dc, sum_dc);
        r.residual_national = (p.treasury - b.treasury) - sum;
        // The private economy, the same way.
        Money private_sum_dc = 0;
        const Money private_sum = changes(p.private_causes, b.private_causes, r.private_causes_dc, private_sum_dc);
        r.private_start_national = b.private_money;
        r.private_end_national = p.private_money;
        r.private_start_dc = b.private_dc;
        r.private_end_dc = p.private_dc;
        r.private_residual_national = (p.private_money - b.private_money) - private_sum;
        r.private_valuation_dc = (r.private_end_dc - r.private_start_dc) - private_sum_dc - dc(s, cur, r.private_residual_national);
        r.refused_dc = p.refused_dc - b.refused_dc;
        r.private_start_capital = c.private_start;
        r.treasury_start_dc = b.treasury_dc;
        // What the yearly rates and the rounding of conversions moved: the d.c. value changed
        // more (or less) than the causes, all of them converted at the end rate.
        r.valuation_dc = (r.treasury_end_dc - r.treasury_start_dc) - sum_dc - dc(s, cur, r.residual_national);
        r.accounts_dc = p.accounts;
        add(r.accounts_dc, b.accounts, -1);
        r.debt_end_dc = dc(s, cur, c.debt());
        r.finance_owed_dc = owed.count(tag) ? owed.at(tag) : 0;
        r.finance_lent_dc = lent.count(tag) ? lent.at(tag) : 0;
        r.deficit_months = p.deficit_months - b.deficit_months;
        r.bankruptcies = p.bankruptcies - b.bankruptcies;
        r.provinces_end = h.provinces.count(tag) ? h.provinces.at(tag) : 0;
        r.development_end = h.development.count(tag) ? h.development.at(tag) : 0;
        for (const auto& [good, q] : p.exported)
            if (const Quantity d = q - (b.exported.count(good) ? b.exported.at(good) : 0); d) r.exported[good] = d;
        for (const auto& [good, q] : p.imported)
            if (const Quantity d = q - (b.imported.count(good) ? b.imported.at(good) : 0); d) r.imported[good] = d;
        for (const auto* m : {&r.causes_dc, &r.private_causes_dc})
            for (const auto& [k, v] : *m) {
                const MoneyKind kind = money_kind(k, s.private_economy);
                if (kind == MoneyKind::Created) r.created_dc += v;
                if (kind == MoneyKind::Destroyed) r.destroyed_dc += v;
            }
        if (world) {
            w.taxes_due_dc += r.accounts_dc.tax;
            w.taxes_uncollected_dc += r.accounts_dc.uncollected;
            w.taxes_collected_dc += r.causes_dc.count("taxes") ? r.causes_dc.at("taxes") : 0;
            w.states_short_of_taxes += r.accounts_dc.uncollected > 0 ? 1 : 0;
            w.states_start_dc += r.treasury_start_dc;
            w.states_end_dc += r.treasury_end_dc;
            if (r.valuation_dc != 0) w.causes_dc["valuation"] += r.valuation_dc;
            for (const auto& [k, v] : r.causes_dc) w.causes_dc[k] += v;
            w.states_unreconciled += r.residual_national != 0 ? 1 : 0;
            w.private_start_dc += r.private_start_dc;
            w.private_end_dc += r.private_end_dc;
            w.refused_dc += r.refused_dc;
            if (r.private_valuation_dc != 0) w.private_causes_dc["valuation"] += r.private_valuation_dc;
            for (const auto& [k, v] : r.private_causes_dc) w.private_causes_dc[k] += v;
            w.private_unreconciled += r.private_residual_national != 0 ? 1 : 0;
            w.private_negative += r.private_end_national < 0 ? 1 : 0;
        }
        out.push_back(std::move(r));
    }
    if (world) {
        const WorldPicture wp = world_picture(s);
        w.merchants_start_dc = world_start_.merchants_dc;
        w.merchants_end_dc = wp.merchants_dc;
        w.merchant_transport_dc = wp.transport_dc - world_start_.transport_dc;
        w.merchant_duties_dc = wp.duties_dc - world_start_.duties_dc;
        w.merchant_sold_dc = wp.sold_dc - world_start_.sold_dc;
        w.merchant_bought_dc = wp.bought_dc - world_start_.bought_dc;
        w.merchant_interest_paid_dc = wp.interest_paid_dc - world_start_.interest_paid_dc;
        w.merchant_interest_received_dc = wp.interest_received_dc - world_start_.interest_received_dc;
        // Every actor: change of capital = sum of its causes, in its currency.
        for (const auto& [id, m] : wp.merchants) {
            const auto b = world_start_.merchants.find(id);
            const MerchantPicture none;
            const MerchantPicture& was = b == world_start_.merchants.end() ? none : b->second;
            w.merchants_founded += b == world_start_.merchants.end() ? 1 : 0;
            const Merchant& actor = s.merchants.at(id);
            Money sum = 0, sum_dc = 0;
            std::set<std::string> keys;
            for (const auto& [k, v] : m.causes) keys.insert(k);
            for (const auto& [k, v] : was.causes) keys.insert(k);
            for (const std::string& k : keys) {
                const auto e = m.causes.find(k), f = was.causes.find(k);
                const Money d = (e == m.causes.end() ? 0 : e->second) - (f == was.causes.end() ? 0 : f->second);
                if (d == 0) continue;
                sum += d;
                const auto a = convert(s, {d, actor.currency}, "");
                const Money ddc = a ? a->value : d;
                w.merchant_causes_dc[k] += ddc;
                sum_dc += ddc;
            }
            const Money residual = (m.capital - was.capital) - sum;
            w.merchants_unreconciled += residual != 0 ? 1 : 0;
            const auto ra = convert(s, {residual, actor.currency}, "");
            w.merchant_valuation_dc += (m.capital_dc - was.capital_dc) - sum_dc - (ra ? ra->value : residual);
        }
        // All the money of the world and what changed it (P0.3.3). Every actor counts here,
        // active or not, so the identity holds whatever its status.
        Money actors_start = 0, actors_end = 0;
        for (const auto& [id, m] : world_start_.merchants) actors_start += m.capital_dc;
        for (const auto& [id, m] : wp.merchants) actors_end += m.capital_dc;
        w.money_start_dc = w.states_start_dc + w.private_start_dc + actors_start;
        w.money_end_dc = w.states_end_dc + w.private_end_dc + actors_end;
        std::map<std::string, Money> all;  // every cause, summed over the three sectors
        for (const auto* m : {&w.causes_dc, &w.private_causes_dc, &w.merchant_causes_dc})
            for (const auto& [k, v] : *m) all[k] += v;
        w.valuation_dc = w.merchant_valuation_dc;
        for (const auto& [k, v] : all) {
            switch (money_kind(k, s.private_economy)) {
                case MoneyKind::Transfer: w.transfer_rounding_dc += v; break;
                case MoneyKind::Created: w.created_dc += v; break;
                case MoneyKind::Destroyed: w.destroyed_dc += v; break;
                case MoneyKind::Valuation: w.valuation_dc += v; break;
                case MoneyKind::Unknown: w.unknown_dc += v; break;
            }
        }
        w.unexplained_dc = (w.money_end_dc - w.money_start_dc) - (w.created_dc + w.destroyed_dc + w.transfer_rounding_dc + w.valuation_dc + w.unknown_dc);
        world_start_ = wp;
        world_.push_back(std::move(w));
    }
    // The months of the rows: from the days (whole months between firsts of the month).
    const Date a = from_serial(since_day), z = from_serial(s.today);
    const int months = (z.year - a.year) * 12 + (z.month - a.month);
    for (std::size_t i = out.size(); i-- > 0 && out[i].from_day == since_day && out[i].to_day == s.today;) out[i].months = months;
    since = std::move(now);
    since_day = s.today;
}

bool MoneyReport::reconciled() const {
    for (const auto& rows : {&rows_, &monthly_})
        for (const MoneyRow& r : *rows)
            if (r.residual_national != 0 || r.private_residual_national != 0) return false;
    for (const MoneyWorldRow& w : world_)
        if (w.merchants_unreconciled != 0) return false;
    return true;
}

std::string MoneyReport::json() const {
    Json out;
    out["format"] = "aeternum-money-report-1";
    out["every_months"] = options_.every_months;
    out["reconciled"] = reconciled();
    Json periods = Json::array();
    for (const MoneyWorldRow& w : world_)
        periods.push_back({{"from", format_iso(from_serial(w.from_day))},
                           {"to", format_iso(from_serial(w.to_day))},
                           {"states_start_dc", w.states_start_dc},
                           {"states_end_dc", w.states_end_dc},
                           {"merchants_start_dc", w.merchants_start_dc},
                           {"merchants_end_dc", w.merchants_end_dc},
                           {"causes_dc", w.causes_dc},
                           {"merchant_transport_dc", w.merchant_transport_dc},
                           {"merchant_duties_dc", w.merchant_duties_dc},
                           {"states_unreconciled", w.states_unreconciled},
                           {"merchant_causes_dc", w.merchant_causes_dc},
                           {"merchant_valuation_dc", w.merchant_valuation_dc},
                           {"merchant_sold_dc", w.merchant_sold_dc},
                           {"merchant_bought_dc", w.merchant_bought_dc},
                           {"merchant_interest_paid_dc", w.merchant_interest_paid_dc},
                           {"merchant_interest_received_dc", w.merchant_interest_received_dc},
                           {"merchants_unreconciled", w.merchants_unreconciled},
                           {"merchants_founded", w.merchants_founded},
                           {"private_start_dc", w.private_start_dc},
                           {"private_end_dc", w.private_end_dc},
                           {"private_causes_dc", w.private_causes_dc},
                           {"private_unreconciled", w.private_unreconciled},
                           {"private_negative", w.private_negative},
                           {"refused_dc", w.refused_dc},
                           {"money_start_dc", w.money_start_dc},
                           {"money_end_dc", w.money_end_dc},
                           {"created_dc", w.created_dc},
                           {"destroyed_dc", w.destroyed_dc},
                           {"transfer_rounding_dc", w.transfer_rounding_dc},
                           {"valuation_dc", w.valuation_dc},
                           {"unknown_dc", w.unknown_dc},
                           {"unexplained_dc", w.unexplained_dc},
                           {"taxes_due_dc", w.taxes_due_dc},
                           {"taxes_collected_dc", w.taxes_collected_dc},
                           {"taxes_uncollected_dc", w.taxes_uncollected_dc},
                           {"states_short_of_taxes", w.states_short_of_taxes}});
    out["world"] = periods;
    Json rows = Json::array(), monthly = Json::array();
    for (const MoneyRow& r : rows_) rows.push_back(row_json(r));
    for (const MoneyRow& r : monthly_) monthly.push_back(row_json(r));
    out["states"] = rows;
    out["monthly"] = monthly;
    return out.dump(1);
}

std::string MoneyReport::markdown(const std::string& title) const {
    std::ostringstream md;
    md << "# " << title << "\n\n";
    md << "Generato da `aeternum_sim run --report` (`src/sim/money_report.*`). Importi in ducati di conto al cambio di fine periodo; "
          "«residuo» = variazione del tesoro meno la somma delle cause, nella valuta dello Stato (0 = riconciliato).\n\n";
    int bad = 0;
    Money worst = 0;
    for (const auto& rows : {&rows_, &monthly_})
        for (const MoneyRow& r : *rows) {
            bad += r.residual_national != 0 || r.private_residual_national != 0 ? 1 : 0;
            worst = std::max({worst, std::abs(r.residual_national), std::abs(r.private_residual_national)});
        }
    int bad_actors = 0;
    for (const MoneyWorldRow& w : world_) bad_actors += w.merchants_unreconciled;
    md << "**Riconciliazione:** " << (bad == 0 ? "tutte le righe riconciliate (residuo 0)" : std::to_string(bad) + " righe non riconciliate, residuo massimo " + fm(worst))
       << "; mercanti: " << (bad_actors == 0 ? "ogni capitale riconciliato con le sue cause" : std::to_string(bad_actors) + " capitali non riconciliati") << ".\n\n";

    // The causes that appear anywhere, in a stable order.
    std::set<std::string> causes;
    for (const MoneyWorldRow& w : world_)
        for (const auto& [k, v] : w.causes_dc) causes.insert(k);
    md << "## Mondo, per periodo\n\n| Periodo | Tesori inizio | Tesori fine | Mercanti inizio | Mercanti fine | Trasporto pagato dai mercanti |";
    for (const std::string& k : causes) md << " " << k << " |";
    md << "\n|---|---:|---:|---:|---:|---:|";
    for (std::size_t i = 0; i < causes.size(); ++i) md << "---:|";
    md << "\n";
    for (const MoneyWorldRow& w : world_) {
        md << "| " << format_iso(from_serial(w.from_day)) << " → " << format_iso(from_serial(w.to_day)) << " | " << fm(w.states_start_dc) << " | " << fm(w.states_end_dc)
           << " | " << fm(w.merchants_start_dc) << " | " << fm(w.merchants_end_dc) << " | " << fm(w.merchant_transport_dc) << " |";
        for (const std::string& k : causes) md << " " << (w.causes_dc.count(k) ? fm(w.causes_dc.at(k)) : "") << " |";
        md << "\n";
    }

    // The private economies, by cause, and all the money of the world.
    std::set<std::string> pcauses;
    for (const MoneyWorldRow& w : world_)
        for (const auto& [k, v] : w.private_causes_dc) pcauses.insert(k);
    if (!pcauses.empty()) {
        md << "\n## Economie private, per periodo\n\n| Periodo | Conti inizio | Conti fine | Acquisti rifiutati | Conti negativi |";
        for (const std::string& k : pcauses) md << " " << k << " |";
        md << "\n|---|---:|---:|---:|---:|";
        for (std::size_t i = 0; i < pcauses.size(); ++i) md << "---:|";
        md << "\n";
        for (const MoneyWorldRow& w : world_) {
            md << "| " << format_iso(from_serial(w.from_day)) << " → " << format_iso(from_serial(w.to_day)) << " | " << fm(w.private_start_dc) << " | " << fm(w.private_end_dc)
               << " | " << fm(w.refused_dc) << " | " << w.private_negative << " |";
            for (const std::string& k : pcauses) md << " " << (w.private_causes_dc.count(k) ? fm(w.private_causes_dc.at(k)) : "") << " |";
            md << "\n";
        }
        md << "\n## Denaro del mondo (Stati + economie private + mercanti)\n\nVariazione = creato + distrutto + arrotondamento dei trasferimenti + valutazione "
              "(+ cause non classificate); «non spiegato» è ciò che resta.\n\n| Periodo | Inizio | Fine | Variazione | Creato | Distrutto | Arrot. trasferimenti | "
              "Valutazione | Non classificato | Non spiegato | Tasse dovute | Riscosse | Non riscosse | Stati senza liquidità |\n"
              "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n";
        for (const MoneyWorldRow& w : world_)
            md << "| " << format_iso(from_serial(w.from_day)) << " → " << format_iso(from_serial(w.to_day)) << " | " << fm(w.money_start_dc) << " | " << fm(w.money_end_dc)
               << " | " << fm(w.money_end_dc - w.money_start_dc) << " | " << fm(w.created_dc) << " | " << fm(w.destroyed_dc) << " | " << fm(w.transfer_rounding_dc) << " | "
               << fm(w.valuation_dc) << " | " << fm(w.unknown_dc) << " | " << fm(w.unexplained_dc) << " | " << fm(w.taxes_due_dc) << " | " << fm(w.taxes_collected_dc)
               << " | " << fm(w.taxes_uncollected_dc) << " | " << w.states_short_of_taxes << " |\n";
    }

    // The actors' capital, by cause.
    std::set<std::string> mcauses;
    for (const MoneyWorldRow& w : world_)
        for (const auto& [k, v] : w.merchant_causes_dc) mcauses.insert(k);
    md << "\n## Mercanti, per periodo: capitale per causa\n\n| Periodo | Capitale inizio | Capitale fine | Vendite | Acquisti | Trasporto | Dazi | Valutazione |";
    for (const std::string& k : mcauses) md << " " << k << " |";
    md << "\n|---|---:|---:|---:|---:|---:|---:|---:|";
    for (std::size_t i = 0; i < mcauses.size(); ++i) md << "---:|";
    md << "\n";
    for (const MoneyWorldRow& w : world_) {
        md << "| " << format_iso(from_serial(w.from_day)) << " → " << format_iso(from_serial(w.to_day)) << " | " << fm(w.merchants_start_dc) << " | " << fm(w.merchants_end_dc)
           << " | " << fm(w.merchant_sold_dc) << " | " << fm(w.merchant_bought_dc) << " | " << fm(w.merchant_transport_dc) << " | " << fm(w.merchant_duties_dc) << " | "
           << fm(w.merchant_valuation_dc) << " |";
        for (const std::string& k : mcauses) md << " " << (w.merchant_causes_dc.count(k) ? fm(w.merchant_causes_dc.at(k)) : "") << " |";
        md << "\n";
    }

    // Whole run, by state: the richest at the end and the states asked for.
    std::map<std::string, MoneyRow> total;
    for (const MoneyRow& r : rows_) {
        MoneyRow& t = total[r.tag];
        if (t.tag.empty()) {
            t = r;
            continue;
        }
        t.to_day = r.to_day;
        t.treasury_end_national = r.treasury_end_national;
        t.treasury_end_dc = r.treasury_end_dc;
        for (const auto& [k, v] : r.causes_dc) t.causes_dc[k] += v;
        t.residual_national += r.residual_national;
        add(t.accounts_dc, r.accounts_dc, 1);
        t.debt_end_dc = r.debt_end_dc;
        t.deficit_months += r.deficit_months;
        t.bankruptcies += r.bankruptcies;
        t.months += r.months;
        t.provinces_end = r.provinces_end;
        t.development_end = r.development_end;
    }
    std::vector<const MoneyRow*> order;
    for (const auto& [tag, r] : total) order.push_back(&r);
    std::sort(order.begin(), order.end(), [](const MoneyRow* a, const MoneyRow* b) { return a->treasury_end_dc > b->treasury_end_dc || (a->treasury_end_dc == b->treasury_end_dc && a->tag < b->tag); });
    std::vector<const MoneyRow*> shown(order.begin(), order.begin() + std::min<std::ptrdiff_t>(std::ssize(order), 15));
    for (const std::string& tag : options_.monthly_tags)
        if (const auto t = total.find(tag); t != total.end() && std::find(shown.begin(), shown.end(), &t->second) == shown.end()) shown.push_back(&t->second);
    std::set<std::string> state_causes;
    for (const MoneyRow* r : shown)
        for (const auto& [k, v] : r->causes_dc) state_causes.insert(k);
    md << "\n## Stati: tutto il periodo (i 15 tesori più alti alla fine e gli Stati richiesti)\n\n| Stato | Prov. | Sviluppo | Tesoro inizio | Tesoro fine | Tasse | Produzione | Corte | Amm. | Interessi | Militare | Rinforzi | Riscossione | Manutenzione | Mesi in deficit |";
    for (const std::string& k : state_causes) md << " " << k << " |";
    md << " Residuo |\n|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|";
    for (std::size_t i = 0; i < state_causes.size(); ++i) md << "---:|";
    md << "---:|\n";
    for (const MoneyRow* r : shown) {
        md << "| " << r->tag << " | " << r->provinces_end << " | " << r->development_end << " | " << fm(r->treasury_start_dc) << " | " << fm(r->treasury_end_dc) << " | "
           << fm(r->accounts_dc.tax) << " | " << fm(r->accounts_dc.production) << " | " << fm(r->accounts_dc.court) << " | " << fm(r->accounts_dc.administration) << " | "
           << fm(r->accounts_dc.interest) << " | " << fm(r->accounts_dc.military) << " | " << fm(r->accounts_dc.reinforcement) << " | " << fm(r->accounts_dc.collection) << " | "
           << fm(r->accounts_dc.upkeep) << " | " << r->deficit_months << " |";
        for (const std::string& k : state_causes) md << " " << (r->causes_dc.count(k) ? fm(r->causes_dc.at(k)) : "") << " |";
        md << " " << fm(r->residual_national) << " |\n";
    }

    if (!monthly_.empty()) {
        std::set<std::string> month_causes;
        for (const MoneyRow& r : monthly_)
            for (const auto& [k, v] : r.causes_dc) month_causes.insert(k);
        md << "\n## Mese per mese: " ;
        for (std::size_t i = 0; i < options_.monthly_tags.size(); ++i) md << (i ? ", " : "") << options_.monthly_tags[i];
        md << "\n\n| Stato | Mese | Tesoro inizio | Tesoro fine |";
        for (const std::string& k : month_causes) md << " " << k << " |";
        md << " Residuo |\n|---|---|---:|---:|";
        for (std::size_t i = 0; i < month_causes.size(); ++i) md << "---:|";
        md << "---:|\n";
        for (const MoneyRow& r : monthly_) {
            md << "| " << r.tag << " | " << format_iso(from_serial(r.from_day)) << " | " << fm(r.treasury_start_dc) << " | " << fm(r.treasury_end_dc) << " |";
            for (const std::string& k : month_causes) md << " " << (r.causes_dc.count(k) ? fm(r.causes_dc.at(k)) : "") << " |";
            md << " " << fm(r.residual_national) << " |\n";
        }
    }
    return md.str();
}

}  // namespace aeternum::sim
