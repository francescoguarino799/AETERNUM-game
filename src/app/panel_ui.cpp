// The national panel's model (docs/interface.md): game::build_state_card and the tabs added to it (economy, war,
// diplomacy, court, politics, symbol), rebuilt every frame from the campaign, and the path of its buttons. It is drawn
// by draw_state_card_ui (ui_components.cpp) since phase 2.7; the native drawing that lived here is gone.
#include <algorithm>
#include <cctype>
#include <cmath>

#include "app/application.hpp"
#include "app/style.hpp"
#include "game/court_view.hpp"
#include "game/diplomacy_card.hpp"
#include "game/emblems.hpp"
#include "game/hud.hpp"
#include "game/politics_card.hpp"
#include "game/rebellion_card.hpp"
#include "game/state_history_card.hpp"

namespace aeternum::app {

using namespace style;


bool Application::prepare_state_card(game::StateCard& card, std::vector<std::string>& titles, int& tab) {
    card_tab_title_.clear();
    if (state_.open) card_shown_ = state_;
    if (!campaign_ || !world_ || !card_shown_.province || !panel_slide_.visible()) return false;
    // Phase 2.9: the model again only when the game changed (or a quarter of a second passed); the page is laid out
    // every frame from it, so tab, scale and window size need no rebuild. Phase 2.11: by parts, the part of the tab
    // shown at once and the others spread over the frames (game::card_parts_due).
    card_parts_built_frame_ = 0;
    card_parts_ms_frame_ = 0;
    const auto since = [](Uint64 t0) { return static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); };
    if (!card_cache_on_) {
        const Uint64 t0 = SDL_GetPerformanceCounter();
        if (!build_card(card, card_shown_)) return false;
        card_model_ = card;
        card_parts_ = game::CardParts{};
        card_parts_built_frame_ = static_cast<int>(game::kCardParts);
        card_parts_ms_frame_ = since(t0);
    } else if (!card_parts_on_) {  // phase 2.11, script "card cache whole": the model of 2.9–2.10, for measuring against
        const game::CardModelKey key = card_model_key(card_shown_);
        const std::uint64_t now = SDL_GetTicksNS();
        if (card_cache_.fresh(key, now)) {
            ++card_cache_.hits;
        } else {
            const Uint64 t0 = SDL_GetPerformanceCounter();
            if (!build_card(card_model_, card_shown_)) {
                card_cache_.clear();
                return false;
            }
            card_cache_.store(key, now);
            ++card_cache_.builds;
            card_parts_built_frame_ = static_cast<int>(game::kCardParts);
            card_parts_ms_frame_ = since(t0);
        }
        card = card_model_;
        card_parts_ = game::CardParts{};
    } else {
        // The part of the tab shown, from the titles of the model shown so far.
        int visible = 0;
        if (card_parts_.built[0] && card_shown_.tab > 0) {
            int index = card_model_.is_state ? 1 : 0;
            for (const game::CardTab& t : card_model_.tabs) {
                if (index++ == card_shown_.tab) {
                    visible = game::card_part_of(card_parts_, t.title);
                    break;
                }
            }
        }
        const int built = refresh_card_parts(card_parts_, card_shown_, visible, game::CardModelCache::kMaxAgeNs, game::CardModelCache::kHiddenMaxAgeNs);
        if (built < 0) {
            card_cache_.clear();
            return false;
        }
        if (built > 0) {
            card_model_ = compose_card(card_parts_);
            ++card_cache_.builds;
        } else {
            ++card_cache_.hits;
        }
        card = card_model_;
    }
    titles.clear();
    if (card.is_state) titles.emplace_back("Panoramica");
    for (const game::CardTab& t : card.tabs) titles.push_back(t.title);
    if (titles.empty()) return false;
    if (!card_tab_request_.empty()) {
        int found = -1;
        for (std::size_t i = 0; i < titles.size(); ++i)
            if (titles[i] == card_tab_request_) found = static_cast<int>(i);
        // Phase 2.5: a tab this state does not have is said, never replaced in silence by the first one.
        if (found < 0) toast("«" + card_tab_request_ + "»: questo Stato non ha la scheda; è aperta la «" + titles.front() + "».", ui::ToastSeverity::Warning);
        state_.tab = card_shown_.tab = std::max(found, 0);
        card_tab_request_.clear();
        reset_card_scroll();
    }
    tab = std::clamp(card_shown_.tab, 0, static_cast<int>(titles.size()) - 1);
    card_tab_title_ = titles[static_cast<std::size_t>(tab)];
    return true;
}

// The card of a state or province with every tab the game adds to it (economy, war, diplomacy, court, politics,
// province, the thematic map's rows), in the panel's order. False when there is nothing to show.
namespace {

double ms_since(Uint64& t0) {
    const Uint64 now = SDL_GetPerformanceCounter();
    const double ms = static_cast<double>(now - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    t0 = now;
    return ms;
}

}  // namespace

// ED-3.2: what the rebellion system reads, from the rules of the engine (the same the installed system holds).
static sim::RebellionContext rebellion_context(const sim::EngineRules& e, const sim::MovementGraph* graph) {
    return {e.rebellion ? &*e.rebellion : nullptr, e.military ? &*e.military : nullptr, graph, e.economy ? &*e.economy : nullptr,
            e.politics ? &*e.politics : nullptr, e.dynasty.get(), e.statehood.get(), e.states ? &*e.states : nullptr};
}

// ED-3.3: what the operations on states read, from the same rules.
static sim::StateContext state_context(const sim::EngineRules& e, const sim::MovementGraph* graph) {
    return {e.states ? &*e.states : nullptr, e.statehood.get(), e.politics ? &*e.politics : nullptr, e.dynasty.get(), e.economy ? &*e.economy : nullptr,
            e.military ? &*e.military : nullptr, graph, e.rebellion ? &*e.rebellion : nullptr, e.diplomacy ? &*e.diplomacy : nullptr};
}

bool Application::build_card(game::StateCard& card, const game::StateSelection& sel) {
    if (!campaign_ || !world_ || !sel.province) return false;
    PanelProfile& pp = panel_profile_;
    pp = PanelProfile{};
    Uint64 t0 = SDL_GetPerformanceCounter();
    card = game::build_state_card(*campaign_, *world_, political_.get(), sel);
    pp.base = ms_since(t0);
    if (card.title.empty()) return false;
    const heraldry::Registry* registry = heraldry_ ? &*heraldry_ : nullptr;
    if (card.is_state) {
        game::add_symbol_section(card, registry, sim_ ? &sim_->state() : nullptr, heraldry_catalog_ ? &*heraldry_catalog_ : nullptr, engine_.statehood.get());
        if (sim_) game::add_territory_tab(card, sim_->state(), *world_);  // ED-3.5
        pp.symbol = ms_since(t0);
        if (sim_ && economy_rules_) {
            const std::string province = world_->provinces[*sel.province].id;
            game::add_economy_tab(card, sim_->state(), *economy_rules_, sim_->state().player, province, military_rules_ ? &*military_rules_ : nullptr,
                                  goods_rules_ ? &*goods_rules_ : nullptr, merchant_rules_ ? &*merchant_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr);
            pp.economy = ms_since(t0);
            if (military_rules_) game::add_war_tab(card, sim_->state(), *military_rules_, sim_->state().player, diplomacy_rules_ ? &*diplomacy_rules_ : nullptr, movement_graph_.get(), province);
            pp.war = ms_since(t0);
            if (diplomacy_rules_) game::add_diplomacy_tab(card, sim_->state(), *diplomacy_rules_, movement_graph_.get(), sim_->state().player);
            pp.diplomacy = ms_since(t0);
            if (policy_rules_ && merchant_rules_)
                game::add_trade_policy_tab(card, sim_->state(), *policy_rules_, goods_rules_ ? &*goods_rules_ : nullptr, sim_->state().player, province);
            pp.trade = ms_since(t0);
        }
        // Phase 2.7: no "Provincia" tab any more: the province panel (province_ui.cpp) shows the province, and what a
        // thematic map tells of it (its rows, the development's chart).
        if (sim_ && dynasty_rules_) game::add_court_tab(card, game::court_view(sim_->state(), *dynasty_rules_, card.tag));
        pp.court = ms_since(t0);
        if (sim_ && politics_rules_) game::add_politics_tab(card, sim_->state(), *politics_rules_, sim_->state().player, politics_focus_, engine_.statehood.get());
        if (sim_ && politics_rules_ && engine_.rebellion) game::add_rebellion_tab(card, sim_->state(), rebellion_context(engine_, movement_graph_.get()), sim_->state().player);
        if (sim_ && politics_rules_ && engine_.states) {  // ED-3.3
            const sim::StateContext sc = state_context(engine_, movement_graph_.get());
            game::add_state_history_tab(card, sim_->state(), &sc, sim_->state().player);
        }
        pp.politics = ms_since(t0);
    }
    game::order_tabs(card);
    humanize_card(card);  // phase 2.10: province names in place of their ids, once per build (the model is cached)
    pp.order = ms_since(t0);
    return true;
}

game::CardModelKey Application::card_model_key(const game::StateSelection& sel) const {
    game::CardModelKey k;
    k.session = game_session_;
    k.revision = card_revision_;
    k.province = sel.province ? static_cast<std::int64_t>(*sel.province) : -1;
    k.owner = sel.owner;
    k.focus = politics_focus_;
    k.range = static_cast<int>(history_range_);
    if (sim_) {
        k.days = sim_->state().days_run;
        k.log = sim_->state().log.size();
        k.player = sim_->state().player;
    }
    return k;
}

// Phase 2.10: every text of the card the player reads, with the provinces named (game::PlaceNames). Ids that are
// keys (actions, selections) are not touched.
void Application::humanize_card(game::StateCard& card) const {
    const auto rows = [this](std::vector<game::CardRow>& v) {
        for (game::CardRow& r : v) {
            r.label = place_names_.humanize(r.label);
            r.value = place_names_.humanize(r.value);
            r.note = place_names_.humanize(r.note);
            r.tip = place_names_.humanize(r.tip);
        }
    };
    rows(card.head.rows);
    rows(card.facts);
    rows(card.fact_notes);
    humanize_tabs(card.tabs);
    for (game::CardChart& ch : card.charts) ch.section = place_names_.humanize(ch.section);  // the charts find their section by title
}

void Application::humanize_tabs(std::vector<game::CardTab>& tabs) const {
    for (game::CardTab& tab : tabs) {
        for (game::CardSection& sec : tab.sections) {
            sec.title = place_names_.humanize(sec.title);
            for (game::CardRow& r : sec.rows) {
                r.label = place_names_.humanize(r.label);
                r.value = place_names_.humanize(r.value);
                r.note = place_names_.humanize(r.note);
                r.tip = place_names_.humanize(r.tip);
            }
        }
        for (game::CardAction& a : tab.actions) {
            a.label = place_names_.humanize(a.label);
            a.reason = place_names_.humanize(a.reason);
        }
    }
}

// --- phase 2.11: the model in parts ----------------------------------------------------------

// One part of the model, with the same calls build_card makes, in the same way (humanize at the end). The base is
// build_state_card with the symbol and diplomacy (which adds to the base's own "Diplomazia" tab); each other part adds
// its tabs to a card that has the base's header and no tabs, and keeps them.
bool Application::build_card_part(game::CardParts& parts, game::CardPart part, const game::StateSelection& sel) {
    if (!campaign_ || !world_ || !sel.province) return false;
    const std::size_t i = static_cast<std::size_t>(part);
    if (part == game::CardPart::Base) {
        game::StateCard card = game::build_state_card(*campaign_, *world_, political_.get(), sel);
        if (card.title.empty()) return false;
        if (card.is_state) {
            game::add_symbol_section(card, heraldry_ ? &*heraldry_ : nullptr, sim_ ? &sim_->state() : nullptr, heraldry_catalog_ ? &*heraldry_catalog_ : nullptr, engine_.statehood.get());
            if (sim_) game::add_territory_tab(card, sim_->state(), *world_);  // ED-3.5: with the base, as build_card
            if (sim_ && economy_rules_ && diplomacy_rules_)  // as build_card: inside its economy block
                game::add_diplomacy_tab(card, sim_->state(), *diplomacy_rules_, movement_graph_.get(), sim_->state().player);
        }
        humanize_card(card);
        parts.base = std::move(card);
    } else {
        std::vector<game::CardTab>& out = parts.tabs[i];
        out.clear();
        if (parts.base.is_state && sim_ && card_part_rules(part)) {
            game::StateCard card;  // the header fields the tabs read (tag, is_state), no tabs
            card.tag = parts.base.tag;
            card.title = parts.base.title;
            card.is_state = parts.base.is_state;
            const std::string& player = sim_->state().player;
            const std::string province = world_->provinces[*sel.province].id;
            switch (part) {
                case game::CardPart::Economy:
                    game::add_economy_tab(card, sim_->state(), *economy_rules_, player, province, military_rules_ ? &*military_rules_ : nullptr,
                                          goods_rules_ ? &*goods_rules_ : nullptr, merchant_rules_ ? &*merchant_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr,
                                          card_trade_routes());
                    break;
                case game::CardPart::War:
                    game::add_war_tab(card, sim_->state(), *military_rules_, player, diplomacy_rules_ ? &*diplomacy_rules_ : nullptr, movement_graph_.get(), province);
                    break;
                case game::CardPart::Trade:
                    game::add_trade_policy_tab(card, sim_->state(), *policy_rules_, goods_rules_ ? &*goods_rules_ : nullptr, player, province);
                    break;
                case game::CardPart::Court:
                    game::add_court_tab(card, game::court_view(sim_->state(), *dynasty_rules_, card.tag));
                    break;
                case game::CardPart::Politics:
                    game::add_politics_tab(card, sim_->state(), *politics_rules_, player, politics_focus_, engine_.statehood.get());
                    if (engine_.rebellion) game::add_rebellion_tab(card, sim_->state(), rebellion_context(engine_, movement_graph_.get()), player);  // ED-3.2
                    if (engine_.states) {  // ED-3.3
                        const sim::StateContext sc = state_context(engine_, movement_graph_.get());
                        game::add_state_history_tab(card, sim_->state(), &sc, player);
                    }
                    break;
                case game::CardPart::Base: break;
            }
            out = std::move(card.tabs);
            humanize_tabs(out);
        }
    }
    parts.built[i] = true;
    parts.stale[i] = false;
    parts.built_at[i] = SDL_GetTicksNS();
    ++parts.builds;
    return true;
}

bool Application::card_part_rules(game::CardPart part) const {
    switch (part) {
        case game::CardPart::Economy: return static_cast<bool>(economy_rules_);
        case game::CardPart::War: return economy_rules_ && military_rules_;
        case game::CardPart::Trade: return economy_rules_ && policy_rules_ && merchant_rules_;
        case game::CardPart::Court: return static_cast<bool>(dynasty_rules_);
        case game::CardPart::Politics: return static_cast<bool>(politics_rules_);
        case game::CardPart::Base: break;
    }
    return false;
}

std::vector<std::string> Application::card_part_titles(const game::CardParts& parts, game::CardPart part) const {
    if (part == game::CardPart::Base || !parts.base.is_state || !sim_ || !card_part_rules(part)) return {};
    game::StateCard card;  // the header fields the builders test
    card.tag = parts.base.tag;
    card.is_state = parts.base.is_state;
    const sim::GameState& s = sim_->state();
    bool has = false;
    const char* title = "";
    switch (part) {
        case game::CardPart::Economy: has = game::has_economy_tab(card, s), title = "Economia"; break;
        case game::CardPart::War: has = game::has_war_tab(card), title = "Guerra"; break;
        case game::CardPart::Trade: has = game::has_trade_policy_tab(card, s), title = "Commercio"; break;
        case game::CardPart::Court: has = game::has_court_tab(card, game::court_view(s, *dynasty_rules_, card.tag)), title = "Corte"; break;
        case game::CardPart::Politics: {  // "Politica", then the tabs added with it (ED-3.2 "Rivolte", ED-3.3 "Stato"): the same conditions as the builders
            std::vector<std::string> out;
            if (game::has_politics_tab(card, s)) out.emplace_back("Politica");
            if (engine_.rebellion && s.campaign.nation(card.tag)) out.emplace_back("Rivolte");
            if (engine_.states && s.campaign.nation(card.tag)) out.emplace_back("Stato");
            return out;
        }
        case game::CardPart::Base: break;
    }
    if (!has) return {};
    return {title};
}

int Application::refresh_card_parts(game::CardParts& parts, const game::StateSelection& sel, int visible, std::uint64_t max_age_ns, std::uint64_t hidden_max_age_ns) {
    const game::CardModelKey key = card_model_key(sel);
    const bool identity = !parts.built[0] || !game::same_card_identity(parts.key, key);
    if (identity) parts = game::CardParts{};
    else if (!(parts.key == key)) parts.stale.fill(true);  // the game moved on: every part, rebuilt as card_parts_due says
    parts.key = key;
    int built = 0;
    for (const game::CardPart part : game::card_parts_due(parts, visible, SDL_GetTicksNS(), max_age_ns, hidden_max_age_ns, identity)) {
        const Uint64 t0 = SDL_GetPerformanceCounter();
        if (!build_card_part(parts, part, sel)) {
            if (part == game::CardPart::Base) {
                parts.built.fill(false);
                return -1;
            }
            continue;
        }
        const double ms = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
        if (&parts == &card_parts_) {  // the panel's parts: the bench reads them as the model's time
            PanelProfile& pp = panel_profile_;
            switch (part) {
                case game::CardPart::Base: pp.base += ms; break;
                case game::CardPart::Economy: pp.economy += ms; break;
                case game::CardPart::War: pp.war += ms; break;
                case game::CardPart::Trade: pp.trade += ms; break;
                case game::CardPart::Court: pp.court += ms; break;
                case game::CardPart::Politics: pp.politics += ms; break;
            }
            ++card_parts_built_frame_;
            card_parts_ms_frame_ += ms;
        }
        ++built;
    }
    return built;
}

const sim::TradeRoutes* Application::card_trade_routes() {
    if (!sim_ || !trade_rules_) return nullptr;
    const sim::GameState& s = sim_->state();
    std::string signature = std::to_string(s.markets.size()) + "/" + std::to_string(s.trade_links.size()) + ":";
    for (const auto& [id, m] : s.markets) signature += id + ",";
    signature += "|";
    for (const auto& [id, l] : s.trade_links) signature += id + "=" + l.a + ">" + l.b + "#" + std::to_string(l.cost_micro) + (l.open ? "+;" : "-;");
    if (signature != card_routes_signature_) {
        card_routes_.rebuild(s, *trade_rules_);
        card_routes_signature_ = std::move(signature);
        ++card_routes_rebuilds_;
    }
    return &card_routes_;
}

game::StateCard Application::compose_card(const game::CardParts& parts) const {
    game::StateCard card = parts.base;
    for (std::size_t i = 1; i < game::kCardParts; ++i) card.tabs.insert(card.tabs.end(), parts.tabs[i].begin(), parts.tabs[i].end());
    game::order_tabs(card);
    return card;
}

void Application::reset_card_scroll() {
    if (ui_) ui_->state("card.page").scroll = 0;
}

void Application::run_card_button(const std::string& id) {
    ++card_revision_;  // phase 2.9: the panel's model is built again
    if (!id.empty() && id[0] == '!') {  // disabled: say what is missing
        notify("Non possibile: " + id.substr(1));
    } else if (id.rfind("view:focus:", 0) == 0) {  // a person or a family of the "Politica" tab: no game action
        politics_focus_ = id.substr(11);
        reset_card_scroll();
    } else if (id.rfind("pol:", 0) == 0 && sim_ && politics_rules_ && dynasty_rules_) {  // a political decision of the state played
        const sim::ActionResult r = sim::political_action(sim_->state(), *politics_rules_, *dynasty_rules_, sim_->state().player, id.substr(4));
        notify(r.ok ? "Fatto: " + sim_->state().polities.at(sim_->state().player).history.back().substr(11) : "Non possibile: " + r.reason);
    } else if (id.rfind("stc:", 0) == 0 && sim_ && politics_rules_ && dynasty_rules_ && engine_.statehood) {  // phase 3.1: a change of regime
        const sim::ActionResult r = sim::apply_transition(sim_->state(), *engine_.statehood, *politics_rules_, *dynasty_rules_, sim_->state().player, id.substr(4),
                                                          "decisione del governo");
        notify(r.ok ? "Fatto: cambio di regime" : "Non possibile: " + r.reason);
    } else if (id.rfind("reb:", 0) == 0 && sim_ && engine_.rebellion) {  // ED-3.2: "reb:<action>:<movement>", the government's action on a movement
        const std::string rest = id.substr(4);
        const std::size_t colon = rest.find(':');
        const std::uint64_t movement = colon == std::string::npos ? 0 : std::strtoull(rest.c_str() + colon + 1, nullptr, 10);
        const sim::ActionResult r = sim::rebel_action(sim_->state(), rebellion_context(engine_, movement_graph_.get()), sim_->state().player, movement, rest.substr(0, colon));
        notify(!r.ok ? "Non possibile: " + r.reason : r.reason.empty() ? "Fatto" : "Eseguito: " + r.reason);
        if (r.ok && mode_ == render::MapMode::Political) apply_mode(mode_);  // the hatching of revolts may change at once
    } else if (id.rfind("stf:", 0) == 0 && sim_ && engine_.states) {  // ED-3.3: independence granted, recognition given or withdrawn
        const sim::ActionResult r = game::run_state_action(sim_->state(), state_context(engine_, movement_graph_.get()), sim_->state().player, id);
        notify(!r.ok ? "Non possibile: " + r.reason : r.reason.empty() ? "Fatto" : "Fatto: " + r.reason);
        if (r.ok && mode_ == render::MapMode::Political) apply_mode(mode_);  // new borders at once
    } else if (id.rfind("chr:state:", 0) == 0) {  // ED-3.7: the chronicle of a state (no game action)
        open_chronicle(id.substr(10));
    } else if (id.rfind("view:range:", 0) == 0) {  // how much of the evolution the chart shows: no game action
        const std::string r = id.substr(11);
        history_range_ = r == "1y" ? game::HistoryRange::OneYear : (r == "10y" ? game::HistoryRange::TenYears : game::HistoryRange::Game);
    } else if (sim_ && economy_rules_) {
        const game::MarketRules market_rules{goods_rules_ ? &*goods_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr,
                                             merchant_rules_ ? &*merchant_rules_ : nullptr, policy_rules_ ? &*policy_rules_ : nullptr};
        const sim::ActionResult r = game::run_card_action(sim_->state(), *economy_rules_, sim_->state().player, id, military_rules_ ? &*military_rules_ : nullptr,
                                                          diplomacy_rules_ ? &*diplomacy_rules_ : nullptr, movement_graph_.get(), &market_rules);
        // An investment shows at once on the economic and evolution maps.
        if (r.ok && render::thematic(mode_)) refresh_thematic();
        notify(r.ok ? "Fatto: " + sim_->state().log.back().text : "Non possibile: " + r.reason);
    }
}

}  // namespace aeternum::app
