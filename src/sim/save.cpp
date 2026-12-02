#include "sim/save.hpp"
#include "sim/war_save.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#include <io.h>  // _commit
#else
#include <unistd.h>  // fsync
#endif

#include <nlohmann/json.hpp>

#include "provinces/sha256.hpp"
#include "sim/invariants.hpp"

namespace aeternum::sim {

namespace {

using nlohmann::json;
namespace fs = std::filesystem;

constexpr const char* kFormatName = kSaveFormatName;

// A path as UTF-8 text, for messages: a folder with letters outside the system's code page never throws.
std::string utf8(const fs::path& p) {
    const std::u8string s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}

std::string now_utc() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return b;
}

json head_json(const world::RulerInfo& h) {
    return {{"name", h.name},           {"title", h.title},         {"reign_start", h.reign_start}, {"reign_end", h.reign_end},
            {"status", h.status},       {"confidence", h.confidence}, {"notes", h.notes},           {"sources", h.sources},
            {"heir_name", h.heir_name}, {"heir_title", h.heir_title}, {"heir_relation", h.heir_relation}, {"heir_sources", h.heir_sources},
            {"identity",
             {{"wikidata", h.wikidata}, {"short_name", h.short_name}, {"full_name", h.full_name}, {"sex", std::string(1, h.sex)},
              {"birth", h.birth}, {"birth_calendar", h.birth_calendar}, {"death", h.death}, {"death_calendar", h.death_calendar},
              {"religion", h.religion}, {"religion_source", h.religion_source}, {"culture", h.culture}, {"culture_source", h.culture_source},
              {"de_facto", h.de_facto}, {"association", h.association}, {"association_detail", h.association_detail}}}};
}

// A save written before the identity existed (format < 8) keeps the scenario's
// identity for a ruler of the same name; anything else replaces it.
void head_from(const json& j, world::RulerInfo& h) {
    if (j.contains("identity")) {
        const json& i = j["identity"];
        h.wikidata = i.value("wikidata", "");
        h.short_name = i.value("short_name", "");
        h.full_name = i.value("full_name", "");
        h.sex = i.value("sex", "m") == "f" ? 'f' : 'm';
        h.birth = i.value("birth", "");
        h.birth_calendar = i.value("birth_calendar", "");
        h.death = i.value("death", "");
        h.death_calendar = i.value("death_calendar", "");
        h.religion = i.value("religion", "");
        h.religion_source = i.value("religion_source", "");
        h.culture = i.value("culture", "");
        h.culture_source = i.value("culture_source", "");
        h.de_facto = i.value("de_facto", false);
        h.association = i.value("association", "");
        h.association_detail = i.value("association_detail", "");
    } else if (j.value("name", "") != h.name) {
        h = world::RulerInfo{};
    }
    h.name = j.value("name", "");
    h.title = j.value("title", "");
    h.reign_start = j.value("reign_start", "");
    h.reign_end = j.value("reign_end", "");
    h.status = j.value("status", "");
    h.confidence = j.value("confidence", "");
    h.notes = j.value("notes", "");
    h.sources = j.value("sources", std::vector<std::string>{});
    h.heir_name = j.value("heir_name", "");
    h.heir_title = j.value("heir_title", "");
    h.heir_relation = j.value("heir_relation", "");
    h.heir_sources = j.value("heir_sources", std::vector<std::string>{});
}

// Internal politics (docs/politics/README.md): states, political profiles, families.
json politics_json(const GameState& s) {
    json polities = json::object();
    for (const auto& [tag, p] : s.polities) {
        json bodies = json::array();
        for (const PoliticalBody& b : p.bodies) {
            json seats = json::array();
            for (const Seat& st : b.seats)
                seats.push_back({{"office", st.office}, {"title", st.title}, {"holder", st.holder}, {"faction", st.faction}, {"member_of", st.member_of}});
            bodies.push_back({{"id", b.id}, {"name", b.name}, {"kind", b.kind}, {"selection", b.selection}, {"threshold", b.threshold},
                              {"last_election", b.last_election}, {"seats", seats}});
        }
        json factions = json::array();
        for (const Faction& f : p.factions)
            factions.push_back({{"id", f.id}, {"name", f.name}, {"kind", f.kind}, {"power", f.power}, {"support_government", f.support_government},
                                {"support_regime", f.support_regime}, {"loyalty", f.loyalty}, {"mobilization", f.mobilization}, {"organization", f.organization},
                                {"army_influence", f.army_influence}, {"goal", f.goal}, {"centralization", f.centralization}, {"tradition", f.tradition},
                                {"interests", f.interests}, {"leader", f.leader}, {"concessions", f.concessions}, {"repression", f.repression},
                                {"promises", f.promises}, {"grievance", f.grievance}, {"excluded", f.excluded}, {"in_government", f.in_government}});
        const Government& g = p.government;
        const Revolution& v = p.revolution;
        json society = json::array();
        for (const SocialGroup& sg : p.society) society.push_back({{"id", sg.id}, {"share", sg.share}, {"baseline", sg.baseline}, {"trend", sg.trend}, {"cause", sg.cause}});
        polities[tag] = {{"regime", p.regime}, {"bodies", bodies}, {"factions", factions}, {"society", society}, {"war_months", p.war_months},
                         {"government", {{"leader", g.leader}, {"coalition", g.coalition}, {"formed", g.formed}, {"strain", g.strain}, {"stability", g.stability}, {"support", g.support}}},
                         {"crisis", {{"level", p.crisis.level}, {"kind", p.crisis.kind}, {"text", p.crisis.text}, {"since", p.crisis.since}}},
                         {"revolution", {{"active", v.active}, {"goal", v.goal}, {"factions", v.factions}, {"since", v.since}, {"months", v.months}, {"duration", v.duration},
                                         {"rebels", v.rebels}, {"loyal", v.loyal}, {"civil_war", v.civil_war}, {"outcome", v.outcome}, {"ended", v.ended}}},
                         {"legitimacy", p.legitimacy}, {"centralization", p.centralization}, {"army_loyalty", p.army_loyalty}, {"tax_permille", p.tax_permille},
                         {"reforms_blocked", p.reforms_blocked}, {"head_title", p.head_title}, {"head_term", p.head_term}, {"history", p.history}};
    }
    json people = json::object();
    for (const auto& [id, pp] : s.political)
        people[std::to_string(id)] = {{"polity", pp.polity}, {"faction", pp.faction}, {"body", pp.body}, {"office", pp.office}, {"ambition", pp.ambition},
                                      {"loyalty", pp.loyalty}, {"administration", pp.administration}, {"diplomacy", pp.diplomacy}, {"military", pp.military},
                                      {"prestige", pp.prestige}, {"interests", pp.interests}, {"rival", pp.rival}, {"appointed", pp.appointed},
                                      {"exiled", pp.exiled}, {"career", pp.career}};
    json families = json::object();
    for (const auto& [id, f] : s.families)
        families[id] = {{"polity", f.polity}, {"faction", f.faction}, {"rank", f.rank}, {"tradition", f.tradition}, {"origin", f.origin}, {"prestige", f.prestige},
                        {"wealth", f.wealth}, {"influence", f.influence}, {"loyalty", f.loyalty}, {"allies", f.allies}, {"rivals", f.rivals},
                        {"offices", f.offices}, {"founded", f.founded}, {"extinct", f.extinct}, {"exiled", f.exiled}};
    return {{"polities", polities}, {"people", people}, {"families", families}};
}

void politics_from(const json& j, GameState& s) {
    s.polities.clear();
    s.political.clear();
    s.families.clear();
    if (!j.is_object()) return;
    const json polities = j.value("polities", json::object()), people = j.value("people", json::object()), families = j.value("families", json::object());
    for (const auto& [tag, pj] : polities.items()) {
        Polity& p = s.polities[tag];
        p.tag = tag;
        p.regime = pj.at("regime").get<std::string>();
        for (const json& bj : pj.at("bodies")) {
            PoliticalBody b;
            b.id = bj.at("id");
            b.name = bj.value("name", "");
            b.kind = bj.value("kind", "");
            b.selection = bj.value("selection", "");
            b.threshold = bj.value("threshold", 500);
            b.last_election = bj.value("last_election", 0);
            for (const json& st : bj.at("seats"))
                b.seats.push_back({st.value("office", ""), st.value("title", ""), st.value("holder", std::uint64_t{0}), st.value("faction", ""), st.value("member_of", "")});
            p.bodies.push_back(std::move(b));
        }
        for (const json& fj : pj.at("factions")) {
            Faction f;
            f.id = fj.at("id");
            f.name = fj.value("name", "");
            f.kind = fj.value("kind", "");
            f.power = fj.value("power", 0);
            f.support_government = fj.value("support_government", 500);
            f.support_regime = fj.value("support_regime", 500);
            f.loyalty = fj.value("loyalty", 500);
            f.mobilization = fj.value("mobilization", 0);
            f.organization = fj.value("organization", 0);
            f.army_influence = fj.value("army_influence", 0);
            f.goal = fj.value("goal", "keep");
            f.centralization = fj.value("centralization", 0);
            f.tradition = fj.value("tradition", 0);
            f.interests = fj.value("interests", std::vector<std::string>{});
            f.leader = fj.value("leader", std::uint64_t{0});
            f.concessions = fj.value("concessions", 0);
            f.repression = fj.value("repression", 0);
            f.promises = fj.value("promises", 0);
            f.grievance = fj.value("grievance", 0);
            f.excluded = fj.value("excluded", false);
            f.in_government = fj.value("in_government", false);
            p.factions.push_back(std::move(f));
        }
        const json& g = pj.at("government");
        p.government = {g.value("leader", std::uint64_t{0}), g.value("coalition", std::vector<std::string>{}), g.value("formed", 0), g.value("strain", 0),
                        g.value("stability", 0), g.value("support", 0)};
        const json& c = pj.at("crisis");
        p.crisis = {c.value("level", 0), c.value("kind", ""), c.value("text", ""), c.value("since", 0)};
        const json& v = pj.at("revolution");
        p.revolution = {v.value("active", false), v.value("goal", ""), v.value("factions", std::vector<std::string>{}), v.value("since", 0), v.value("months", 0),
                        v.value("duration", 0), v.value("rebels", 0), v.value("loyal", 0), v.value("civil_war", false), v.value("outcome", ""), v.value("ended", 0)};
        if (pj.contains("society"))
            for (const json& sg : pj.at("society"))
                p.society.push_back({sg.value("id", ""), sg.value("share", 0), sg.value("baseline", 0), sg.value("trend", 0), sg.value("cause", "")});
        p.war_months = pj.value("war_months", 0);
        p.legitimacy = pj.value("legitimacy", 600);
        p.centralization = pj.value("centralization", 0);
        p.army_loyalty = pj.value("army_loyalty", 700);
        p.tax_permille = pj.value("tax_permille", 1000);
        p.reforms_blocked = pj.value("reforms_blocked", false);
        p.head_title = pj.value("head_title", "");
        p.head_term = pj.value("head_term", 0);
        p.history = pj.value("history", std::vector<std::string>{});
    }
    for (const auto& [id, pj] : people.items()) {
        PoliticalProfile pp;
        pp.polity = pj.value("polity", "");
        pp.faction = pj.value("faction", "");
        pp.body = pj.value("body", "");
        pp.office = pj.value("office", "");
        pp.ambition = pj.value("ambition", 0);
        pp.loyalty = pj.value("loyalty", 0);
        pp.administration = pj.value("administration", 0);
        pp.diplomacy = pj.value("diplomacy", 0);
        pp.military = pj.value("military", 0);
        pp.prestige = pj.value("prestige", 0);
        pp.interests = pj.value("interests", std::vector<std::string>{});
        pp.rival = pj.value("rival", std::uint64_t{0});
        pp.appointed = pj.value("appointed", 0);
        pp.exiled = pj.value("exiled", false);
        pp.career = pj.value("career", std::vector<std::string>{});
        s.political[std::stoull(id)] = std::move(pp);
    }
    for (const auto& [id, fj] : families.items()) {
        PoliticalFamily f;
        f.id = id;
        f.polity = fj.value("polity", "");
        f.faction = fj.value("faction", "");
        f.rank = fj.value("rank", "");
        f.tradition = fj.value("tradition", "");
        f.origin = fj.value("origin", "");
        f.prestige = fj.value("prestige", 0);
        f.wealth = fj.value("wealth", 0);
        f.influence = fj.value("influence", 0);
        f.loyalty = fj.value("loyalty", 500);
        f.allies = fj.value("allies", std::vector<std::string>{});
        f.rivals = fj.value("rivals", std::vector<std::string>{});
        f.offices = fj.value("offices", std::vector<std::string>{});
        f.founded = fj.value("founded", 0);
        f.extinct = fj.value("extinct", false);
        f.exiled = fj.value("exiled", false);
        s.families[id] = std::move(f);
    }
}

std::string hex(std::uint64_t v) {
    char b[20];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}

json meta_json(const SaveMeta& m) {
    return {{"format", m.format},         {"game_version", m.game_version}, {"scenario", m.scenario}, {"scenario_sha256", m.scenario_sha256},
            {"player", m.player},         {"player_name", m.player_name},   {"game_date", m.game_date}, {"saved_at", m.saved_at},
            {"label", m.label},           {"seed", std::to_string(m.seed)},  {"checksum", hex(m.checksum)},
            {"kind", m.kind},             {"name", m.name},                 {"play_seconds", m.play_seconds}, {"integrity", m.integrity}};
}

SaveMeta meta_from(const json& j) {
    SaveMeta m;
    m.format = j.value("format", 0);
    m.game_version = j.value("game_version", "");
    m.scenario = j.value("scenario", "");
    m.scenario_sha256 = j.value("scenario_sha256", "");
    m.player = j.value("player", "");
    m.player_name = j.value("player_name", "");
    m.game_date = j.value("game_date", "");
    m.saved_at = j.value("saved_at", "");
    m.label = j.value("label", "");
    m.seed = std::stoull(j.value("seed", std::string("0")));
    m.checksum = std::stoull(j.value("checksum", std::string("0")), nullptr, 16);
    m.kind = j.value("kind", std::string("manual"));
    m.name = j.value("name", std::string());
    m.play_seconds = j.value("play_seconds", std::int64_t{-1});
    m.integrity = j.value("integrity", std::string());
    return m;
}

// Older formats become the current one here, one version at a time.
// Crises (format 15, docs/economy_integration.md).
json crises_json(const GameState& s) {
    json list = json::object(), watch = json::object();
    for (const auto& [id, c] : s.crises)
        list[std::to_string(id)] = {{"kind", c.kind}, {"subject", c.subject}, {"stage", c.stage}, {"cause", c.cause}, {"started", c.started},
                                    {"ended", c.ended}, {"months", c.months}, {"status", c.status}, {"measure", c.measure}, {"baseline", c.baseline},
                                    {"calm", c.calm}};
    for (const auto& [tag, w] : s.crisis_watch) watch[tag] = {{"supply_months", w.supply_months}, {"trade", w.trade}};
    return {{"list", list}, {"watch", watch}};
}

// Trade policy (format 14, docs/trade_policy.md).
json policies_json(const GameState& s) {
    json out = json::object();
    for (const auto& [tag, p] : s.trade_policies) {
        json goods = json::object();
        for (const auto& [g, r] : p.goods) goods[g] = {r.first, r.second};
        out[tag] = {{"import", p.import_permille}, {"export", p.export_permille}, {"since", p.since}, {"goods", goods}};
    }
    return out;
}
json concessions_json(const GameState& s) {
    json out = json::object();
    for (const auto& [id, c] : s.concessions)
        out[std::to_string(id)] = {{"grantor", c.grantor}, {"beneficiary", c.beneficiary}, {"market", c.market}, {"good", c.good},
                                   {"since", c.since}, {"until", c.until}, {"status", c.status}, {"fee", c.fee}};
    return out;
}

// Goods and markets (format 11, docs/goods.md). A province's flows as one array:
// stock, produced, demand, consumed, requisitioned, bought, sold, unmet, spoiled.
json goods_json(const GameState& s) {
    json provinces = json::object(), markets = json::object();
    for (const auto& [id, p] : s.province_goods) {
        json goods = json::object();
        for (const auto& [g, f] : p.goods)
            goods[g] = {f.stock, f.produced, f.demand, f.consumed, f.requisitioned, f.bought, f.sold, f.unmet, f.spoiled, f.imported, f.exported};
        provinces[id] = {{"market", p.market}, {"located", p.located}, {"lat", p.lat_milli}, {"lon", p.lon_milli}, {"continent", p.continent}, {"goods", goods}};
    }
    for (const auto& [id, m] : s.markets) {
        json goods = json::object();
        for (const auto& [g, mg] : m.goods) goods[g] = {mg.price_micro, mg.supply, mg.demand, mg.traded, mg.imported, mg.exported};
        markets[id] = {{"name", m.name}, {"currency", m.currency}, {"provinces", m.provinces}, {"lat", m.lat_milli}, {"lon", m.lon_milli}, {"goods", goods}};
    }
    // The trade network (format 12): its topology and this month's state of each link.
    json links = json::object(), blockades = json::object();
    for (const auto& [id, l] : s.trade_links)
        links[id] = {{"a", l.a}, {"b", l.b}, {"mode", l.mode}, {"km", l.km}, {"cost", l.cost_micro}, {"capacity", l.capacity}, {"zones", l.zones},
                     {"open", l.open}, {"closed", l.closed}, {"used", l.used}};
    for (const auto& [zone, by] : s.naval_blockades) blockades[std::to_string(zone)] = by;
    // Merchants, loans and contracts (format 13).
    const auto results = [](const MerchantResults& m) {
        return json{m.bought, m.sold, m.transport, m.interest_paid, m.interest_received, m.dividends, m.moved, m.operations, m.unfunded, m.duties};
    };
    json merchants = json::object(), loans = json::object(), contracts = json::object();
    for (const auto& [id, m] : s.merchants) {
        json members = json::array();
        for (const auto& [member, share] : m.members) members.push_back({member, share});
        merchants[std::to_string(id)] = {{"name", m.name}, {"kind", m.kind}, {"state", m.state}, {"home", m.home}, {"currency", m.currency},
                                         {"capital", m.capital}, {"status", m.status}, {"members", members}, {"founded", m.founded},
                                         {"credit_until", m.credit_until}, {"month", results(m.month)}, {"year", results(m.year)}, {"total", results(m.total)}};
    }
    for (const auto& [id, l] : s.finance_loans)
        loans[std::to_string(id)] = {{"lender", l.lender}, {"borrower", l.borrower}, {"currency", l.currency}, {"principal", l.principal},
                                     {"outstanding", l.outstanding}, {"rate", l.rate_permille}, {"months", l.months}, {"start", l.start},
                                     {"maturity", l.maturity}, {"status", l.status}, {"paid_principal", l.paid_principal}, {"paid_interest", l.paid_interest},
                                     {"arrears_interest", l.arrears_interest}, {"arrears_principal", l.arrears_principal}, {"missed", l.missed},
                                     {"restructured", l.restructured}};
    for (const auto& [id, k] : s.contracts)
        contracts[std::to_string(id)] = {{"buyer", k.buyer}, {"seller", k.seller}, {"good", k.good}, {"from", k.from}, {"to", k.to},
                                         {"total", k.total}, {"per_month", k.per_month}, {"delivered", k.delivered}, {"price", k.price_micro},
                                         {"currency", k.currency}, {"start", k.start}, {"end", k.end}, {"status", k.status}, {"paid", k.paid},
                                         {"shortfalls", k.shortfalls}, {"last_month", k.last_month}, {"last_due", k.last_due}};
    return {{"provinces", provinces}, {"markets", markets}, {"links", links}, {"blockades", blockades}, {"merchants", merchants},
            {"next_merchant_id", s.next_merchant_id}, {"loans", loans}, {"next_loan_id", s.next_finance_loan_id}, {"contracts", contracts},
            {"next_contract_id", s.next_contract_id}, {"policies", policies_json(s)}, {"concessions", concessions_json(s)},
            {"next_concession_id", s.next_concession_id}, {"crises", crises_json(s)}, {"next_crisis_id", s.next_crisis_id}};
}

void goods_from(const json& j, GameState& s) {
    s.province_goods.clear();
    s.markets.clear();
    const json provinces = j.value("provinces", json::object()), markets = j.value("markets", json::object());
    for (const auto& [id, pj] : provinces.items()) {
        ProvinceGoods& p = s.province_goods[id];
        p.market = pj.value("market", "");
        p.located = pj.value("located", false);
        p.lat_milli = pj.value("lat", 0);
        p.lon_milli = pj.value("lon", 0);
        p.continent = pj.value("continent", "");
        const json goods = pj.value("goods", json::object());
        for (const auto& [g, a] : goods.items()) {
            GoodFlow& f = p.goods[g];
            const auto at = [&](std::size_t i) { return a.size() > i ? a.at(i).get<Quantity>() : Quantity{0}; };
            f = {at(0), at(1), at(2), at(3), at(4), at(5), at(6), at(7), at(8), at(9), at(10)};  // imported, exported: format 12
        }
    }
    for (const auto& [id, mj] : markets.items()) {
        Market& m = s.markets[id];
        m.id = id;
        m.name = mj.value("name", "");
        m.currency = mj.value("currency", "");
        m.provinces = mj.value("provinces", std::vector<std::string>{});
        m.lat_milli = mj.value("lat", 0);
        m.lon_milli = mj.value("lon", 0);
        const json goods = mj.value("goods", json::object());
        for (const auto& [g, a] : goods.items()) {
            const auto at = [&](std::size_t i) { return a.size() > i ? a.at(i).get<std::int64_t>() : std::int64_t{0}; };
            m.goods[g] = {at(0), at(1), at(2), at(3), at(4), at(5)};
        }
    }
    s.trade_links.clear();
    s.naval_blockades.clear();
    const json links = j.value("links", json::object()), blockades = j.value("blockades", json::object());
    for (const auto& [id, lj] : links.items()) {
        TradeLink& l = s.trade_links[id];
        l.id = id;
        l.a = lj.value("a", "");
        l.b = lj.value("b", "");
        l.mode = lj.value("mode", "");
        l.km = lj.value("km", 0);
        l.cost_micro = lj.value("cost", std::int64_t{0});
        l.capacity = lj.value("capacity", Quantity{0});
        l.zones = lj.value("zones", std::vector<std::uint32_t>{});
        l.open = lj.value("open", true);
        l.closed = lj.value("closed", "");
        l.used = lj.value("used", Quantity{0});
    }
    for (const auto& [zone, by] : blockades.items()) s.naval_blockades[static_cast<std::uint32_t>(std::stoul(zone))] = by.get<std::string>();
    // Merchants, loans, contracts (format 13).
    const auto results = [](const json& a) {
        MerchantResults m;
        if (!a.is_array() || a.size() < 9) return m;
        m = {a.at(0).get<Money>(), a.at(1).get<Money>(), a.at(2).get<Money>(), a.at(3).get<Money>(), a.at(4).get<Money>(), a.at(5).get<Money>(),
             a.at(6).get<Quantity>(), a.at(7).get<int>(), a.at(8).get<Money>()};
        if (a.size() > 9) m.duties = a.at(9).get<Money>();  // format 14
        return m;
    };
    s.merchants.clear();
    s.finance_loans.clear();
    s.contracts.clear();
    const json merchants = j.value("merchants", json::object()), loans = j.value("loans", json::object()), contracts = j.value("contracts", json::object());
    for (const auto& [key, mj] : merchants.items()) {
        Merchant& m = s.merchants[std::stoull(key)];
        m.id = std::stoull(key);
        m.name = mj.value("name", "");
        m.kind = mj.value("kind", "");
        m.state = mj.value("state", "");
        m.home = mj.value("home", "");
        m.currency = mj.value("currency", "");
        m.capital = mj.value("capital", Money{0});
        m.status = mj.value("status", "active");
        const json members = mj.value("members", json::array());
        for (const json& x : members) m.members.push_back({x.at(0).get<std::uint64_t>(), x.at(1).get<Money>()});
        m.founded = mj.value("founded", 0);
        m.credit_until = mj.value("credit_until", 0);
        m.month = results(mj.value("month", json::array()));
        m.year = results(mj.value("year", json::array()));
        m.total = results(mj.value("total", json::array()));
    }
    for (const auto& [key, lj] : loans.items()) {
        FinanceLoan& l = s.finance_loans[std::stoull(key)];
        l.id = std::stoull(key);
        l.lender = lj.value("lender", "");
        l.borrower = lj.value("borrower", "");
        l.currency = lj.value("currency", "");
        l.principal = lj.value("principal", Money{0});
        l.outstanding = lj.value("outstanding", Money{0});
        l.rate_permille = lj.value("rate", 0);
        l.months = lj.value("months", 1);
        l.start = lj.value("start", 0);
        l.maturity = lj.value("maturity", 0);
        l.status = lj.value("status", "active");
        l.paid_principal = lj.value("paid_principal", Money{0});
        l.paid_interest = lj.value("paid_interest", Money{0});
        l.arrears_interest = lj.value("arrears_interest", Money{0});
        l.arrears_principal = lj.value("arrears_principal", Money{0});
        l.missed = lj.value("missed", 0);
        l.restructured = lj.value("restructured", false);  // format 15
    }
    for (const auto& [key, kj] : contracts.items()) {
        SupplyContract& k = s.contracts[std::stoull(key)];
        k.id = std::stoull(key);
        k.buyer = kj.value("buyer", "");
        k.seller = kj.value("seller", std::uint64_t{0});
        k.good = kj.value("good", "");
        k.from = kj.value("from", "");
        k.to = kj.value("to", "");
        k.total = kj.value("total", Quantity{0});
        k.per_month = kj.value("per_month", Quantity{0});
        k.delivered = kj.value("delivered", Quantity{0});
        k.price_micro = kj.value("price", std::int64_t{0});
        k.currency = kj.value("currency", "");
        k.start = kj.value("start", 0);
        k.end = kj.value("end", 0);
        k.status = kj.value("status", "active");
        k.paid = kj.value("paid", Money{0});
        k.shortfalls = kj.value("shortfalls", 0);
        k.last_month = kj.value("last_month", Quantity{0});
        k.last_due = kj.value("last_due", Quantity{0});
    }
    s.next_merchant_id = j.value("next_merchant_id", std::uint64_t{1});
    s.next_finance_loan_id = j.value("next_loan_id", std::uint64_t{1});
    s.next_contract_id = j.value("next_contract_id", std::uint64_t{1});
    // Trade policy (format 14).
    s.trade_policies.clear();
    s.concessions.clear();
    const json policies = j.value("policies", json::object()), concessions = j.value("concessions", json::object());
    for (const auto& [tag, pj] : policies.items()) {
        TradePolicy& p = s.trade_policies[tag];
        p.import_permille = pj.value("import", 0);
        p.export_permille = pj.value("export", 0);
        p.since = pj.value("since", 0);
        const json goods = pj.value("goods", json::object());
        for (const auto& [g, a] : goods.items()) p.goods[g] = {a.at(0).get<int>(), a.at(1).get<int>()};
    }
    for (const auto& [key, cj] : concessions.items()) {
        Concession& c = s.concessions[std::stoull(key)];
        c.id = std::stoull(key);
        c.grantor = cj.value("grantor", "");
        c.beneficiary = cj.value("beneficiary", std::uint64_t{0});
        c.market = cj.value("market", "");
        c.good = cj.value("good", "");
        c.since = cj.value("since", 0);
        c.until = cj.value("until", 0);
        c.status = cj.value("status", "active");
        c.fee = cj.value("fee", Money{0});
    }
    s.next_concession_id = j.value("next_concession_id", std::uint64_t{1});
    // Crises and what they watch (format 15).
    s.crises.clear();
    s.crisis_watch.clear();
    const json crises = j.value("crises", json::object());
    const json list = crises.value("list", json::object()), watch = crises.value("watch", json::object());
    for (const auto& [key, cj] : list.items()) {
        Crisis& c = s.crises[std::stoull(key)];
        c.id = std::stoull(key);
        c.kind = cj.value("kind", "");
        c.subject = cj.value("subject", "");
        c.stage = cj.value("stage", "");
        c.cause = cj.value("cause", "");
        c.started = cj.value("started", 0);
        c.ended = cj.value("ended", 0);
        c.months = cj.value("months", 0);
        c.status = cj.value("status", "active");
        c.measure = cj.value("measure", std::int64_t{0});
        c.baseline = cj.value("baseline", std::int64_t{0});
        c.calm = cj.value("calm", 0);
    }
    for (const auto& [tag, wj] : watch.items()) {
        CrisisWatch& w = s.crisis_watch[tag];
        w.supply_months = wj.value("supply_months", 0);
        w.trade = wj.value("trade", std::vector<Money>{});
    }
    s.next_crisis_id = j.value("next_crisis_id", std::uint64_t{1});
}

bool migrate(json& root, int& format, std::string& error) {
    if (format == 1) {
        // 1 -> 2: events get an id (old sequence numbers started at 0, ids at 1),
        // priority 0 and no key; nothing had been cancelled or keyed yet.
        json& st = root["state"];
        if (st.contains("schedule"))
            for (json& e : st["schedule"]) {
                e["id"] = e.value("seq", std::uint64_t{0}) + 1;
                e["priority"] = 0;
                e["key"] = "";
                e.erase("seq");
            }
        st["next_event_id"] = st.value("next_seq", std::uint64_t{0}) + 1;
        st.erase("next_seq");
        st["cancelled"] = json::array();
        st["fired_keys"] = json::array();
        format = 2;
        root["meta"]["format"] = 2;
    }
    if (format == 2) {
        // 2 -> 3: armies (docs/military.md); nobody had raised one yet.
        json& st = root["state"];
        st["armies"] = json::array();
        st["next_army_id"] = 1;
        format = 3;
        root["meta"]["format"] = 3;
    }
    if (format == 3) {
        // 3 -> 4: an army was a number of regiments; it becomes that many regiments
        // of infantry (the only kind there was). Their strength and morale are
        // filled from the unit catalogue by install_military (max_men 0 = to fill).
        json& st = root["state"];
        std::uint64_t next_regiment = 1;
        for (json& a : st["armies"]) {
            const int count = a.value("regiments", 0);
            json regiments = json::array();
            for (int i = 0; i < count; ++i)
                regiments.push_back({{"id", next_regiment++}, {"type", "infantry"}, {"men", 0}, {"max_men", 0}, {"morale", 0}, {"max_morale", 0}, {"experience", 0},
                                     {"km_per_day", a.value("km_per_day", 20.0)}});
            a["regiments"] = regiments;
        }
        st["next_regiment_id"] = next_regiment;
        format = 4;
        root["meta"]["format"] = 4;
    }
    if (format == 4) {
        // 4 -> 5: diplomacy (docs/diplomacy.md); no truce and no opinion from play yet.
        json& st = root["state"];
        st["truces"] = json::array();
        st["opinion_events"] = json::object();
        format = 5;
        root["meta"]["format"] = 5;
    }
    if (format == 5) {
        // 5 -> 6: courts, treaties, proposals, history (docs/dynasties.md). Empty here:
        // install_dynasties builds the courts of such a save from its campaign, the same way each time.
        json& st = root["state"];
        st["courts"] = json::object();
        st["characters"] = json::array();
        st["dynasties"] = json::array();
        st["treaties"] = json::array();
        st["proposals"] = json::array();
        st["diplomatic_history"] = json::array();
        format = 6;
        root["meta"]["format"] = 6;
    }
    if (format == 6) {
        // 6 -> 7: the history of the provinces starts empty; what happened before was not recorded.
        root["state"]["province_history"] = json::object();
        format = 7;
        root["meta"]["format"] = 7;
    }
    if (format == 7) {
        // 7 -> 8: no portraits any more; the documented identity of the rulers
        // (docs/rulers.md) comes from the scenario when the save is read, for the
        // rulers whose name is still the scenario's (see head_from and the characters).
        if (root["state"].contains("characters"))
            for (json& c : root["state"]["characters"]) c.erase("portrait");
        format = 8;
        root["meta"]["format"] = 8;
    }
    if (format == 8) {
        // 8 -> 9: internal politics (docs/politics/README.md). Empty here: install_politics
        // builds the institutions of such a save from its campaign and its courts.
        root["state"]["politics"] = json::object();
        format = 9;
        root["meta"]["format"] = 9;
    }
    if (format == 9) {
        // 9 -> 10: national currencies (docs/currency.md). None here: install_currencies
        // builds them from the campaign and converts, once, the treasuries, loans and
        // payments that such a save holds in ducati di conto.
        format = 10;
        root["meta"]["format"] = 10;
    }
    if (format == 10) {
        // 10 -> 11: goods and regional markets (docs/goods.md). None here: install_goods
        // builds the markets and the starting stocks of such a save from its provinces.
        format = 11;
        root["meta"]["format"] = 11;
    }
    if (format == 11) {
        // 11 -> 12: trade network between markets (docs/trade.md). None here:
        // install_goods with trade rules builds it from the markets and the map.
        format = 12;
        root["meta"]["format"] = 12;
    }
    if (format == 12) {
        // 12 -> 13: merchants, loans between parties, supply contracts (docs/merchants.md).
        // None here: install_merchants creates the houses and guilds of such a save.
        format = 13;
        root["meta"]["format"] = 13;
    }
    if (format == 13) {
        // 13 -> 14: trade policy (docs/trade_policy.md): duties, concessions. None here:
        // such a save had no duties; its trade treaties are in the treaties already.
        format = 14;
        root["meta"]["format"] = 14;
    }
    if (format == 14) {
        // 14 -> 15 (docs/economy_integration.md): goods' prices and the carriage were multiplied by
        // 20 in the rules. A save keeps its prices, link costs and contract prices: the same
        // factor, so its markets go on from where they were. Crises: none yet (built monthly).
        constexpr std::int64_t kScale = 20;
        json& st = root["state"];
        if (st.contains("goods") && st["goods"].is_object()) {
            json& goods = st["goods"];
            if (goods.contains("markets"))
                for (auto& [id, m] : goods["markets"].items())
                    if (m.contains("goods"))
                        for (auto& [g, a] : m["goods"].items())
                            if (a.is_array() && !a.empty()) a[0] = a[0].get<std::int64_t>() * kScale;
            if (goods.contains("links"))
                for (auto& [id, l] : goods["links"].items())
                    if (l.contains("cost")) l["cost"] = l["cost"].get<std::int64_t>() * kScale;
            if (goods.contains("contracts"))
                for (auto& [id, k] : goods["contracts"].items())
                    if (k.contains("price")) k["price"] = k["price"].get<std::int64_t>() * kScale;
        }
        format = 15;
        root["meta"]["format"] = 15;
    }
    if (format == 15) {
        // 15 -> 16 (P0.3, docs/audit/ECONOMY_REBALANCING_REPORT.md): last month's accounts gain the
        // collection of the taxes and the upkeep of the development. Absent here: read as 0, the
        // next month's accounts compute them. The states' private economies (P0.3.2) are absent
        // too: install_goods starts them from the treasuries, once, as for a new game.
        format = 16;
        root["meta"]["format"] = 16;
    }
    if (format == 16) {
        // 16 -> 17 (P1.1, docs/military.md): sieges of the capitals, the armies' supply, the starting
        // armies of the scenario. Such a save has no siege (capitals could not be besieged), its
        // armies are supplied until the next close of the month, and its armies are its own: the
        // starting armies count as raised (state.starting_armies_raised absent = true), never again.
        format = 17;
        root["meta"]["format"] = 17;
    }
    if (format == 17) {
        // 17 -> 18 (P1.2.1, docs/military.md "Pace e occupazioni"): whom a province controlled in play
        // was taken from, read from its last change of control in the province history (to its
        // controller: from that holder, from the owner when ""). Without such a change the control is
        // the scenario's (or its record was lost): none, as for the data. What the peaces of a format
        // 17 game left without a war (a third state's province kept by the enemy of its occupier, a
        // liberation going on after the peace) is ended once here, as the peace now ends it.
        json& st = root["state"];
        const auto at_war_json = [&](const std::string& x, const std::string& y) {
            if (x.empty() || y.empty() || x == y || !st.contains("relations")) return false;
            for (const json& r : st["relations"])
                if (r.value("type", "") == "war" && ((r.value("a", "") == x && r.value("b", "") == y) || (r.value("a", "") == y && r.value("b", "") == x)))
                    return true;
            return false;
        };
        json taken = json::object();
        if (st.contains("provinces") && st["provinces"].is_object())
            for (auto& [id, p] : st["provinces"].items()) {
                const std::string controller = p.value("controller", ""), owner = p.value("owner", "");
                if (controller.empty() || controller == owner || !st.contains("province_history") || !st["province_history"].contains(id)) continue;
                const json changes = st["province_history"][id].value("changes", json::array());
                for (auto c = changes.rbegin(); c != changes.rend(); ++c) {
                    if (c->value("kind", "") != "controller") continue;
                    if (c->value("to", "") == controller) {
                        const std::string from = c->value("from", "").empty() ? owner : c->value("from", "");
                        if (at_war_json(controller, owner) || at_war_json(controller, from)) taken[id] = from;
                        else p["controller"] = "";  // kept by the old peace with no war: back to its owner
                    }
                    break;
                }
            }
        st["taken_from"] = taken;
        if (st.contains("occupations") && st["occupations"].is_object() && st.contains("provinces")) {
            json kept = json::object();
            for (const auto& [id, o] : st["occupations"].items()) {
                if (!st["provinces"].contains(id)) continue;
                const json& p = st["provinces"][id];
                const std::string tag = o.value("tag", ""), owner = p.value("owner", ""), controller = p.value("controller", "");
                const std::string holder = controller.empty() ? owner : controller;
                const bool occupation = holder != tag && at_war_json(tag, holder);
                const bool liberation = owner == tag && !controller.empty() && controller != tag && at_war_json(tag, controller);
                if (!owner.empty() && (occupation || liberation)) kept[id] = o;
            }
            st["occupations"] = kept;
        }
        format = 18;
        root["meta"]["format"] = 18;
    }
    if (format == 18) {
        // 18 -> 19 (P1.2.4, docs/military.md "Liberazione"): an owner freeing its own capital besieged
        // it until now. Such a siege becomes the liberation it is: no garrison, no progress; its days
        // stay (the 30 days of a liberation count from its start).
        json& st = root["state"];
        if (st.contains("occupations") && st["occupations"].is_object() && st.contains("provinces"))
            for (auto& [id, o] : st["occupations"].items())
                if (o.value("fortified", false) && st["provinces"].contains(id) && st["provinces"][id].value("owner", "") == o.value("tag", "")) {
                    o["fortified"] = false;
                    o["progress"] = 0;
                }
        format = 19;
        root["meta"]["format"] = 19;
    }
    if (format == 19) {
        // 19 -> 20 (E4.1): the share of a leg done. Absent means none: the march counts its days as before.
        format = 20;
        root["meta"]["format"] = 20;
    }
    if (format == 20) {
        // 20 -> 21 (E4.2): the fatigue of an army and the pace of its order. Absent means none: fresh, at the ordinary pace.
        format = 21;
        root["meta"]["format"] = 21;
    }
    if (format == 21) {
        // 21 -> 22 (E4.3): exposure of an army and losses by cause. Absent means none: an army out of the cold.
        format = 22;
        root["meta"]["format"] = 22;
    }
    if (format == 22) {
        // 22 -> 23 (E4.4): quarters and preparation of an army, what the states owe for their campaigns. Absent means none.
        format = 23;
        root["meta"]["format"] = 23;
    }
    if (format == 23) {
        // 23 -> 24 (E4.4.1): the day of an army's last preparation. Absent means none.
        format = 24;
        root["meta"]["format"] = 24;
    }
    if (format == 24) {
        // 24 -> 25 (E4.5): why wars were begun, treaties at work, the armies of peace, hurt cities, crowns and prisoners. Absent means none.
        format = 25;
        root["meta"]["format"] = 25;
    }
    if (format == 25) {
        // 25 -> 26 (E4.5.1): how far each war has worn its sides, unions of crowns, contested thrones. Absent means none.
        format = 26;
        root["meta"]["format"] = 26;
    }
    if (format == 26) {
        // 26 -> 27 (GUI phase 2.13): the kind of save and its name come from the label the file already has ("automatico",
        // "script", "manuale", or a name given by a script); the time played was not recorded (-1). The integrity field
        // stays empty: a file written before it existed cannot be checked, and is not refused for that.
        json& m = root["meta"];
        const std::string label = m.value("label", std::string());
        m["kind"] = label == "automatico" ? "auto" : label == "script" ? "script" : "manual";
        m["name"] = (label == "automatico" || label == "manuale" || label == "script") ? std::string() : label;
        m["play_seconds"] = -1;
        m["integrity"] = "";
        format = 27;
        m["format"] = 27;
    }
    if (format == kSaveFormat) return true;
    error = "formato " + std::to_string(format) + (format > kSaveFormat ? ": scritto da una versione più recente di AETERNUM" : ": non riconosciuto");
    return false;
}

// SHA-256 of the save's content with the integrity field empty: the same text whether computed on the state about to
// be written or on the file read back (the JSON is compact, keys sorted, numbers in their shortest exact form).
std::string content_digest(json root) {
    root["meta"]["integrity"] = "";
    return provinces::sha256_hex(root.dump());
}

struct Opened {
    json root;
    SaveMeta meta;
};

// Opens a save and checks it as far as it can be checked without rebuilding the world, in this order: readable, JSON,
// a save, a known format, its integrity (format 27 on), migrated in memory to the current format, the fields every
// save has, and (with `root_dir`) its scenario. The file is only read.
std::optional<Opened> open_save(const fs::path& file, const fs::path& root_dir, SaveProblem& problem, std::string& detail) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        problem = SaveProblem::Unreadable;
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    json root = json::parse(buffer.str(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        problem = SaveProblem::Damaged;
        return std::nullopt;
    }
    if (root.value("$format", std::string{}) != kFormatName || !root.contains("meta") || !root["meta"].is_object() || !root.contains("state") ||
        !root["state"].is_object()) {
        problem = SaveProblem::NotASave;
        return std::nullopt;
    }
    const json& m = root["meta"];
    if (!m.contains("format") || !m["format"].is_number_integer()) {
        problem = SaveProblem::MissingFields;
        detail = "manca la versione del formato";
        return std::nullopt;
    }
    int format = m["format"].get<int>();
    const int original = format;
    if (format > kSaveFormat) {
        problem = SaveProblem::NewerFormat;
        detail = "formato " + std::to_string(format) + ", questa versione legge fino al " + std::to_string(kSaveFormat);
        return std::nullopt;
    }
    if (format < 1) {
        problem = SaveProblem::UnknownFormat;
        detail = "formato " + std::to_string(format);
        return std::nullopt;
    }
    if (format >= 27) {
        const std::string stored = m.value("integrity", std::string());
        if (stored.empty()) {
            problem = SaveProblem::IntegrityFailed;
            detail = "manca il codice di controllo";
            return std::nullopt;
        }
        if (content_digest(root) != stored) {
            problem = SaveProblem::IntegrityFailed;
            return std::nullopt;
        }
    }
    std::string error;
    if (!migrate(root, format, error)) {
        problem = SaveProblem::UnknownFormat;
        detail = error;
        return std::nullopt;
    }
    Opened out;
    try {
        out.meta = meta_from(root["meta"]);
    } catch (const std::exception&) {
        problem = SaveProblem::MissingFields;
        detail = "metadati danneggiati";
        return std::nullopt;
    }
    out.meta.migrated_from = original != kSaveFormat ? original : 0;
    if (out.meta.scenario.empty() || !parse_date(out.meta.game_date)) {
        problem = SaveProblem::MissingFields;
        detail = out.meta.scenario.empty() ? "manca lo scenario" : "manca la data di gioco";
        return std::nullopt;
    }
    if (!root_dir.empty() && !fs::exists(root_dir / "data/campaigns" / out.meta.scenario / "campaign.json")) {
        problem = SaveProblem::MissingScenario;
        detail = "scenario «" + out.meta.scenario + "»";
        return std::nullopt;
    }
    out.root = std::move(root);
    problem = SaveProblem::None;
    return out;
}

std::string problem_text(SaveProblem problem, const std::string& detail) {
    return describe_problem(problem) + (detail.empty() ? std::string() : " (" + detail + ")");
}

save_testing::Fault g_fault = save_testing::Fault::None;

std::FILE* open_for_writing(const fs::path& p) {
#if defined(_WIN32)
    return _wfopen(p.c_str(), L"wb");
#else
    return std::fopen(p.c_str(), "wb");
#endif
}

bool flush_to_disk(std::FILE* f) {
    if (std::fflush(f) != 0) return false;
#if defined(_WIN32)
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}

// The atomic, verified write (save.hpp). Every failure says what happened and removes the temporary file; the file in
// place, if any, is not touched before the last step.
bool write_text_atomic(const fs::path& file, const std::string& text, std::string& error) {
    const save_testing::Fault fault = g_fault;
    g_fault = save_testing::Fault::None;
    std::error_code ec;
    const fs::path dir = file.parent_path().empty() ? fs::path(".") : file.parent_path();
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir)) {
        error = "la cartella dei salvataggi non è accessibile: " + utf8(dir) + (ec ? " (" + ec.message() + ")" : std::string());
        return false;
    }
    fs::path tmp = file;
    tmp += ".tmp";
    errno = 0;
    std::FILE* out = nullptr;
    if (fault == save_testing::Fault::Denied) errno = EACCES;
    else out = open_for_writing(tmp);
    if (out == nullptr) {
        const int e = errno;
        error = e == EACCES || e == EPERM ? "permessi insufficienti per scrivere nella cartella dei salvataggi (" + utf8(dir) + ")"
                : e == ENOSPC             ? std::string("spazio insufficiente sul disco")
                                          : "impossibile creare " + utf8(tmp) + " (" + std::strerror(e) + ")";
        return false;
    }
    const std::size_t want = fault == save_testing::Fault::DiskFull ? text.size() / 2 : text.size();
    bool ok = std::fwrite(text.data(), 1, want, out) == text.size();
    int e = errno;
    if (fault == save_testing::Fault::DiskFull) e = ENOSPC;
    if (fault == save_testing::Fault::Interrupted) ok = false, e = EIO;
    if (ok && !flush_to_disk(out)) ok = false, e = errno;
    if (std::fclose(out) != 0 && ok) ok = false, e = errno;
    if (!ok) {
        fs::remove(tmp, ec);
        error = e == ENOSPC ? std::string("spazio insufficiente sul disco: la partita non è stata salvata")
                            : std::string("scrittura interrotta (") + std::strerror(e) + "): la partita non è stata salvata";
        return false;
    }
    // Read back what the disk holds before anything replaces the previous save.
    {
        std::ifstream back(tmp, std::ios::binary);
        std::ostringstream read;
        read << back.rdbuf();
        if (!back || read.str() != text) {
            back.close();
            fs::remove(tmp, ec);
            error = "verifica non riuscita: il file scritto non coincide con la partita, che non è stata salvata";
            return false;
        }
    }
    if (fs::exists(file)) {
        fs::path bak = file;
        bak += ".bak";
        fs::copy_file(file, bak, fs::copy_options::overwrite_existing, ec);  // the previous save survives as .bak
    }
    ec.clear();
    if (fault == save_testing::Fault::Rename) ec = std::make_error_code(std::errc::permission_denied);
    else fs::rename(tmp, file, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(tmp, ignored);
        error = "impossibile sostituire " + utf8(file.filename()) + " (" + ec.message() + "): il salvataggio precedente non è stato toccato";
        return false;
    }
    return true;
}

}  // namespace

std::optional<std::string> save_text(const Simulation& simulation, SaveMeta meta, std::string& error) {
    const GameState& s = simulation.state();
    meta.format = kSaveFormat;
    meta.scenario = s.scenario;
    meta.player = s.player;
    if (const world::Nation* n = s.campaign.nation(s.player)) meta.player_name = n->name;
    meta.game_date = format_iso(s.date());
    meta.saved_at = now_utc();
    meta.seed = s.seed;
    meta.checksum = simulation.checksum();

    json provinces = json::object();
    for (const auto& [id, p] : s.campaign.provinces) provinces[id] = {{"owner", p.owner}, {"controller", p.controller}};
    json nations = json::object();
    for (const world::Nation& n : s.campaign.nations) {
        nations[n.tag] = {{"ruler", n.ruler}, {"head", head_json(n.head)}};
        // Phase 1.2: a treaty can move a capital (war_peace.cpp). Absent in older saves of this format: the scenario's stays.
        nations[n.tag]["capital"] = n.capital;
        nations[n.tag]["capital_name"] = n.capital_name;
        nations[n.tag]["capital_note"] = n.capital_note;
    }
    json relations = json::array();
    for (const world::Relation& r : s.campaign.relations)
        relations.push_back({{"type", r.type}, {"a", r.a}, {"b", r.b}, {"since", r.since}, {"status", r.status}, {"confidence", r.confidence}, {"notes", r.notes}});
    json schedule = json::array();
    for (const ScheduledEvent& e : s.schedule)
        schedule.push_back({{"id", e.id}, {"day", e.day}, {"priority", e.priority}, {"kind", e.kind}, {"key", e.key}, {"subject", e.subject}, {"text", e.text}, {"source", e.source}});
    json log = json::array();
    for (const LogEntry& l : s.log) log.push_back({{"day", l.day}, {"kind", l.kind}, {"subject", l.subject}, {"text", l.text}});
    json econ_provinces = json::object();
    for (const auto& [id, p] : s.provinces) econ_provinces[id] = {p.development, p.coastal, p.supply_permille};
    json currencies = json::object();
    for (const auto& [id, c] : s.currencies) {
        json rates = json::array();
        for (const auto& [day, rate] : c.rates) rates.push_back({day, rate});
        currencies[id] = {{"issuer", c.issuer},       {"name", c.name},
                          {"plural", c.plural},       {"symbol", c.symbol},
                          {"unit", c.unit},           {"standard", c.standard},
                          {"metal", c.metal},         {"fine_mg", c.fine_mg},
                          {"valuation", c.valuation}, {"status", c.status},
                          {"sources", c.sources},     {"notes", c.notes},
                          {"intrinsic_micro", c.intrinsic_micro},
                          {"rate_micro", c.rate_micro},
                          {"credibility", c.credibility},
                          {"credibility_start", c.credibility_start},
                          {"price_level", c.price_level},
                          {"seigniorage", c.seigniorage},
                          {"rate_updated", c.rate_updated},
                          {"rates", rates}};
    }
    json countries = json::object();
    for (const auto& [tag, c] : s.countries) {
        const Ledger& l = c.last_month;
        json history = json::array();
        for (const MonthRecord& m : c.history) history.push_back({m.day, m.treasury, m.income, m.expenses});
        countries[tag] = {{"currency", c.currency},
                          {"treasury", c.treasury},
                          {"loans", c.loans},
                          {"tax_level", c.tax_level},
                          {"stability", c.stability},
                          {"bankruptcies", c.bankruptcies},
                          {"credit_until", c.credit_until},
                          {"last_month", {l.tax, l.production, l.court, l.administration, l.interest, l.military, l.reinforcement, l.collection, l.upkeep, l.uncollected, l.campaign, l.war}},
                          {"history", history},
                          {"trade_balance", c.trade_balance},
                          {"customs", c.customs},
                          {"customs_base", c.customs_base},
                          {"imports_year", c.imports_year},
                          {"exports_year", c.exports_year},
                          {"private_money", c.private_money},
                          {"private_start", c.private_start}};
    }
    // Land forces (format 4, docs/military.md): the route of an order is derived
    // and rebuilt on the first day after loading.
    json armies = json::array();
    for (const auto& [id, a] : s.armies) {
        json regiments = json::array();
        for (const Regiment& r : a.regiments)
            regiments.push_back({{"id", r.id},
                                 {"type", r.type},
                                 {"men", r.men},
                                 {"max_men", r.max_men},
                                 {"morale", r.morale},
                                 {"max_morale", r.max_morale},
                                 {"experience", r.experience},
                                 {"km_per_day", r.km_per_day}});
        armies.push_back({{"id", a.id},
                          {"owner", a.owner},
                          {"province", a.province},
                          {"regiments", regiments},
                          {"km_per_day", a.km_per_day},
                          {"destination", a.order.destination},
                          {"next", a.order.next},
                          {"days_marched", a.order.days_marched},
                          {"leg_progress", a.order.leg_progress},
                          {"pace", static_cast<int>(a.order.pace)},
                          {"fatigue", a.fatigue.level},
                          {"march_days", a.fatigue.march_days},
                          {"rest_days", a.fatigue.rest_days},
                          {"exposure", {{"cold", a.exposure.cold},
                                        {"heat", a.exposure.heat},
                                        {"cold_rest", a.exposure.cold_rest},
                                        {"heat_rest", a.exposure.heat_rest},
                                        {"month_ppm", a.exposure.month_ppm},
                                        {"month_men", a.exposure.month_men},
                                        {"last_loss_day", a.exposure.last_loss_day}}},
                          {"campaign", {{"quarters", a.campaign.quarters},
                                        {"quarters_since", a.campaign.quarters_since},
                                        {"prepared_cold", a.campaign.prepared_cold},
                                        {"prepared_heat", a.campaign.prepared_heat},
                                        {"prepared_on", a.campaign.prepared_on},
                                        {"provisions", a.campaign.provisions},
                                        {"provided", a.campaign.provided},
                                        {"wood", a.campaign.wood},
                                        {"cloth", a.campaign.cloth},
                                        {"fodder", a.campaign.fodder},
                                        {"ration_moved", a.campaign.ration_moved},
                                        {"water", a.campaign.water},
                                        {"lodging", a.campaign.lodging}}},
                          {"commander", a.commander},
                          {"battle", a.battle},
                          {"retreating", a.retreating},
                          {"arrived", a.arrived},
                          {"supply", a.supply_permille}});
    }
    const auto costs_of = [](const std::map<std::string, CampaignCosts>& all) {  // E4.4
        json out = json::object();
        for (const auto& [tag, c] : all) out[tag] = {{"fodder", c.fodder}, {"fuel", c.fuel}, {"clothing", c.clothing}, {"water", c.water}, {"logistics", c.logistics}, {"lodging", c.lodging}, {"preparation", c.preparation}};
        return out;
    };
    json losses_by_cause = json::object();
    for (const auto& [tag, l] : s.losses_by_cause) losses_by_cause[tag] = {{"battle", l.battle}, {"supply", l.supply}, {"cold", l.cold}, {"heat", l.heat}};
    json recruitments = json::array();
    for (const auto& [id, r] : s.recruitments)
        recruitments.push_back({{"id", r.id}, {"owner", r.owner}, {"province", r.province}, {"type", r.type}, {"days_left", r.days_left}, {"paid", r.paid}});
    json commanders = json::array();
    for (const auto& [id, c] : s.commanders)
        commanders.push_back({{"id", c.id},
                              {"name", c.name},
                              {"owner", c.owner},
                              {"skill", c.skill},
                              {"battles", c.battles},
                              {"army", c.army},
                              {"historical", c.historical}});
    json battles = json::array();
    for (const auto& [id, b] : s.battles)
        battles.push_back({{"id", b.id},
                           {"province", b.province},
                           {"attacker", b.attacker},
                           {"defender", b.defender},
                           {"attackers", b.attackers},
                           {"defenders", b.defenders},
                           {"start_day", b.start_day},
                           {"days", b.days},
                           {"attacker_losses", b.attacker_losses},
                           {"defender_losses", b.defender_losses},
                           {"attacker_engaged", b.attacker_engaged},
                           {"defender_engaged", b.defender_engaged}});
    json occupations = json::object();
    for (const auto& [p, o] : s.occupations) {
        occupations[p] = {{"tag", o.tag}, {"days", o.days}, {"fortified", o.fortified}, {"progress", o.progress}};
        // P1.3.2 (optional: a save without them has none of a siege's wear yet).
        if (o.progress_rest != 0) occupations[p]["progress_rest"] = o.progress_rest;
        if (o.garrison_losses != 0) occupations[p]["garrison_losses"] = o.garrison_losses;
        if (o.blockade_days != 0) occupations[p]["blockade_days"] = o.blockade_days;
        if (o.pace != 1000) occupations[p]["pace"] = o.pace;  // E4.5
        if (o.famine) occupations[p]["famine"] = true;
        if (o.wear != 1000) occupations[p]["wear"] = o.wear;
    }
    json truces = json::array();
    for (const Truce& t : s.truces) truces.push_back({{"a", t.a}, {"b", t.b}, {"until", format_iso(from_serial(t.until))}});
    json opinion_events = json::object();
    for (const auto& [k, v] : s.opinion_events) opinion_events[k] = v;
    auto day = [](int serial) { return serial == 0 ? std::string() : format_iso(from_serial(serial)); };
    json courts = json::object();
    for (const auto& [tag, c] : s.courts) courts[tag] = {{"ruler", c.ruler}, {"heir", c.heir}, {"law", c.law}, {"title", c.title}, {"reign_start", day(c.reign_start)}};
    json characters = json::array();
    for (const auto& [id, c] : s.characters)
        characters.push_back({{"id", c.id},           {"nation", c.nation}, {"given", c.given},     {"name", c.name},
                              {"dynasty", c.dynasty}, {"sex", std::string(1, c.sex)}, {"birth", day(c.birth)}, {"birth_estimated", c.birth_estimated},
                              {"death", day(c.death)}, {"traits", c.traits}, {"father", c.father}, {"historical", c.historical},
                              {"note", c.note},
                              {"identity",
                               {{"person", c.person}, {"short_name", c.short_name}, {"full_name", c.full_name}, {"birth_date", c.birth_date},
                                {"birth_calendar", c.birth_calendar}, {"religion", c.religion}, {"culture", c.culture}}}});
    json dynasties = json::array();
    for (const auto& [id, d] : s.dynasties) dynasties.push_back({{"id", d.id}, {"name", d.name}, {"nation", d.nation}, {"generated", d.generated}});
    json treaties = json::array();
    for (const Treaty& t : s.treaties) treaties.push_back({{"id", t.id}, {"type", t.type}, {"a", t.a}, {"b", t.b}, {"since", day(t.since)}, {"until", day(t.until)}});
    json proposals = json::array();
    for (const Proposal& p : s.proposals)
        proposals.push_back({{"id", p.id}, {"kind", p.kind}, {"from", p.from}, {"to", p.to}, {"day", day(p.day)}, {"expires", day(p.expires)}});
    json history = json::array();
    for (const DiploRecord& r : s.diplomatic_history) history.push_back({{"day", day(r.day)}, {"kind", r.kind}, {"a", r.a}, {"b", r.b}, {"text", r.text}});
    json province_history = json::object();
    for (const auto& [id, t] : s.province_history) {
        json changes = json::array();
        for (const ProvinceChange& c : t.changes)
            changes.push_back({{"day", day(c.day)}, {"kind", c.kind}, {"before", c.before}, {"after", c.after}, {"from", c.from}, {"to", c.to}});
        province_history[id] = {{"initial_development", t.initial_development}, {"changes", changes}};
    }
    json root = {{"$format", kFormatName},
                       {"meta", meta_json(meta)},
                       {"state",
                        {{"start", format_iso(from_serial(s.start_day))},
                         {"end", format_iso(from_serial(s.end_day))},
                         {"today", format_iso(s.date())},
                         {"next_event_id", s.next_event_id},
                         {"cancelled", s.cancelled},
                         {"fired_keys", s.fired_keys},
                         {"counters", {{"days", s.days_run}, {"months", s.months_run}, {"years", s.years_run}}},
                         {"provinces", provinces},
                         {"nations", nations},
                         {"relations", relations},
                         {"schedule", schedule},
                         {"log", log},
                         {"economy", {{"provinces", econ_provinces}, {"countries", countries}, {"currencies", currencies}, {"private_economy", s.private_economy}}},
                         {"goods", goods_json(s)},
                         {"armies", armies},
                         {"losses_by_cause", losses_by_cause},
                         {"war", json::parse(war_state_dump(s))},
                         {"campaign_due", costs_of(s.campaign_due)},
                         {"campaign_paid", costs_of(s.campaign_paid)},
                         {"next_army_id", s.next_army_id},
                         {"next_regiment_id", s.next_regiment_id},
                         {"recruitments", recruitments},
                         {"next_recruitment_id", s.next_recruitment_id},
                         {"commanders", commanders},
                         {"next_commander_id", s.next_commander_id},
                         {"starting_armies_raised", s.starting_armies_raised},
                         {"battles", battles},
                         {"next_battle_id", s.next_battle_id},
                         {"occupations", occupations},
                         {"taken_from", s.taken_from},
                         {"truces", truces},
                         {"opinion_events", opinion_events},
                         {"courts", courts},
                         {"characters", characters},
                         {"next_character_id", s.next_character_id},
                         {"dynasties", dynasties},
                         {"treaties", treaties},
                         {"next_treaty_id", s.next_treaty_id},
                         {"proposals", proposals},
                         {"next_proposal_id", s.next_proposal_id},
                         {"diplomatic_history", history},
                         {"province_history", province_history},
                         {"politics", politics_json(s)}}}};

    // Phase 1.2: a string that is not valid UTF-8 is an error to report, not an exception that takes the game down.
    std::string text;
    try {
        root["meta"]["integrity"] = content_digest(root);
        text = root.dump(1);
    } catch (const std::exception& e) {
        error = std::string("salvataggio non scritto: ") + e.what();
        return std::nullopt;
    }
    return text + "\n";
}

bool write_save_text(const std::string& text, const fs::path& file, std::string& error) { return write_text_atomic(file, text, error); }

bool write_save(const Simulation& simulation, SaveMeta meta, const fs::path& file, std::string& error) {
    const auto text = save_text(simulation, std::move(meta), error);
    return text && write_text_atomic(file, *text, error);
}

std::string describe_problem(SaveProblem problem) {
    switch (problem) {
        case SaveProblem::None: return "";
        case SaveProblem::Unreadable: return "Il file non si può aprire";
        case SaveProblem::Damaged: return "File danneggiato o incompleto: non è un JSON completo, forse la scrittura è stata interrotta";
        case SaveProblem::NotASave: return "Non è un salvataggio di AETERNUM";
        case SaveProblem::MissingFields: return "Mancano dati obbligatori del salvataggio";
        case SaveProblem::NewerFormat: return "Scritto da una versione più recente di AETERNUM: questa versione non lo apre";
        case SaveProblem::UnknownFormat: return "Versione del formato non riconosciuta";
        case SaveProblem::IntegrityFailed:
            return "Il contenuto non corrisponde al codice di controllo: il file è stato modificato o danneggiato dopo il salvataggio";
        case SaveProblem::MissingScenario: return "Lo scenario della partita non è disponibile";
    }
    return "";
}

SaveInfo read_save_info(const fs::path& file, const fs::path& root_dir) {
    SaveInfo info;
    info.path = file;
    std::string detail;
    SaveProblem problem = SaveProblem::None;
    auto opened = open_save(file, root_dir, problem, detail);
    if (!opened) {
        info.kind = problem;
        info.problem = problem_text(problem, detail);
        // What can still be read of a file that cannot be loaded (a newer format, a missing scenario) helps to recognise it.
        std::ifstream in(file, std::ios::binary);
        const json root = json::parse(in, nullptr, false);
        if (root.is_object() && root.contains("meta") && root["meta"].is_object()) {
            try {
                info.meta = meta_from(root["meta"]);
            } catch (const std::exception&) {
                info.meta = SaveMeta{};
            }
        }
        return info;
    }
    info.meta = opened->meta;
    info.loadable = true;
    return info;
}

std::vector<SaveInfo> list_saves(const fs::path& dir, const fs::path& root_dir) {
    std::vector<SaveInfo> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".json" || !it->is_regular_file(ec)) continue;
        out.push_back(read_save_info(it->path(), root_dir));
    }
    std::sort(out.begin(), out.end(), [](const SaveInfo& a, const SaveInfo& b) {
        return a.meta.saved_at != b.meta.saved_at ? a.meta.saved_at > b.meta.saved_at : a.path < b.path;
    });
    return out;
}

std::optional<Simulation> load_save(const fs::path& file, const fs::path& root_dir, std::string& error, std::vector<std::string>& warnings,
                                    SaveMeta* meta_out) {
    SaveProblem problem = SaveProblem::None;
    std::string detail;
    auto opened = open_save(file, root_dir, problem, detail);
    if (!opened) {
        error = problem_text(problem, detail);
        return std::nullopt;
    }
    try {
        const SaveMeta meta = opened->meta;
        const int original_format = meta.migrated_from != 0 ? meta.migrated_from : kSaveFormat;
        const json& st = opened->root["state"];
        geo::IssueLog log;
        auto campaign = world::load_campaign(root_dir / "data/campaigns" / meta.scenario / "campaign.json", log);
        if (!campaign || log.has_errors()) {
            error = "lo scenario «" + meta.scenario + "» del salvataggio non si carica";
            return std::nullopt;
        }
        Setup setup;
        setup.scenario = meta.scenario;
        setup.player = meta.player;
        setup.seed = meta.seed;
        setup.start = parse_date(st.value("start", ""));
        setup.end = parse_date(st.value("end", ""));
        const auto today = parse_date(st.value("today", ""));
        if (!setup.start || !setup.end || !today) {
            error = "date del salvataggio danneggiate";
            return std::nullopt;
        }
        Simulation sim(std::move(*campaign), setup);
        GameState& s = sim.state();
        s.today = to_serial(*today);
        s.next_event_id = st.value("next_event_id", std::uint64_t{1});
        s.cancelled = st.value("cancelled", std::set<std::uint64_t>{});
        s.fired_keys = st.value("fired_keys", std::set<std::string>{});
        const json& c = st["counters"];
        s.days_run = c.value("days", std::uint64_t{0});
        s.months_run = c.value("months", std::uint64_t{0});
        s.years_run = c.value("years", std::uint64_t{0});
        std::size_t unknown = 0;
        for (const auto& [id, p] : st["provinces"].items()) {
            auto it = s.campaign.provinces.find(id);
            if (it == s.campaign.provinces.end()) {
                ++unknown;
                continue;
            }
            it->second.owner = p.value("owner", "");
            it->second.controller = p.value("controller", "");
        }
        if (unknown > 0) warnings.push_back(std::to_string(unknown) + " province del salvataggio non esistono più nello scenario");
        for (const auto& [tag, n] : st["nations"].items()) {
            world::Nation* nation = nullptr;
            for (world::Nation& x : s.campaign.nations)
                if (x.tag == tag) nation = &x;
            if (!nation) {
                warnings.push_back("Stato " + tag + " del salvataggio non presente nello scenario");
                continue;
            }
            nation->ruler = n.value("ruler", "");
            head_from(n["head"], nation->head);
            if (n.contains("capital")) {
                nation->capital = n.value("capital", "");
                nation->capital_name = n.value("capital_name", "");
                nation->capital_note = n.value("capital_note", "");
            }
        }
        s.campaign.relations.clear();
        for (const json& r : st["relations"])
            s.campaign.relations.push_back({r.value("type", ""), r.value("a", ""), r.value("b", ""), r.value("since", ""), r.value("status", ""),
                                            r.value("confidence", ""), r.value("notes", "")});
        s.schedule.clear();
        for (const json& e : st["schedule"])
            s.schedule.insert({e.value("id", std::uint64_t{0}), e.value("day", 0), e.value("priority", 0), e.value("kind", ""), e.value("key", ""), e.value("subject", ""), e.value("text", ""),
                                  e.value("source", "")});
        s.log.clear();
        for (const json& l : st["log"]) s.log.push_back({l.value("day", 0), l.value("kind", ""), l.value("subject", ""), l.value("text", "")});
        if (st.contains("economy")) {
            const json& e = st["economy"];
            // Absent before format 16: install_goods starts the private economies of such a save.
            s.private_economy = e.value("private_economy", false);
            for (const auto& [id, p] : e["provinces"].items()) s.provinces[id] = ProvinceEconomy{p.at(0).get<int>(), p.at(1).get<bool>(), p.size() > 2 ? p.at(2).get<int>() : 1000};  // supply: format 11
            for (const auto& [tag, cj] : e["countries"].items()) {
                CountryEconomy& ce = s.countries[tag];
                ce.currency = cj.value("currency", std::string{});  // absent before format 10: ducati di conto
                ce.treasury = cj.value("treasury", Money{0});
                ce.loans = cj.value("loans", std::vector<Money>{});
                ce.tax_level = cj.value("tax_level", 1);
                ce.stability = cj.value("stability", std::int64_t{0});
                ce.bankruptcies = cj.value("bankruptcies", 0);
                ce.credit_until = cj.value("credit_until", 0);  // absent before phase 3.1: credit open
                ce.trade_balance = cj.value("trade_balance", Money{0});  // absent before format 11
                ce.customs = cj.value("customs", Money{0});              // absent before format 14
                ce.customs_base = cj.value("customs_base", Money{0});
                ce.imports_year = cj.value("imports_year", Money{0});  // absent before format 15
                ce.exports_year = cj.value("exports_year", Money{0});
                ce.private_money = cj.value("private_money", Money{0});  // absent before format 16 (P0.3.2)
                ce.private_start = cj.value("private_start", Money{0});
                const json& l = cj["last_month"];
                ce.last_month = Ledger{l.at(0).get<Money>(), l.at(1).get<Money>(), l.at(2).get<Money>(), l.at(3).get<Money>(), l.at(4).get<Money>(),
                                       l.size() > 5 ? l.at(5).get<Money>() : Money{0},   // military upkeep: absent before format 3
                                       l.size() > 6 ? l.at(6).get<Money>() : Money{0},   // reinforcements: absent before format 4
                                       l.size() > 7 ? l.at(7).get<Money>() : Money{0},   // collection: absent before format 16
                                       l.size() > 8 ? l.at(8).get<Money>() : Money{0},   // upkeep: absent before format 16
                                       l.size() > 9 ? l.at(9).get<Money>() : Money{0}};
                if (l.size() > 10) ce.last_month.campaign = l.at(10).get<Money>();  // E4.4: absent before format 23
                if (l.size() > 11) ce.last_month.war = l.at(11).get<Money>();       // E4.5: absent before format 25  // taxes uncollected (P0.3.3): absent before format 16
                for (const json& m : cj["history"]) ce.history.push_back({m.at(0).get<int>(), m.at(1).get<Money>(), m.at(2).get<Money>(), m.at(3).get<Money>()});
            }
            s.currencies.clear();
            const json currencies = e.value("currencies", json::object());
            for (const auto& [id, cj] : currencies.items()) {
                Currency& cur = s.currencies[id];
                cur.id = id;
                cur.issuer = cj.value("issuer", "");
                cur.name = cj.value("name", "");
                cur.plural = cj.value("plural", "");
                cur.symbol = cj.value("symbol", "");
                cur.unit = cj.value("unit", "");
                cur.standard = cj.value("standard", "");
                cur.metal = cj.value("metal", "");
                cur.fine_mg = cj.value("fine_mg", 0);
                cur.valuation = cj.value("valuation", "");
                cur.status = cj.value("status", "");
                cur.sources = cj.value("sources", std::vector<std::string>{});
                cur.notes = cj.value("notes", "");
                cur.intrinsic_micro = cj.value("intrinsic_micro", std::int64_t{1'000'000});
                // P0.3.5: read as saved; a rate that is not positive is refused by check_invariants,
                // no longer raised to 1 without a word.
                cur.rate_micro = cj.value("rate_micro", std::int64_t{1'000'000});
                cur.credibility = cj.value("credibility", 700);
                cur.credibility_start = cj.value("credibility_start", 700);
                cur.price_level = cj.value("price_level", 1000);
                cur.seigniorage = cj.value("seigniorage", 0);
                cur.rate_updated = cj.value("rate_updated", 0);
                const json rates = cj.value("rates", json::array());
                for (const json& rj : rates) cur.rates.push_back({rj.at(0).get<int>(), rj.at(1).get<std::int64_t>()});
            }
        }
        s.armies.clear();
        if (st.contains("war")) war_state_load(st["war"].dump(), s);
        for (const auto& [key, target] : {std::pair<const char*, std::map<std::string, CampaignCosts>*>{"campaign_due", &s.campaign_due}, {"campaign_paid", &s.campaign_paid}})
            if (st.contains(key))
                for (const auto& [tag, bill] : st[key].items())
                    (*target)[tag] = {bill.value("fodder", std::int64_t{0}), bill.value("fuel", std::int64_t{0}), bill.value("clothing", std::int64_t{0}), bill.value("water", std::int64_t{0}), bill.value("logistics", std::int64_t{0}), bill.value("lodging", std::int64_t{0}), bill.value("preparation", std::int64_t{0})};
        if (st.contains("losses_by_cause"))
            for (const auto& [tag, l] : st["losses_by_cause"].items())
                s.losses_by_cause[tag] = {l.value("battle", std::int64_t{0}), l.value("supply", std::int64_t{0}), l.value("cold", std::int64_t{0}), l.value("heat", std::int64_t{0})};
        for (const json& aj : st["armies"]) {
            Army a;
            a.id = aj.at("id").get<std::uint64_t>();
            a.owner = aj.at("owner").get<std::string>();
            a.province = aj.at("province").get<std::string>();
            for (const json& rj : aj.at("regiments")) {
                Regiment r;
                r.id = rj.at("id").get<std::uint64_t>();
                r.type = rj.at("type").get<std::string>();
                r.men = rj.at("men").get<int>();
                r.max_men = rj.at("max_men").get<int>();
                r.morale = rj.at("morale").get<std::int64_t>();
                r.max_morale = rj.at("max_morale").get<std::int64_t>();
                r.experience = rj.value("experience", 0);
                r.km_per_day = rj.value("km_per_day", 20.0);
                a.regiments.push_back(std::move(r));
            }
            a.km_per_day = aj.at("km_per_day").get<double>();
            a.order.destination = aj.value("destination", "");
            a.order.next = aj.value("next", "");
            a.order.days_marched = aj.value("days_marched", 0);
            a.order.leg_progress = aj.value("leg_progress", std::int64_t{0});
            a.order.pace = static_cast<MarchPace>(std::clamp(aj.value("pace", 0), 0, 2));
            a.fatigue.level = std::clamp(aj.value("fatigue", 0), 0, kFatigueMax);
            a.fatigue.march_days = std::max(0, aj.value("march_days", 0));
            a.fatigue.rest_days = std::max(0, aj.value("rest_days", 0));
            if (aj.contains("campaign")) {
                const json& x = aj["campaign"];
                a.campaign.quarters = x.value("quarters", false);
                a.campaign.quarters_since = x.value("quarters_since", 0);
                a.campaign.prepared_cold = std::clamp(x.value("prepared_cold", 0), 0, 1000);
                a.campaign.prepared_heat = std::clamp(x.value("prepared_heat", 0), 0, 1000);
                a.campaign.prepared_on = x.value("prepared_on", kNotPrepared);
                a.campaign.provisions = std::max<std::int64_t>(0, x.value("provisions", std::int64_t{0}));
                a.campaign.provided = std::clamp(x.value("provided", 1000), 0, 1000);
                a.campaign.wood = x.value("wood", std::int64_t{0});
                a.campaign.cloth = x.value("cloth", std::int64_t{0});
                a.campaign.fodder = x.value("fodder", std::int64_t{0});
                a.campaign.ration_moved = x.value("ration_moved", std::int64_t{0});
                a.campaign.water = x.value("water", std::int64_t{0});
                a.campaign.lodging = x.value("lodging", std::int64_t{0});
            }
            if (aj.contains("exposure")) {
                const json& x = aj["exposure"];
                a.exposure.cold = std::clamp(x.value("cold", 0), 0, kExposureMax);
                a.exposure.heat = std::clamp(x.value("heat", 0), 0, kExposureMax);
                a.exposure.cold_rest = std::max<std::int64_t>(0, x.value("cold_rest", std::int64_t{0}));
                a.exposure.heat_rest = std::max<std::int64_t>(0, x.value("heat_rest", std::int64_t{0}));
                a.exposure.month_ppm = std::max(0, x.value("month_ppm", 0));
                a.exposure.month_men = std::max(0, x.value("month_men", 0));
                a.exposure.last_loss_day = x.value("last_loss_day", 0);
            }
            a.commander = aj.value("commander", std::uint64_t{0});
            a.battle = aj.value("battle", std::uint64_t{0});
            a.retreating = aj.value("retreating", false);
            a.arrived = aj.value("arrived", 0);
            a.supply_permille = aj.value("supply", 1000);  // absent before format 17: supplied until the next close of the month
            s.armies.emplace(a.id, std::move(a));
        }
        s.next_army_id = st.value("next_army_id", std::uint64_t{1});
        s.next_regiment_id = st.value("next_regiment_id", std::uint64_t{1});
        s.recruitments.clear();
        if (st.contains("recruitments"))
            for (const json& rj : st["recruitments"]) {
                Recruitment r{rj.at("id").get<std::uint64_t>(), rj.at("owner").get<std::string>(), rj.at("province").get<std::string>(),
                              rj.at("type").get<std::string>(), rj.at("days_left").get<int>(), rj.at("paid").get<Money>()};
                s.recruitments.emplace(r.id, std::move(r));
            }
        s.next_recruitment_id = st.value("next_recruitment_id", std::uint64_t{1});
        s.commanders.clear();
        if (st.contains("commanders"))
            for (const json& kj : st["commanders"]) {
                Commander k;
                k.id = kj.at("id").get<std::uint64_t>();
                k.name = kj.at("name").get<std::string>();
                k.owner = kj.at("owner").get<std::string>();
                k.skill = kj.at("skill").get<int>();
                k.battles = kj.value("battles", 0);
                k.army = kj.value("army", std::uint64_t{0});
                k.historical = kj.value("historical", false);
                s.commanders.emplace(k.id, std::move(k));
            }
        s.next_commander_id = st.value("next_commander_id", std::uint64_t{1});
        s.battles.clear();
        if (st.contains("battles"))
            for (const json& bj : st["battles"]) {
                Battle b;
                b.id = bj.at("id").get<std::uint64_t>();
                b.province = bj.at("province").get<std::string>();
                b.attacker = bj.at("attacker").get<std::string>();
                b.defender = bj.at("defender").get<std::string>();
                b.attackers = bj.at("attackers").get<std::vector<std::uint64_t>>();
                b.defenders = bj.at("defenders").get<std::vector<std::uint64_t>>();
                b.start_day = bj.at("start_day").get<int>();
                b.days = bj.at("days").get<int>();
                b.attacker_losses = bj.value("attacker_losses", 0);
                b.defender_losses = bj.value("defender_losses", 0);
                // Men engaged (optional, after P1.2.9): a save without them gets the men of its armies
                // now and those already lost, once the armies are read (below).
                b.attacker_engaged = bj.value("attacker_engaged", -1);
                b.defender_engaged = bj.value("defender_engaged", -1);
                s.battles.emplace(b.id, std::move(b));
            }
        for (auto& [bid, b] : s.battles) {  // the armies are read above
            auto present = [&](const std::vector<std::uint64_t>& ids) {
                int men = 0;
                for (const std::uint64_t id : ids)
                    if (const auto a = s.armies.find(id); a != s.armies.end()) men += a->second.men();
                return men;
            };
            if (b.attacker_engaged < 0) b.attacker_engaged = present(b.attackers) + b.attacker_losses;
            if (b.defender_engaged < 0) b.defender_engaged = present(b.defenders) + b.defender_losses;
        }
        s.next_battle_id = st.value("next_battle_id", std::uint64_t{1});
        s.occupations.clear();
        if (st.contains("occupations"))
            for (const auto& [p, oj] : st["occupations"].items())
                s.occupations[p] = {oj.at("tag").get<std::string>(), oj.at("days").get<int>(), oj.value("fortified", false), oj.value("progress", 0),  // sieges: format 17
                                    oj.value("progress_rest", 0), oj.value("garrison_losses", 0), oj.value("blockade_days", 0), oj.value("pace", 1000), oj.value("famine", false), oj.value("wear", 1000)};                 // P1.3.2
        s.taken_from.clear();  // format 18 (P1.2.1)
        if (st.contains("taken_from") && st["taken_from"].is_object())
            for (const auto& [p, from] : st["taken_from"].items()) s.taken_from[p] = from.get<std::string>();
        // Format 17 (P1.1): absent before, a campaign whose armies are its own (no starting armies raised again).
        s.starting_armies_raised = st.value("starting_armies_raised", true);
        s.truces.clear();
        if (st.contains("truces"))
            for (const json& t : st["truces"]) {
                const auto until = parse_date(t.at("until").get<std::string>());
                if (!until) throw std::runtime_error("tregua con una data non valida");
                s.truces.push_back({t.at("a").get<std::string>(), t.at("b").get<std::string>(), to_serial(*until)});
            }
        s.opinion_events.clear();
        if (st.contains("opinion_events"))
            for (const auto& [k, v] : st["opinion_events"].items()) s.opinion_events[k] = v.get<int>();
        auto serial = [](const json& v) {
            const std::string text = v.is_string() ? v.get<std::string>() : std::string();
            if (text.empty()) return 0;
            const auto d = parse_date(text);
            if (!d) throw std::runtime_error("data non valida: " + text);
            return to_serial(*d);
        };
        s.courts.clear();
        if (st.contains("courts"))
            for (const auto& [tag, cj] : st["courts"].items())
                s.courts[tag] = Court{cj.at("ruler").get<std::uint64_t>(), cj.at("heir").get<std::uint64_t>(), cj.at("law").get<std::string>(), cj.value("title", ""),
                                      serial(cj.value("reign_start", json("")))};
        s.characters.clear();
        if (st.contains("characters"))
            for (const json& cj : st["characters"]) {
                Character x;
                x.id = cj.at("id").get<std::uint64_t>();
                x.nation = cj.at("nation").get<std::string>();
                x.given = cj.value("given", "");
                x.name = cj.at("name").get<std::string>();
                x.dynasty = cj.value("dynasty", "");
                const std::string sex = cj.value("sex", "m");
                x.sex = sex.empty() ? 'm' : sex[0];
                x.birth = serial(cj.at("birth"));
                x.birth_estimated = cj.value("birth_estimated", false);
                x.death = serial(cj.value("death", json("")));
                x.traits = cj.value("traits", std::vector<std::string>{});
                x.father = cj.value("father", std::uint64_t{0});
                x.historical = cj.value("historical", false);
                x.note = cj.value("note", "");
                if (cj.contains("identity")) {
                    const json& i = cj["identity"];
                    x.person = i.value("person", "");
                    x.short_name = i.value("short_name", "");
                    x.full_name = i.value("full_name", "");
                    x.birth_date = i.value("birth_date", "");
                    x.birth_calendar = i.value("birth_calendar", "");
                    x.religion = i.value("religion", "");
                    x.culture = i.value("culture", "");
                } else if (const world::Nation* n = s.campaign.nation(x.nation); x.historical && n && n->head.name == x.name) {
                    // A save before format 8: the documented identity of the same ruler, from the scenario.
                    x.person = n->head.wikidata;
                    x.short_name = n->head.short_name;
                    x.full_name = n->head.full_name;
                    x.birth_date = n->head.birth;
                    x.birth_calendar = n->head.birth_calendar;
                    x.religion = n->head.religion;
                    x.culture = n->head.culture;
                }
                s.characters[x.id] = std::move(x);
            }
        s.next_character_id = st.value("next_character_id", std::uint64_t{1});
        s.dynasties.clear();
        if (st.contains("dynasties"))
            for (const json& d : st["dynasties"])
                s.dynasties[d.at("id").get<std::string>()] = Dynasty{d.at("id").get<std::string>(), d.value("name", ""), d.value("nation", ""), d.value("generated", false)};
        s.treaties.clear();
        if (st.contains("treaties"))
            for (const json& t : st["treaties"])
                s.treaties.push_back({t.at("id").get<std::uint64_t>(), t.at("type").get<std::string>(), t.at("a").get<std::string>(), t.at("b").get<std::string>(),
                                      serial(t.value("since", json(""))), serial(t.value("until", json("")))});
        s.next_treaty_id = st.value("next_treaty_id", std::uint64_t{1});
        s.proposals.clear();
        if (st.contains("proposals"))
            for (const json& p : st["proposals"])
                s.proposals.push_back({p.at("id").get<std::uint64_t>(), p.at("kind").get<std::string>(), p.at("from").get<std::string>(), p.at("to").get<std::string>(),
                                       serial(p.at("day")), serial(p.at("expires"))});
        s.next_proposal_id = st.value("next_proposal_id", std::uint64_t{1});
        s.diplomatic_history.clear();
        if (st.contains("diplomatic_history"))
            for (const json& r : st["diplomatic_history"])
                s.diplomatic_history.push_back({serial(r.at("day")), r.value("kind", ""), r.value("a", ""), r.value("b", ""), r.value("text", "")});
        s.province_history.clear();
        if (st.contains("province_history") && st["province_history"].is_object())
            for (const auto& [id, t] : st["province_history"].items()) {
                ProvinceTimeline& line = s.province_history[id];
                line.initial_development = t.value("initial_development", -1);
                if (t.contains("changes"))
                    for (const json& ch : t["changes"])
                        line.changes.push_back({serial(ch.at("day")), ch.value("kind", ""), ch.value("before", 0), ch.value("after", 0), ch.value("from", ""), ch.value("to", "")});
            }
        const json politics = st.value("politics", json::object());
        politics_from(politics, s);
        const json goods = st.value("goods", json::object());
        goods_from(goods, s);
        // P0.3.5: a save whose values break the invariants of the state (negative stocks or
        // private money, zero rates, ids that point nowhere, ...) is refused, never repaired.
        if (const std::vector<std::string> broken = check_invariants(s, 5); !broken.empty()) {
            error = "salvataggio non valido: " + broken.front() + (broken.size() > 1 ? " (e altri " + std::to_string(broken.size() - 1) + ")" : "");
            return std::nullopt;
        }
        if (original_format != kSaveFormat)
            warnings.push_back("salvataggio convertito dal formato " + std::to_string(original_format) + " al formato " + std::to_string(kSaveFormat));
        else if (sim.checksum() != meta.checksum)
            warnings.push_back("lo stato ricostruito non coincide con quello salvato (scenario modificato dopo il salvataggio?)");
        if (meta_out) *meta_out = meta;
        return sim;
    } catch (const std::exception& e) {
        error = std::string("salvataggio danneggiato: ") + e.what();
        return std::nullopt;
    }
}

}  // namespace aeternum::sim

namespace aeternum::sim::save_testing {
void inject_write_fault(Fault fault) { g_fault = fault; }
}  // namespace aeternum::sim::save_testing
