#include "sim/simulation.hpp"

#include <algorithm>
#include <cctype>

#include "sim/territory.hpp"

namespace aeternum::sim {

namespace {

constexpr Date kDefaultEnd{1821, 12, 31};

void mix(std::uint64_t& h, std::string_view s) {
    h = hash64(s, h);
    h = hash64("|", h);
}
void mix(std::uint64_t& h, std::int64_t v) { mix(h, std::to_string(v)); }

// "1447" -> 1448-01-01, "1447-02" -> 1447-03-01: the day after the documented period.
std::optional<Date> parse_period_end(const std::string& t) {
    if (t.size() == 4 && std::all_of(t.begin(), t.end(), ::isdigit)) return Date{std::stoi(t) + 1, 1, 1};
    if (t.size() == 7 && t[4] == '-' && std::all_of(t.begin(), t.begin() + 4, ::isdigit) && ::isdigit(t[5]) && ::isdigit(t[6])) {
        const int y = std::stoi(t.substr(0, 4)), m = std::stoi(t.substr(5, 2));
        if (m < 1 || m > 12) return std::nullopt;
        return m == 12 ? Date{y + 1, 1, 1} : Date{y, m + 1, 1};
    }
    return std::nullopt;
}

}  // namespace

void record_province_change(GameState& s, const std::string& province, ProvinceChange change) {
    note_territorial_change(s, province, change);  // ED-3.5: the territorial chronology, with its cause
    ProvinceTimeline& t = s.province_history[province];
    if (t.initial_development < 0) {
        const auto pe = s.provinces.find(province);
        // The development before this change: the change itself says it, otherwise the current one.
        t.initial_development = change.kind == "development" ? change.before : (pe == s.provinces.end() ? 0 : pe->second.development);
    }
    t.changes.push_back(std::move(change));
    if (t.changes.size() > kProvinceHistoryMax) t.changes.erase(t.changes.begin());
}

Simulation::Simulation(world::Campaign campaign, const Setup& setup) {
    state_.campaign = std::move(campaign);
    state_.scenario = setup.scenario;
    state_.player = setup.player;
    state_.seed = setup.seed;
    const Date start = setup.start ? *setup.start : parse_date(state_.campaign.start_date).value_or(Date{1444, 1, 1});
    state_.start_day = state_.today = to_serial(start);
    state_.end_day = std::max(state_.start_day, to_serial(setup.end ? *setup.end : kDefaultEnd));
}

void Simulation::add_system(std::string name, Phase phase, Update update) {
    // Stable order: daily systems first, then monthly, then yearly; within a phase, insertion order.
    const auto at = std::find_if(systems_.begin(), systems_.end(), [&](const System& s) { return s.phase > phase; });
    systems_.insert(at, System{std::move(name), phase, std::move(update)});
}

std::vector<std::string> Simulation::system_names() const {
    std::vector<std::string> out;
    for (const System& s : systems_) out.push_back(s.name);
    return out;
}

void Simulation::on_event(const std::string& kind, Handler handler) {
    for (auto& [k, h] : handlers_) {
        if (k == kind) {
            h = std::move(handler);
            return;
        }
    }
    handlers_.emplace_back(kind, std::move(handler));
}

std::uint64_t Simulation::schedule(EventSpec spec) {
    if (!spec.key.empty()) {
        if (state_.fired_keys.count(spec.key)) return 0;
        for (const ScheduledEvent& e : state_.schedule)
            if (e.key == spec.key) return e.id;
    }
    ScheduledEvent e{state_.next_event_id++, spec.day, spec.priority, std::move(spec.kind), std::move(spec.key),
                     std::move(spec.subject), std::move(spec.text), std::move(spec.source)};
    const std::uint64_t id = e.id;
    state_.schedule.insert(std::move(e));
    return id;
}

std::uint64_t Simulation::schedule(int day, std::string kind, std::string subject, std::string text, std::string source) {
    return schedule(EventSpec{day, std::move(kind), std::move(subject), std::move(text), std::move(source), 0, {}});
}

bool Simulation::cancel(std::uint64_t id) {
    for (auto it = state_.schedule.begin(); it != state_.schedule.end(); ++it) {
        if (it->id != id) continue;
        state_.schedule.erase(it);
        state_.cancelled.insert(id);
        return true;
    }
    return false;
}

EventStatus Simulation::event_status(std::uint64_t id) const {
    if (id == 0 || id >= state_.next_event_id) return EventStatus::Unknown;
    if (state_.cancelled.count(id)) return EventStatus::Cancelled;
    for (const ScheduledEvent& e : state_.schedule)
        if (e.id == id) return EventStatus::Pending;
    return EventStatus::Done;
}

std::vector<ScheduledEvent> Simulation::upcoming(int until_day) const {
    std::vector<ScheduledEvent> out;
    for (const ScheduledEvent& e : state_.schedule) {
        if (e.day > until_day) break;
        out.push_back(e);
    }
    return out;
}

AdvanceReport Simulation::run(int days) {
    AdvanceReport report;
    state_.changes = {};
    const std::uint64_t months = state_.months_run, years = state_.years_run;
    while (report.days < days && !finished()) {
        report.events += step();
        ++report.days;
    }
    report.months = static_cast<int>(state_.months_run - months);
    report.years = static_cast<int>(state_.years_run - years);
    report.changes = state_.changes;
    report.finished = finished();
    return report;
}

int Simulation::step() {
    int events = 0;
    ++state_.today;
    ++state_.days_run;
    const Date d = state_.date();
    // 1. Events of the day, in schedule order. A handler may schedule more:
    //    those of today are applied in this same pass.
    while (!state_.schedule.empty() && state_.schedule.begin()->day <= state_.today) {
        const ScheduledEvent e = *state_.schedule.begin();
        state_.schedule.erase(state_.schedule.begin());  // out of the queue before it runs: never twice
        if (!e.key.empty()) state_.fired_keys.insert(e.key);
        ++events;
        running_ = "event:" + e.kind;
        const auto h = std::find_if(handlers_.begin(), handlers_.end(), [&](const auto& p) { return p.first == e.kind; });
        if (h != handlers_.end()) h->second(state_, e);
        else state_.log.push_back({state_.today, "unhandled", e.subject, "evento senza regola: " + e.kind + " — " + e.text});
    }
    // 2. Systems: each draws from its own stream, so their order does not change their numbers.
    const bool month = d.day == 1, year = month && d.month == 1;
    if (month) ++state_.months_run;
    if (year) ++state_.years_run;
    for (System& s : systems_) {
        if ((s.phase == Phase::Monthly && !month) || (s.phase == Phase::Yearly && !year)) continue;
        running_ = s.name;
        Rng rng = Rng::stream(state_.seed, s.name, state_.today);
        s.update(state_, rng);
    }
    running_.clear();
    return events;
}

std::uint64_t Simulation::checksum() const {
    std::uint64_t h = 0xcbf29ce484222325ull;
    mix(h, state_.today);
    mix(h, static_cast<std::int64_t>(state_.seed));
    mix(h, state_.player);
    for (const auto& [id, p] : state_.campaign.provinces) {  // std::map: sorted, stable
        mix(h, id);
        mix(h, p.owner);
        mix(h, p.controller);
    }
    for (const world::Nation& n : state_.campaign.nations) {
        mix(h, n.tag);
        mix(h, n.head.name);
        mix(h, n.head.reign_end);
    }
    for (const world::Relation& r : state_.campaign.relations) {
        mix(h, r.type);
        mix(h, r.a);
        mix(h, r.b);
    }
    for (const ScheduledEvent& e : state_.schedule) {
        mix(h, static_cast<std::int64_t>(e.id));
        mix(h, e.day);
        mix(h, e.priority);
        mix(h, e.kind);
        mix(h, e.key);
        mix(h, e.subject);
    }
    for (const std::uint64_t id : state_.cancelled) mix(h, static_cast<std::int64_t>(id));
    for (const std::string& k : state_.fired_keys) mix(h, k);
    for (const auto& [id, p] : state_.provinces) {
        mix(h, id);
        mix(h, p.development);
        mix(h, p.coastal ? 1 : 0);
        if (p.supply_permille != 1000) mix(h, p.supply_permille);  // only with markets: older saves keep their checksum
    }
    for (const auto& [tag, c] : state_.countries) {
        mix(h, tag);
        mix(h, c.treasury);
        mix(h, c.tax_level);
        mix(h, c.stability);
        mix(h, c.bankruptcies);
        if (c.credit_until != 0) mix(h, c.credit_until);  // only when set: older saves keep their checksum
        if (state_.private_economy) {  // P0.3.2: without private economies older saves keep their checksum
            mix(h, c.private_money);
            mix(h, c.private_start);
        }
        for (const Money l : c.loans) mix(h, l);
        if (!c.currency.empty()) mix(h, c.currency);  // only with currencies: older saves keep their checksum
        if (c.trade_balance != 0) mix(h, c.trade_balance);
        if (c.last_month.campaign != 0) mix(h, c.last_month.campaign);  // E4.4: only with a campaign to pay, so older saves keep their checksum
        if (c.last_month.war != 0) mix(h, c.last_month.war);            // E4.5: likewise
    }
    // E4.5: all of it empty without its rules, so older saves keep their checksum.
    for (const WarRecord& w : state_.war_records) {
        if (w.weariness_a != 0 || w.weariness_b != 0) {
            mix(h, w.weariness_a);
            mix(h, w.weariness_b);
        }
        mix(h, w.a);
        mix(h, w.b);
        mix(h, w.goal);
        mix(h, std::int64_t{w.start});
        mix(h, std::int64_t{w.battles_a});
        mix(h, std::int64_t{w.battles_b});
        mix(h, w.losses_a);
        mix(h, w.losses_b);
    }
    for (const PeaceOffer& o : state_.peace_offers) mix(h, static_cast<std::int64_t>(o.id));
    // ED-3.2: empty without discontent and movements, so older saves keep their checksum.
    for (const auto& [id, d] : state_.discontent) {
        mix(h, id);
        mix(h, std::int64_t{d.value});
        mix(h, std::int64_t{d.resentment});
        mix(h, std::int64_t{d.relief});
    }
    for (const auto& [id, m] : state_.movements) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, m.stage);
        mix(h, std::int64_t{m.organization});
        mix(h, std::int64_t{m.support});
        mix(h, static_cast<std::int64_t>(m.provinces.size()));
    }
    for (const auto& [id, w] : state_.civil_wars) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, w.status);
        mix(h, std::int64_t{w.government_losses});
        mix(h, std::int64_t{w.rebel_losses});
    }
    // ED-3.3: only states something happened to (founded, dissolved, landless), so older saves keep their checksum.
    for (const auto& [tag, x] : state_.identities) {
        if (!x.dynamic && x.dissolved == 0 && x.landless_since == 0) continue;
        mix(h, tag);
        mix(h, std::int64_t{x.dissolved});
        mix(h, std::int64_t{x.landless_since});
        mix(h, static_cast<std::int64_t>(x.recognized_by.size()));
        mix(h, static_cast<std::int64_t>(x.refused_by.size()));
        mix(h, static_cast<std::int64_t>(x.successors.size()));
    }
    // ED-3.8: the strategic plans (none without strategy, so older saves keep their checksum).
    for (const auto& [tag, p] : state_.strategies) {
        mix(h, tag);
        mix(h, p.goal);
        mix(h, p.target);
        mix(h, std::int64_t{p.since});
        mix(h, std::int64_t{p.checked});
    }
    for (const Reparation& x : state_.reparations) {
        mix(h, x.payer);
        mix(h, x.monthly);
        mix(h, std::int64_t{x.months_left});
    }
    for (const auto& [tag, e] : state_.establishments) {
        mix(h, tag);
        mix(h, std::int64_t{e.target});
        mix(h, std::int64_t{e.peace_since});
    }
    for (const auto& [id, from] : state_.ceded_from) {
        mix(h, id);
        mix(h, from);
    }
    for (const auto& [province, o] : state_.occupations) {
        if (o.pace == 1000 && !o.famine && o.wear == 1000) continue;  // as before E4.5
        mix(h, province);
        mix(h, std::int64_t{o.pace});
        mix(h, std::int64_t{o.famine ? 1 : 0});
        mix(h, std::int64_t{o.wear});
    }
    for (const auto& [id, c] : state_.cities) {
        mix(h, id);
        mix(h, std::int64_t{c.integrity});
        mix(h, std::int64_t{c.development_lost});
        mix(h, std::int64_t{c.level});
        mix(h, std::int64_t{c.order_level});
        mix(h, std::int64_t{c.order_ready});
        mix(h, std::int64_t{c.invest ? 1 : 0});
    }
    for (const auto& [tag, c] : state_.crowns) {
        mix(h, tag);
        mix(h, c.decision);
        mix(h, c.seat);
        mix(h, std::int64_t{c.seat_arrival});
        mix(h, std::int64_t{c.stay_until});
        mix(h, static_cast<std::int64_t>(c.regent));
        mix(h, std::int64_t{c.regency ? 1 : 0});
    }
    for (const CrownUnion& u : state_.crown_unions) {  // E4.5.1: all of these only when present
        mix(h, u.junior);
        mix(h, u.senior);
        mix(h, u.kind);
    }
    for (const auto& [tag, c] : state_.contests) {
        mix(h, tag);
        mix(h, static_cast<std::int64_t>(c.claimant));
        mix(h, c.support);
        mix(h, c.civil_war ? 1 : 0);
    }
    for (const auto& [id, f] : state_.former_rulers) mix(h, static_cast<std::int64_t>(id));
    for (const auto& [id, p] : state_.prisoners) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, p.holder);
    }
    for (const auto& [tag, money] : state_.war_due) {
        mix(h, tag);
        mix(h, money);
    }
    for (const auto& [tag, due] : state_.campaign_due)
        if (due.total() != 0) {
            mix(h, tag);
            mix(h, due.total());
        }
    for (const auto& [id, cur] : state_.currencies) {
        mix(h, id);
        mix(h, cur.issuer);
        mix(h, cur.intrinsic_micro);
        mix(h, cur.rate_micro);
        mix(h, cur.credibility);
        if (cur.price_level != 1000) mix(h, cur.price_level);
    }
    // Goods and markets (none before format 11: older saves keep their checksum).
    for (const auto& [id, p] : state_.province_goods) {
        mix(h, id);
        mix(h, p.market);
        for (const auto& [g, f] : p.goods) {
            mix(h, g);
            mix(h, f.stock);
        }
    }
    for (const auto& [id, m] : state_.markets) {
        mix(h, id);
        for (const auto& [g, mg] : m.goods) mix(h, mg.price_micro);
    }
    // Trade network (none before format 12: older saves keep their checksum).
    for (const auto& [id, l] : state_.trade_links) {
        mix(h, id);
        mix(h, l.cost_micro);
        mix(h, l.capacity);
    }
    for (const auto& [zone, by] : state_.naval_blockades) {
        mix(h, static_cast<std::int64_t>(zone));
        mix(h, by);
    }
    // Merchants, loans and contracts (none before format 13: older saves keep their checksum).
    for (const auto& [id, m] : state_.merchants) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, m.capital);
        mix(h, m.status);
        mix(h, static_cast<std::int64_t>(m.credit_until));
    }
    for (const auto& [id, l] : state_.finance_loans) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, l.outstanding);
        mix(h, l.arrears_interest);
        mix(h, l.status);
    }
    for (const auto& [id, k] : state_.contracts) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, k.delivered);
        mix(h, k.status);
    }
    // Trade policy (none before format 14: older saves keep their checksum).
    for (const auto& [tag, p] : state_.trade_policies) {
        mix(h, tag);
        mix(h, p.import_permille);
        mix(h, p.export_permille);
        for (const auto& [g, r] : p.goods) {
            mix(h, g);
            mix(h, r.first);
            mix(h, r.second);
        }
    }
    for (const auto& [id, c] : state_.concessions) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, c.status);
        mix(h, static_cast<std::int64_t>(c.until));
    }
    // Crises and the trade the AI weighs (none before format 15: older saves keep their checksum).
    for (const auto& [id, c] : state_.crises) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, c.kind);
        mix(h, c.status);
        mix(h, static_cast<std::int64_t>(c.months));
    }
    for (const auto& [tag, w] : state_.crisis_watch) {
        mix(h, tag);
        mix(h, static_cast<std::int64_t>(w.supply_months));
    }
    for (const auto& [tag, c] : state_.countries)
        if (c.imports_year != 0 || c.exports_year != 0) {
            mix(h, c.imports_year);
            mix(h, c.exports_year);
        }
    for (const auto& [id, l] : state_.finance_loans)
        if (l.restructured) mix(h, static_cast<std::int64_t>(id));
    // Armies (none before the military phase: older saves keep their checksum).
    if (state_.next_army_id != 1) mix(h, static_cast<std::int64_t>(state_.next_army_id));
    for (const auto& [id, a] : state_.armies) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, a.owner);
        mix(h, a.province);
        for (const Regiment& r : a.regiments) {
            mix(h, static_cast<std::int64_t>(r.id));
            mix(h, r.type);
            mix(h, r.men);
            mix(h, r.morale);
            mix(h, r.experience);
        }
        mix(h, a.order.destination);
        mix(h, a.order.next);
        mix(h, a.order.days_marched);
        if (a.order.leg_progress != 0) mix(h, a.order.leg_progress);  // E4.1: only with the environment, so older saves keep their checksum
        // E4.2: only when there is some, likewise.
        if (a.order.pace != MarchPace::Ordinary) mix(h, static_cast<int>(a.order.pace));
        if (a.fatigue.level != 0) mix(h, a.fatigue.level);
        if (a.fatigue.march_days != 0) mix(h, a.fatigue.march_days);
        if (a.fatigue.rest_days != 0) mix(h, a.fatigue.rest_days);
        // E4.3: likewise. last_loss_day and month_men are records, read by no rule.
        if (a.exposure.cold != 0) mix(h, a.exposure.cold);
        if (a.exposure.heat != 0) mix(h, a.exposure.heat);
        if (a.exposure.cold_rest != 0) mix(h, a.exposure.cold_rest);
        if (a.exposure.heat_rest != 0) mix(h, a.exposure.heat_rest);
        if (a.exposure.month_ppm != 0) mix(h, a.exposure.month_ppm);
        if (!a.campaign.idle()) {  // E4.4: likewise
            mix(h, a.campaign.quarters ? 1 : 0);
            mix(h, a.campaign.quarters_since);
            mix(h, a.campaign.prepared_cold);
            mix(h, a.campaign.prepared_heat);
            mix(h, a.campaign.prepared_on);
            mix(h, a.campaign.provisions);
            mix(h, a.campaign.provided);
            mix(h, a.campaign.wood);
            mix(h, a.campaign.cloth);
            mix(h, a.campaign.fodder);
            mix(h, a.campaign.ration_moved);
            mix(h, a.campaign.water);
            mix(h, a.campaign.lodging);
        }
        mix(h, static_cast<std::int64_t>(a.commander));
        mix(h, static_cast<std::int64_t>(a.battle));
        mix(h, a.retreating ? 1 : 0);
        if (a.supply_permille != 1000) mix(h, a.supply_permille);  // P1.1: only when short, so older saves keep their checksum
    }
    for (const auto& [id, r] : state_.recruitments) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, r.owner);
        mix(h, r.province);
        mix(h, r.type);
        mix(h, r.days_left);
    }
    for (const auto& [id, c] : state_.commanders) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, c.owner);
        mix(h, c.skill);
        mix(h, static_cast<std::int64_t>(c.army));
    }
    for (const auto& [id, b] : state_.battles) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, b.province);
        mix(h, b.days);
    }
    for (const auto& [p, o] : state_.occupations) {
        mix(h, p);
        mix(h, o.tag);
        mix(h, o.days);
        if (o.fortified) mix(h, o.progress);  // P1.1: sieges only
        // P1.3.2: only when there is some, so that older saves keep their checksum.
        if (o.progress_rest != 0) mix(h, o.progress_rest);
        if (o.garrison_losses != 0) mix(h, o.garrison_losses);
        if (o.blockade_days != 0) mix(h, o.blockade_days);
    }
    for (const auto& [p, from] : state_.taken_from) {  // P1.2.1
        mix(h, p);
        mix(h, from);
    }
    for (const Truce& t : state_.truces) {
        mix(h, t.a);
        mix(h, t.b);
        mix(h, t.until);
    }
    for (const auto& [k, v] : state_.opinion_events) {
        mix(h, k);
        mix(h, v);
    }
    for (const auto& [tag, c] : state_.courts) {
        mix(h, tag);
        mix(h, static_cast<std::int64_t>(c.ruler));
        mix(h, static_cast<std::int64_t>(c.heir));
        mix(h, c.reign_start);
    }
    for (const auto& [id, c] : state_.characters) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, c.name);
        mix(h, c.birth);
        mix(h, c.death);
        for (const std::string& t : c.traits) mix(h, t);
    }
    // Internal politics: only when installed, so that older states keep their checksum.
    for (const auto& [tag, p] : state_.polities) {
        mix(h, tag);
        mix(h, p.regime);
        mix(h, p.crisis.level);
        mix(h, p.revolution.active ? 1 : 0);
        mix(h, p.legitimacy);
        mix(h, p.centralization);
        mix(h, static_cast<std::int64_t>(p.government.leader));
        for (const Faction& f : p.factions) {
            mix(h, f.power);
            mix(h, f.support_government);
            mix(h, f.support_regime);
        }
        for (const PoliticalBody& b : p.bodies)
            for (const Seat& st : b.seats) mix(h, static_cast<std::int64_t>(st.holder));
    }
    for (const auto& [id, pp] : state_.political) {
        mix(h, static_cast<std::int64_t>(id));
        mix(h, pp.faction);
        mix(h, pp.office);
    }
    for (const auto& [id, f] : state_.families) {
        mix(h, id);
        mix(h, f.influence);
        mix(h, f.extinct ? 1 : 0);
    }
    for (const Treaty& t : state_.treaties) {
        mix(h, t.type);
        mix(h, t.a);
        mix(h, t.b);
        mix(h, t.until);
    }
    for (const Proposal& p : state_.proposals) {
        mix(h, p.kind);
        mix(h, p.from);
        mix(h, p.expires);
    }
    for (const LogEntry& l : state_.log) {
        if (l.kind.rfind("heraldry", 0) == 0) continue;  // ED-3.4: the heraldry's notices tell, they never change the simulation
        mix(h, l.day);
        mix(h, l.kind);
        mix(h, l.subject);
        mix(h, l.text);
    }
    return h;
}

void install_core_rules(Simulation& simulation) {
    simulation.on_event("message", [](GameState& s, const ScheduledEvent& e) { s.log.push_back({s.today, "message", e.subject, e.text}); });
    // A documented reign ends. Who follows is not in the dataset for most states:
    // the head of state becomes vacant rather than invented (successions: phase 3.18).
    simulation.on_event("reign_end", [](GameState& s, const ScheduledEvent& e) {
        for (world::Nation& n : s.campaign.nations) {
            if (n.tag != e.subject || n.head.empty()) continue;
            const bool documented_heir = !n.head.heir_name.empty();
            n.head.notes = "regno terminato il " + format_it(s.date()) + " secondo i dati dello scenario";
            n.head.name.clear();
            n.head.title.clear();
            n.ruler.clear();
            s.changes.heads = true;
            s.log.push_back({s.today, "reign_end", n.tag,
                             n.name + ": " + e.text +
                                 (documented_heir ? "; erede indicato nei dati: " + n.head.heir_name + ", la successione non è ancora simulata"
                                                  : "; successore non presente nei dati")});
        }
    });
}

DataEvents schedule_documented_events(Simulation& simulation) {
    DataEvents out;
    const GameState& s = simulation.state();
    std::vector<std::tuple<int, std::string, std::string, std::string>> found;
    for (const world::Nation& n : s.campaign.nations) {
        if (n.head.empty() || n.head.reign_end.empty()) continue;
        // Exact date: that day. Year or month only: the first day on which the
        // documented reign has certainly ended (no day is invented).
        int day = 0;
        std::string when;
        if (const auto end = parse_date(n.head.reign_end)) {
            day = to_serial(*end);
            when = format_it(*end);
        } else if (const auto period = parse_period_end(n.head.reign_end)) {
            day = to_serial(*period);
            when = "nel " + n.head.reign_end + " (giorno non nei dati, applicato il " + format_it(*period) + ")";
            ++out.imprecise;
        } else {
            continue;
        }
        if (day <= s.today || day > s.end_day) {
            ++out.outside;
            continue;
        }
        found.emplace_back(day, n.tag, "fine del regno di " + n.head.name + " " + when, n.head.sources.empty() ? std::string{} : n.head.sources.front());
    }
    std::sort(found.begin(), found.end());  // stable order whatever the order of the nations
    for (const auto& [day, tag, text, source] : found) {
        simulation.schedule(EventSpec{day, "reign_end", tag, text, source, 0, "reign_end:" + tag});
        ++out.scheduled;
    }
    return out;
}

}  // namespace aeternum::sim
