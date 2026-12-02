#include "sim/court_events.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

#define SOL_ALL_SAFETIES_ON 1
#include <sol/sol.hpp>

#include "sim/currency.hpp"
#include "sim/random.hpp"

namespace aeternum::sim {

namespace {

constexpr int kInstructionLimit = 200000;  // per call: a loop that never ends is an error, not a hang
constexpr double kMaxStability = 0.5;
constexpr int kMaxOpinion = 20;

void stop_runaway(lua_State* L, lua_Debug*) { luaL_error(L, "troppe istruzioni: lo script è stato fermato"); }

// Lua counts the instructions of every call together: setting the hook again before a
// call starts its count from zero, so the limit is the call's own.
void restart_instruction_count(lua_State* L) { lua_sethook(L, stop_runaway, LUA_MASKCOUNT, kInstructionLimit); }

struct Effect {
    enum Kind { Stability, Opinion, Log } kind;
    double points = 0;
    std::string other, text;
};



}  // namespace

struct CourtEvents::Impl {
    sol::state lua;
    // The call being made: the API's functions read and write only this, and only
    // while `call` is the number stamped on the context they are called with.
    struct Current {
        GameState* state = nullptr;
        const DiplomacyRules* diplomacy = nullptr;
        std::string tag;
        std::vector<std::string> traits;
        std::vector<Effect> effects;
        std::int64_t call = 0;  // 0: no call in progress
    } cur;
    std::int64_t next_call = 1;
    sol::table meta;  // the contexts' metatable: __index = the API
    void check(const sol::table& self) const {
        if (cur.call == 0 || self.get_or<std::int64_t>("_call", -1) != cur.call)
            throw std::runtime_error("contesto scaduto: il contesto vale solo durante la sua chiamata");
    }
    struct Event {
        std::string id;
        bool once = false;
        int cooldown_years = 0;
        sol::protected_function condition, effect;
    };
    std::vector<Event> events;
};

CourtEvents::CourtEvents() : impl_(std::make_unique<Impl>()) {}
CourtEvents::~CourtEvents() = default;
CourtEvents::CourtEvents(CourtEvents&&) noexcept = default;
CourtEvents& CourtEvents::operator=(CourtEvents&&) noexcept = default;

std::string clip_utf8(const std::string& text, std::size_t bytes) {
    if (text.size() <= bytes) return text;
    std::size_t end = bytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;  // text[end] continues a character: it goes too
    return text.substr(0, end);
}

std::optional<CourtEvents> CourtEvents::load(const std::filesystem::path& file, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = file.generic_string() + ": non trovato";
        return std::nullopt;
    }
    const std::string source((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return from_source(source, file.filename().string(), error);
}

std::optional<CourtEvents> CourtEvents::from_source(const std::string& source, const std::string& name, std::string& error) {
    CourtEvents out;
    sol::state& lua = out.impl_->lua;
    lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
    // Sandbox: nothing that reads files, loads code or draws unseeded numbers.
    for (const char* f : {"dofile", "loadfile", "load", "require", "collectgarbage", "print", "rawset", "rawget", "setmetatable", "getmetatable"}) lua[f] = sol::lua_nil;
    lua["math"]["random"] = sol::lua_nil;
    lua["math"]["randomseed"] = sol::lua_nil;
    lua_sethook(lua.lua_state(), stop_runaway, LUA_MASKCOUNT, kInstructionLimit);
    // The API, made once: methods of every context (ctx:log(...)).
    Impl* impl = out.impl_.get();
    sol::table api = lua.create_table();
    api["has_trait"] = [impl](const sol::table& self, const std::string& id) {
        impl->check(self);
        return std::find(impl->cur.traits.begin(), impl->cur.traits.end(), id) != impl->cur.traits.end();
    };
    api["opinion_of"] = [impl](const sol::table& self, const std::string& other) {
        impl->check(self);
        return impl->cur.diplomacy ? opinion(*impl->cur.state, *impl->cur.diplomacy, nullptr, impl->cur.tag, other).total : 0;
    };
    api["add_stability"] = [impl](const sol::table& self, double points) {
        impl->check(self);
        impl->cur.effects.push_back({Effect::Stability, std::clamp(points, -kMaxStability, kMaxStability), {}, {}});
    };
    api["change_opinion"] = [impl](const sol::table& self, const std::string& other, int points) {
        impl->check(self);
        impl->cur.effects.push_back({Effect::Opinion, static_cast<double>(std::clamp(points, -kMaxOpinion, kMaxOpinion)), other, {}});
    };
    api["log"] = [impl](const sol::table& self, const std::string& text) {
        impl->check(self);
        impl->cur.effects.push_back({Effect::Log, 0, {}, clip_utf8(text, 240)});
    };
    api["chance"] = [impl](const sol::table& self, int permille) {
        impl->check(self);
        Rng rng = Rng::stream(impl->cur.state->seed, "court_event:" + impl->cur.tag, impl->cur.state->today);
        return rng.range(0, 999) < permille;
    };
    impl->meta = lua.create_table();
    impl->meta["__index"] = api;
    impl->meta["__newindex"] = [](const sol::table&, const sol::object&, const sol::object&) { throw std::runtime_error("il contesto è in sola lettura"); };
    const auto loaded = lua.safe_script(source, sol::script_pass_on_error, name);
    if (!loaded.valid()) {
        const sol::error e = loaded;
        error = name + ": " + e.what();
        return std::nullopt;
    }
    const sol::object list = lua["events"];
    if (list.get_type() != sol::type::table) {
        error = name + ": manca la tabella `events`";
        return std::nullopt;
    }
    std::set<std::string> seen;
    for (const auto& [k, v] : list.as<sol::table>()) {
        if (v.get_type() != sol::type::table) {
            error = name + ": ogni evento deve essere una tabella";
            return std::nullopt;
        }
        const sol::table t = v.as<sol::table>();
        Impl::Event ev;
        ev.id = t.get_or<std::string>("id", "");
        ev.once = t.get_or("once", false);
        ev.cooldown_years = t.get_or("cooldown_years", 0);
        const sol::object c = t["condition"], f = t["effect"];
        if (ev.id.empty() || c.get_type() != sol::type::function || f.get_type() != sol::type::function) {
            error = name + ": evento senza id, condition o effect";
            return std::nullopt;
        }
        if (!seen.insert(ev.id).second) {
            error = name + ": id ripetuto " + ev.id;
            return std::nullopt;
        }
        ev.condition = c.as<sol::protected_function>();
        ev.effect = f.as<sol::protected_function>();
        out.impl_->events.push_back(std::move(ev));
    }
    return out;
}

std::vector<std::string> CourtEvents::event_ids() const {
    std::vector<std::string> ids;
    for (const auto& e : impl_->events) ids.push_back(e.id);
    return ids;
}

CourtEvents::Report CourtEvents::run(GameState& s, const DiplomacyRules* diplomacy, const DynastyRules* dynasty) {
    Report report;
    sol::state& lua = impl_->lua;
    const int year = s.date().year;
    for (const world::Nation& n : s.campaign.nations) {
        if (provinces_held(s, n.tag) == 0) continue;
        // The view of this state, read-only: values copied into a fresh table.
        sol::table ctx = lua.create_table();
        ctx["tag"] = n.tag;
        ctx["name"] = n.name;
        ctx["year"] = year;
        ctx["month"] = s.date().month;
        ctx["player"] = n.tag == s.player;
        const auto c = s.countries.find(n.tag);
        ctx["stability"] = c == s.countries.end() ? 0.0 : static_cast<double>(c->second.stability) / 1000.0;
        ctx["treasury"] = static_cast<double>(treasury_account(s, n.tag)) / 1000.0;  // ducati di conto, as the events' thresholds
        ctx["at_war"] = !enemies_of(s, n.tag).empty();
        sol::table allies = lua.create_table();
        int k = 1;
        for (const std::string& a : allies_of(s, n.tag)) allies[k++] = a;
        ctx["allies"] = allies;
        std::vector<std::string> traits;
        if (const Character* r = ruler_of(s, n.tag)) {
            sol::table t = lua.create_table();
            t["name"] = r->name;
            t["age"] = age_of(s, *r);
            t["historical"] = r->historical;
            traits = r->traits;
            ctx["ruler"] = t;
        }
        if (const Character* h = heir_of(s, n.tag)) {
            sol::table t = lua.create_table();
            t["name"] = h->name;
            t["age"] = age_of(s, *h);
            t["relation"] = relation_to_ruler(s, *h);
            ctx["heir"] = t;
        }
        Impl::Current& cur = impl_->cur;
        cur.state = &s;
        cur.diplomacy = diplomacy;
        cur.tag = n.tag;
        cur.traits = traits;
        cur.call = impl_->next_call++;
        ctx["_call"] = cur.call;
        ctx[sol::metatable_key] = impl_->meta;
        std::vector<Effect>& queued = cur.effects;
        for (const Impl::Event& ev : impl_->events) {
            const std::string once_key = "court:" + ev.id + ":" + n.tag;
            if (ev.once && s.fired_keys.count(once_key)) continue;
            if (ev.cooldown_years > 0) {
                bool recent = false;
                for (int y = year - ev.cooldown_years + 1; y <= year && !recent; ++y) recent = s.fired_keys.count(once_key + ":" + std::to_string(y)) > 0;
                if (recent) continue;
            }
            ++report.checked;
            queued.clear();
            restart_instruction_count(impl_->lua.lua_state());
            const auto ok = ev.condition(ctx);
            if (!ok.valid()) {
                const sol::error e = ok;
                report.errors.push_back(ev.id + " (" + n.tag + "): " + e.what());
                continue;
            }
            if (!ok.get<bool>()) continue;
            queued.clear();  // a condition asks for nothing
            restart_instruction_count(impl_->lua.lua_state());
            const auto done = ev.effect(ctx);
            if (!done.valid()) {
                const sol::error e = done;
                report.errors.push_back(ev.id + " (" + n.tag + "): " + e.what());
                continue;  // nothing of this call is applied
            }
            for (const Effect& f : queued) {
                if (f.kind == Effect::Stability && c != s.countries.end()) {
                    s.countries.at(n.tag).stability += static_cast<std::int64_t>(std::lround(f.points * 1000.0));
                } else if (f.kind == Effect::Opinion && diplomacy && s.campaign.nation(f.other) && f.other != n.tag) {
                    change_opinion(s, *diplomacy, f.other, n.tag, static_cast<int>(f.points));
                } else if (f.kind == Effect::Log) {
                    s.log.push_back({s.today, "court_event", n.tag, n.name + ": " + f.text});
                }
            }
            s.fired_keys.insert(ev.cooldown_years > 0 ? once_key + ":" + std::to_string(year) : once_key);
            ++report.fired;
        }
        cur.call = 0;  // a context kept by the script is dead from here on
    }
    (void)dynasty;
    return report;
}

void install_court_events(Simulation& simulation, std::shared_ptr<CourtEvents> events, std::shared_ptr<const DiplomacyRules> diplomacy,
                          std::shared_ptr<const DynastyRules> dynasty) {
    simulation.add_system("court_events", Phase::Monthly, [events, diplomacy, dynasty](GameState& s, Rng&) {
        if (!events) return;
        const CourtEvents::Report r = events->run(s, diplomacy.get(), dynasty.get());
        for (const std::string& e : r.errors) {
            // Once per event and state: a broken script does not flood the journal.
            const std::string key = "court_error:" + e.substr(0, e.find(':'));
            if (s.fired_keys.insert(key).second) s.log.push_back({s.today, "script_error", s.player, "errore nello script degli eventi di corte: " + e});
        }
    });
}

}  // namespace aeternum::sim
