// The left column of the map (phase 2.8, docs/interface.md): the campaign journal, the selected army and the battle or
// siege in view with the wars of the state played, one under the other, drawn with the components of src/ui. They
// replace the native panels of draw_journal, draw_army_panel and draw_war_panel; what they show and what their buttons
// do is unchanged: the journal reads the inbox of the messages (game::MessageInbox), the army's buttons call
// run_army_action, the war panel follows selected_battle_ and selected_siege_ as before.

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

#include "app/application.hpp"
#include "game/war_overview.hpp"
#include "sim/rebels.hpp"
#include "ui/components.hpp"

namespace aeternum::app {

namespace {

std::string thousands(std::int64_t n) {
    std::string s = std::to_string(n < 0 ? -n : n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), ".");
    return (n < 0 ? "-" : "") + s;
}

std::string percent(int permille) { return std::to_string(permille / 10) + " %"; }

ui::Rgba nation_colour(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c != nullptr ? c->nation(tag) : nullptr;
    return n != nullptr ? ui::Rgba{n->color[0], n->color[1], n->color[2], 255} : ui::Rgba{120, 120, 120, 255};
}

double ms_since(Uint64 t0) { return static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); }

}  // namespace

// --- rows: what the army and war panels show, measured then drawn with the same arithmetic ------------------------------

float Application::layout_rows(const std::vector<PanelRow>& rows, const ui::Rect& area, float offset, bool draw, std::string& clicked) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float sm = t.size("font.sm"), lh = c.line_height(ui::Face::Ui, sm), gap = t.size("space.2");
    const float head_size = t.size("font.md"), head_lh = c.line_height(ui::Face::UiBold, head_size);
    const float emblem_w = 27, emblem_h = 18;
    float y = area.y - offset;
    const auto visible = [&](float y0, float h) { return y0 + h >= area.y && y0 <= area.y + area.h; };
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const PanelRow& r = rows[i];
        if (r.heading) {
            y += i == 0 ? 0.0f : gap;
            // Phase 2.10: the heading whole, wrapped beside its emblem (a long name on a narrow column is never cut).
            const float text_x = r.emblem_tag.empty() ? 0.0f : emblem_w + gap;
            const std::vector<std::string> head_lines = c.wrap(ui::Face::UiBold, head_size, r.text, area.w - text_x);
            const float text_h = head_lh * static_cast<float>(head_lines.size());
            const float h = std::max(text_h, r.emblem_tag.empty() ? 0.0f : emblem_h + 4);
            if (draw && visible(y, h)) {
                if (!r.emblem_tag.empty()) draw_column_emblem(r.emblem_tag, ui::Rect{area.x, y + (std::min(h, head_lh) - emblem_h) * 0.5f, emblem_w, emblem_h});
                float ly = y + (h - text_h) * 0.5f;
                for (const std::string& l : head_lines) {
                    c.text(ui::Face::UiBold, head_size, l, area.x + text_x, c.centred_baseline(ui::Face::UiBold, head_size, ly, head_lh), t.color(r.tone));
                    ly += head_lh;
                }
            }
            y += h + t.size("space.1");
            if (draw && visible(y - 2, 1)) c.fill(ui::Rect{area.x, y - 2, area.w, 1}, t.color("line.subtle"));
            continue;
        }
        const auto lines = r.text.empty() ? std::vector<std::string>{} : c.wrap(ui::Face::Ui, sm, r.text, area.w);  // a link alone: no empty line above it
        const float text_h = lh * static_cast<float>(lines.size());
        const float bar_h = r.bar >= 0 ? 8.0f : 0.0f;
        const float link_h = r.link_id.empty() ? 0.0f : t.size("control.compact") + t.size("space.1");
        const float h = text_h + bar_h + link_h + t.size("space.1");
        if (draw && visible(y, text_h + bar_h)) {
            float ly = y;
            for (const std::string& l : lines) {
                c.text(ui::Face::Ui, sm, l, area.x, c.centred_baseline(ui::Face::Ui, sm, ly, lh), t.color(r.tone));
                ly += lh;
            }
            if (r.bar >= 0) {
                const ui::Rect track{area.x, ly + 1, area.w, 5};
                c.fill(track, t.color("surface.sunken"), 2);
                c.fill(ui::Rect{track.x, track.y, track.w * std::clamp(r.bar, 0.0f, 1.0f), track.h}, r.bar_color, 2);
                ly += bar_h;
            }
        }
        if (draw && !r.link_id.empty()) {  // in view or not: Tab reaches it (clipped by the scroll area)
            const float ly = y + text_h + bar_h;
            {
                ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
                o.icon = "nav.next";
                o.description = r.link_description;
                const float bw = std::min(area.w, c.text_width(ui::Face::UiBold, sm, r.link_label) + 2 * t.size("space.2") + t.size("icon.sm") + gap);
                if (ui::button(c, r.link_id, r.link_label, ui::Rect{area.x, ly + 2, bw, t.size("control.compact")}, o)) clicked = r.link_id;
            }
        }
        y += h;
    }
    return y + offset - area.y;
}

void Application::draw_column_emblem(const std::string& tag, const ui::Rect& r) {
    ui::Context& c = *ui_;
    c.fill(ui::Rect{r.x - 1, r.y - 1, r.w + 2, r.h + 2}, ui_theme_.color("line.subtle"));
    // Phase 2.12.1: the documented symbol, or the provisional mark when there is none.
    if (const EmblemTexture* image = state_mark(tag, false); image != nullptr && image->texture != 0) {
        if (const ui::Rgba plate = symbol_plate(tag); plate.a > 0) c.fill(r, plate);  // phase 2.12.2
        c.image(image->texture, r);
        return;
    }
    c.fill(r, nation_colour(campaign_, tag));  // its colour until the emblem is decoded
}

// --- the army ----------------------------------------------------------------------------------------------------------

std::optional<Application::ArmyPanelModel> Application::army_panel_model() const {
    if (!sim_ || !movement_graph_) return std::nullopt;
    const sim::GameState& st = sim_->state();
    const auto it = st.armies.find(selected_army_);
    if (it == st.armies.end()) return std::nullopt;
    const sim::Army& a = it->second;
    ArmyPanelModel m;
    const bool mine = a.owner == st.player;
    const world::Nation* owner = campaign_ ? campaign_->nation(a.owner) : nullptr;
    m.title = "Esercito " + std::to_string(a.id);
    const std::string rebels = sim::rebel_side_name(st, a.owner);  // ED-3.2: an army of a revolt has no state of its own
    m.subtitle = (owner ? owner->name + " · " : rebels.empty() ? std::string{} : "Ribelli: " + rebels + " · ") + thousands(a.men()) + " uomini";
    m.owner = a.owner;
    auto& rows = m.rows;
    const auto row = [&](std::string text, const char* tone) { rows.push_back(PanelRow{std::move(text), tone}); };
    row("Si trova a: " + province_name(a.province), "text.primary");
    // Composition by type: regiments, men over full strength, average morale.
    struct Group {
        int regiments = 0, men = 0, max_men = 0;
        std::int64_t morale = 0, max_morale = 0;
    };
    std::map<std::string, Group> groups;
    for (const sim::Regiment& r : a.regiments) {
        Group& g = groups[r.type];
        ++g.regiments;
        g.men += r.men;
        g.max_men += r.max_men;
        g.morale += r.morale;
        g.max_morale += r.max_morale;
    }
    for (const auto& [type, g] : groups) {
        const sim::UnitType* u = military_rules_ ? military_rules_->unit(type) : nullptr;
        const int morale = g.max_morale > 0 ? static_cast<int>(g.morale * 100 / g.max_morale) : 0;
        row((u ? u->name : type) + " ×" + std::to_string(g.regiments) + ": " + std::to_string(g.men) + "/" + std::to_string(g.max_men) + " uomini, morale " +
                std::to_string(morale) + "%",
            morale < 40 ? "status.warning" : "text.primary");
    }
    if (economy_rules_) {
        sim::Money upkeep = 0;
        for (const sim::Regiment& r : a.regiments)
            if (const auto* u = economy_rules_->unit(r.type)) upkeep += u->upkeep_monthly;
        row("Mantenimento " + sim::format_money(upkeep) + " ducati al mese", "text.secondary");
    }
    if (const auto c = st.commanders.find(a.commander); c != st.commanders.end())
        row("Comandante: " + c->second.name + ", abilità " + std::to_string(c->second.skill) + ", " + std::to_string(c->second.battles) + " battaglie", "text.primary");
    else
        row("Nessun comandante", "text.secondary");
    if (a.battle != 0) {
        if (const auto b = st.battles.find(a.battle); b != st.battles.end()) {
            const std::string other = b->second.attacker == a.owner ? b->second.defender : b->second.attacker;
            const world::Nation* n = campaign_ ? campaign_->nation(other) : nullptr;
            const std::string foe = sim::rebel_side_name(st, other);
            row("In battaglia contro " + (n ? n->name : foe.empty() ? other : foe) + ", giorno " + std::to_string(b->second.days) + "; perdite " +
                    std::to_string(b->second.attacker == a.owner ? b->second.attacker_losses : b->second.defender_losses),
                "status.warning");
        }
    } else if (a.retreating) {
        row("In ritirata verso " + province_name(a.order.destination), "status.warning");
    } else if (a.moving() && military_rules_) {
        row((a.order.pace == sim::MarchPace::Rest ? "In sosta, diretto a: " : a.order.pace == sim::MarchPace::Forced ? "Marcia forzata verso: " : "In marcia verso: ") +
                province_name(a.order.destination),
            "text.primary");
        const int days = sim::days_to_arrival(st, *military_rules_, *movement_graph_, a);
        if (days >= 0)
            row("Arrivo previsto tra " + std::to_string(days) + (days == 1 ? " giorno" : " giorni") + ", il " + sim::format_it(sim::from_serial(st.today + days)), "text.gold");
    } else {
        row("Fermo, nessun ordine", "text.secondary");
    }
    if (military_rules_ && sim::fatigue_active(*military_rules_, *movement_graph_))
        row("Fatica " + std::to_string(a.fatigue.level / 1000) + "/100; velocità " +
                std::to_string(sim::fatigue_speed_permille(military_rules_->fatigue, a.fatigue.level,
                                                           a.order.pace == sim::MarchPace::Forced ? sim::MarchPace::Forced : sim::MarchPace::Ordinary) /
                               10) +
                " %; recupero del morale " + std::to_string(sim::fatigue_morale_permille(military_rules_->fatigue, a.fatigue.level) / 10) + " %",
            a.fatigue.level >= military_rules_->fatigue.slow_from ? "status.warning" : "text.secondary");
    if (military_rules_ && sim::campaign_active(*military_rules_, *movement_graph_)) {
        const sim::ArmyCampaignView v = sim::army_campaign_view(st, economy_rules_ ? &*economy_rules_ : nullptr, *military_rules_, *movement_graph_, a);
        row("Costi del mese: paga " + sim::format_money(v.pay) + ", campagna " + sim::format_money(v.monthly.total()) + " (combustibile " + sim::format_money(v.monthly.fuel) +
                ", vestiario " + sim::format_money(v.monthly.clothing) + ", foraggio " + sim::format_money(v.monthly.fodder) + ", acqua " + sim::format_money(v.monthly.water) +
                ", trasporti " + sim::format_money(v.monthly.logistics) + ", quartieri " + sim::format_money(v.monthly.lodging) + ")",
            "text.secondary");
        row("Minima " + std::to_string(v.thermal.low / 10) + " °C, massima " + std::to_string(v.thermal.high / 10) + " °C; pascolo " + std::to_string(v.pasture / 10) +
                " %; ricevuto il mese scorso " + std::to_string(a.campaign.provided / 10) + " %" +
                (a.campaign.quarters ? "; nei quartieri, spazio per il " + std::to_string(v.lodged / 10) + " %" : "") + "; preparazione: freddo " +
                std::to_string(a.campaign.prepared_cold / 10) + " %, caldo " + std::to_string(a.campaign.prepared_heat / 10) + " %",
            "text.secondary");
    }
    if (military_rules_ && sim::exposure_active(*military_rules_, *movement_graph_) && (a.exposure.cold > 0 || a.exposure.heat > 0))
        row("Esposizione: freddo " + std::to_string(a.exposure.cold / 1000) + "/100, caldo " + std::to_string(a.exposure.heat / 1000) + "/100",
            a.exposure.cold >= military_rules_->exposure.cold_ramp_from || a.exposure.heat >= military_rules_->exposure.heat_ramp_from ? "status.warning" : "text.secondary");
    if (!route_preview_to_.empty()) {
        if (route_preview_.found)
            row("Percorso proposto verso " + province_name(route_preview_to_) + ": " + std::to_string(route_preview_.provinces.size() - 1) + " province, " +
                    std::to_string(route_preview_.days) + " giorni; Invio o clic destro di nuovo per confermare",
                "status.info");
        else
            row("Nessun percorso verso " + province_name(route_preview_to_) + ": " + route_preview_.reason, "status.warning");
    }
    row(mine ? "Clic destro su una provincia: percorso · Esc: annulla" : "Esercito di un altro Stato: nessun ordine possibile", "text.secondary");
    // P1: the armies a click picked as one group on the map; each can be selected from here (mouse or Tab).
    if (selected_group_.size() > 1 && std::find(selected_group_.begin(), selected_group_.end(), a.id) != selected_group_.end()) {
        PanelRow head("Insieme sulla mappa: " + std::to_string(selected_group_.size()) + " eserciti", "text.primary");
        head.heading = true;
        rows.push_back(std::move(head));
        for (const std::uint64_t id : selected_group_) {
            const auto other = st.armies.find(id);
            if (other == st.armies.end()) continue;
            PanelRow r("Esercito " + std::to_string(id) + " · " + thousands(other->second.men()) + " uomini · " + province_name(other->second.province) +
                           (id == a.id ? " (questo)" : ""),
                       id == a.id ? "text.gold" : "text.secondary");
            if (id != a.id) {
                r.link_id = "army.pick." + std::to_string(id);
                r.link_label = "Seleziona";
                r.link_description = "Seleziona l'esercito " + std::to_string(id) + " e apre il suo pannello.";
            }
            rows.push_back(std::move(r));
        }
    }

    // Buttons (the player's armies): what is possible is computed by the same checks as the actions.
    if (mine) {
        auto& b = m.buttons;
        std::uint64_t partner = 0;
        for (const auto& [oid, o] : st.armies)
            if (oid != a.id && o.owner == a.owner && o.province == a.province && o.battle == 0 && !o.retreating) partner = oid;
        std::uint64_t free = 0;
        for (const auto& [cid, c] : st.commanders)
            if (c.owner == a.owner && c.army == 0) free = cid;
        const std::string busy = a.battle != 0 ? "l'esercito sta combattendo" : a.retreating ? "l'esercito è in ritirata" : "";
        b.push_back({"split", "Dividi", !busy.empty() ? busy : a.regiments.size() < 2 ? "serve almeno due reggimenti" : "", "Separa metà dei reggimenti in un nuovo esercito.", ""});
        b.push_back({"merge", "Unisci", !busy.empty() ? busy : partner == 0 ? "nessun altro esercito tuo in questa provincia" : "",
                     "Unisce un altro tuo esercito di questa provincia a questo.", ""});
        if (a.commander != 0) b.push_back({"commander", "Togli comandante", busy, "Il comandante torna libero.", ""});
        else b.push_back({"commander", "Assegna comandante", free == 0 ? "nessun comandante libero: assumilo dalla scheda Economia" : "", "Assegna un comandante libero.", ""});
        b.push_back({"stop", "Ferma", !busy.empty() ? busy : !a.moving() ? "l'esercito non ha ordini" : "", "Annulla l'ordine di marcia.", "army.stop"});
        if (military_rules_ && sim::fatigue_active(*military_rules_, *movement_graph_))
            b.push_back({"pace", std::string("Ritmo: ") + sim::march_pace_name(a.order.pace), !busy.empty() ? busy : !a.moving() ? "l'esercito non ha ordini" : "",
                         "Il ritmo successivo: ordinario, forzato, sosta.", ""});
        if (military_rules_ && sim::campaign_active(*military_rules_, *movement_graph_)) {
            if (a.campaign.quarters) b.push_back({"quarters", "Lascia i quartieri", busy, "L'esercito esce dai quartieri d'inverno.", ""});
            else b.push_back({"quarters", "Quartieri", sim::can_enter_quarters(st, *military_rules_, *movement_graph_, a.id).reason, "L'esercito entra nei quartieri d'inverno.", ""});
            b.push_back({"prepare_cold", "Prepara: freddo", sim::can_prepare(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Cold).reason,
                         "Equipaggiamento per il freddo.", ""});
            b.push_back({"prepare_heat", "Prepara: caldo", sim::can_prepare(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Heat).reason,
                         "Equipaggiamento per il caldo.", ""});
            b.push_back({"prepare_food", "Provviste", sim::can_prepare(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Provisions).reason,
                         "Scorte di cibo per la marcia.", ""});
        }
        b.push_back({"disband", "Sciogli", busy, "Gli uomini tornano a casa: niente più mantenimento. Non si torna indietro.", "army.disband"});
    }
    return m;
}

// --- the battle or siege, and the wars ---------------------------------------------------------------------------------

std::optional<Application::WarPanelModel> Application::war_panel_model() {
    if (!sim_ || !military_rules_) return std::nullopt;
    const sim::GameState& st = sim_->state();
    // What to show: the battle or siege clicked; else the one the selected army is in.
    std::uint64_t battle = selected_battle_;
    std::string siege = selected_siege_;
    if (battle == 0 && siege.empty())
        if (const auto a = st.armies.find(selected_army_); a != st.armies.end()) {
            if (a->second.battle != 0) battle = a->second.battle;
            else if (const auto o = st.occupations.find(a->second.province); o != st.occupations.end() && o->second.fortified && o->second.tag == a->second.owner)
                siege = a->second.province;
        }
    std::optional<game::BattleView> bv;
    std::string ended_winner;
    bool ended = false;
    if (battle != 0) {
        bv = game::battle_view(st, *military_rules_, battle);
        if (!bv)
            if (const auto a = aftermath_.find(battle); a != aftermath_.end()) {
                bv = a->second.last;
                ended = true;
                ended_winner = a->second.winner;
            }
    }
    std::optional<sim::SiegeView> sv;
    if (!bv && !siege.empty()) sv = sim::siege_view(st, *military_rules_, siege);
    if (!bv && !sv) {
        if (!selected_siege_.empty()) selected_siege_.clear();  // the siege is over
        return std::nullopt;
    }
    const auto nation_name = [&](const std::string& tag) {
        const world::Nation* n = campaign_ ? campaign_->nation(tag) : nullptr;
        return n ? n->name : tag;
    };
    WarPanelModel m;
    auto& rows = m.rows;
    const auto row = [&](std::string text, const char* tone) { rows.push_back(PanelRow{std::move(text), tone}); };
    if (bv) {
        const game::BattleView& b = *bv;
        m.title = "Battaglia di " + province_name(b.province);
        m.subtitle = ended ? "Conclusa" + (ended_winner.empty() ? std::string{} : ": vince " + nation_name(ended_winner))
                           : "Giorno " + std::to_string(b.day) + " di " + std::to_string(b.max_days) + " al massimo · " + game::battle_trend_text(b.trend) + " (provvisorio)";
        for (int k = 0; k < 2; ++k) {
            const game::BattleSide& s = k == 0 ? b.attacker : b.defender;
            PanelRow head{nation_name(s.tag) + (k == 0 ? " · attaccante" : " · difensore"), "text.primary"};
            head.heading = true;
            head.emblem_tag = s.tag;
            rows.push_back(head);
            row(k == 0 ? "È arrivato dopo." : "Teneva il campo.", "text.secondary");
            row(s.commander != 0 ? "Comandante: " + s.commander_name + ", abilità " + std::to_string(s.commander_skill) : "Nessun comandante",
                s.commander != 0 ? "text.primary" : "text.secondary");
            row("Uomini impegnati: " + thousands(s.engaged) + " · presenti: " + thousands(s.men), "text.primary");
            row("Perdite: " + thousands(s.losses), s.losses > 0 ? "status.danger" : "text.primary");
            PanelRow morale{"Morale " + std::to_string(s.morale_permille / 10) + "%", s.morale_permille < 300 ? "status.danger" : "text.primary"};
            morale.bar = static_cast<float>(s.morale_permille) / 1000.0f;
            morale.bar_color = nation_colour(campaign_, s.tag);
            rows.push_back(morale);
        }
    } else {
        const sim::SiegeView& v = *sv;
        m.title = "Assedio di " + province_name(v.province);
        // Phase 2.10: no subtitle: the phase and the progress are the rows below (with the bar), the two sides their headings;
        // a subtitle only repeated them, and was cut on a narrow column.
        m.subtitle.clear();
        PanelRow besieger{nation_name(v.besieger) + " · assedia", "text.primary"};
        besieger.heading = true;
        besieger.emblem_tag = v.besieger;
        rows.push_back(besieger);
        PanelRow holder{nation_name(v.holder) + " · difende", "text.primary"};
        holder.heading = true;
        holder.emblem_tag = v.holder;
        rows.push_back(holder);
        const bool idle = v.phase == sim::SiegePhase::Stalled || v.phase == sim::SiegePhase::Suspended;
        row(std::string("Fase: ") + sim::siege_phase_name(v.phase), idle ? "status.danger" : "text.primary");
        PanelRow progress{"Avanzamento " + std::to_string(v.progress / 10) + "% dopo " + std::to_string(v.days) + (v.days == 1 ? " giorno" : " giorni"), "text.primary"};
        progress.bar = static_cast<float>(v.progress) / 1000.0f;
        progress.bar_color = nation_colour(campaign_, v.besieger);
        rows.push_back(progress);
        row("Guarnigione: " + thousands(v.garrison) + " uomini · assedianti: " + thousands(v.besiegers) + " (" + std::to_string(v.armies) +
                (v.armies == 1 ? " esercito)" : " eserciti)"),
            v.besiegers < v.garrison ? "status.danger" : "text.primary");
        row("Rifornimenti degli assedianti: " + std::to_string(v.supply_permille / 10) + "%" + (v.supply_permille < 1000 ? " (l'assedio rallenta)" : ""),
            v.supply_permille < 1000 ? "status.danger" : "text.primary");
        row(v.days_left >= 0 ? "Al ritmo di oggi la città cade tra " + std::to_string(v.days_left) + (v.days_left == 1 ? " giorno" : " giorni") + ", il " +
                                   sim::format_it(sim::from_serial(st.today + v.days_left))
                             : "Nessun progresso finché la situazione non cambia",
            v.days_left >= 0 ? "text.gold" : "status.danger");
        row("Una capitale si prende solo con l'assedio; le altre province dopo " + std::to_string(military_rules_->occupation_days) + " giorni senza nemici",
            "text.secondary");
    }
    // The wars of the state played: sides, goal, score of the game, occupations and sieges (game::war_fronts).
    const std::vector<game::WarFront> fronts = game::war_fronts(st, *military_rules_, st.player);
    if (!fronts.empty()) {
        PanelRow head{"Le tue guerre (" + std::to_string(fronts.size()) + ")", "text.gold"};
        head.heading = true;
        rows.push_back(head);
        for (const game::WarFront& f : fronts) {
            PanelRow name{f.enemy_name, "text.primary"};
            name.heading = true;
            name.emblem_tag = f.enemy;
            rows.push_back(name);
            if (f.recorded) {
                std::string goal = "Obiettivo: " + f.goal;
                if (f.declared_known) {
                    goal += f.we_began ? " (dichiarata da te" : " (dichiarata da " + f.enemy_name;
                    if (f.start > 0) goal += ", il " + sim::format_it(sim::from_serial(f.start));
                    goal += ")";
                } else {
                    goal += " · guerra dello scenario: chi l'ha dichiarata e quando non è registrato";
                }
                if (!f.for_state_name.empty()) goal += " · per " + f.for_state_name;
                PanelRow g{goal, "text.primary"};
                if (f.goal_progress >= 0) {
                    g.text += " · raggiunto " + percent(f.goal_progress);
                    g.bar = static_cast<float>(f.goal_progress) / 1000.0f;
                    g.bar_color = ui_theme_.color("accent.gold");
                }
                rows.push_back(g);
                row("Battaglie vinte: tu " + std::to_string(f.our_battles) + ", loro " + std::to_string(f.their_battles) + " · perdite: tue " + thousands(f.our_losses) +
                        ", loro " + thousands(f.their_losses),
                    "text.secondary");
            } else {
                row("Guerra dello scenario: obiettivo non registrato", "text.secondary");
            }
            row(std::string("Punteggio negoziale ") + (f.score > 0 ? "+" : "") + std::to_string(f.score) + " (da −100 a +100)",
                f.score < 0 ? "status.warning" : "text.primary");
            row("Occupi " + std::to_string(f.we_occupy) + (f.we_occupy == 1 ? " provincia" : " province") + " loro, ne occupano " + std::to_string(f.they_occupy) +
                    " tue · assedi: tuoi " + std::to_string(f.our_sieges) + ", loro " + std::to_string(f.their_sieges),
                f.they_occupy > f.we_occupy ? "status.warning" : "text.secondary");
            PanelRow link{"", "text.primary"};
            link.link_id = "war.open." + f.enemy;
            link.link_label = "Guerra con " + f.enemy_name;
            link.link_description = "La scheda Guerra del pannello di " + f.enemy_name + ": negoziato, proposte, corona.";
            link.link_tag = f.enemy;
            rows.push_back(link);
        }
    }
    return m;
}

// --- the column ----------------------------------------------------------------------------------------------------------

namespace {

// One surface of the column: the panel, its title and subtitle, a close button. Returns the area under the title.
struct ColumnSurface {
    ui::Rect inner;
    bool closed = false;
};

ColumnSurface column_surface(ui::Context& c, const std::string& id, const ui::Rect& r, const std::string& title, const std::string& subtitle, const std::string& close_command,
                             const std::string& close_description) {
    const ui::Theme& t = c.theme();
    ColumnSurface out;
    ui::Rect inner = ui::panel(c, id, r);
    const float title_size = t.size("font.xl"), title_h = c.line_height(ui::Face::Historic, title_size, "title");
    const float button = t.size("control.compact");
    // Phase 2.10: the title whole, on as many lines as it needs beside the close button.
    const std::vector<std::string> title_lines = c.wrap(ui::Face::Historic, title_size, title, inner.w - button - t.size("space.2"));
    const ui::Rect band = ui::take_top(inner, title_h * static_cast<float>(title_lines.size()), t.size("space.1"));
    for (std::size_t i = 0; i < title_lines.size(); ++i)
        c.text(ui::Face::Historic, title_size, title_lines[i], band.x, c.centred_baseline(ui::Face::Historic, title_size, band.y + title_h * static_cast<float>(i), title_h),
               t.color("text.gold"));
    ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
    o.command = close_command;
    o.description = close_description;
    out.closed = ui::icon_button(c, id + ".close", "action.close", ui::Rect{band.x + band.w - button, band.y + (title_h - button) * 0.5f, button, button}, o);
    if (!subtitle.empty()) {  // phase 2.10: whole, on as many lines as it needs
        const float sm = t.size("font.sm"), lh = c.line_height(ui::Face::Ui, sm);
        const std::vector<std::string> lines = c.wrap(ui::Face::Ui, sm, subtitle, inner.w);
        const ui::Rect sub = ui::take_top(inner, lh * static_cast<float>(lines.size()), t.size("space.2"));
        for (std::size_t i = 0; i < lines.size(); ++i)
            c.text(ui::Face::Ui, sm, lines[i], sub.x, c.centred_baseline(ui::Face::Ui, sm, sub.y + lh * static_cast<float>(i), lh), t.color("text.secondary"));
    }
    c.fill(ui::Rect{inner.x, inner.y - t.size("space.1"), inner.w, 1}, t.color("line.subtle"));
    out.inner = inner;
    return out;
}

// The height of a surface's top (title, its subtitle wrapped to the surface's inner width) and frame, for the content's room.
float surface_chrome(ui::Context& c, const std::string& title, const std::string& subtitle, float width) {
    const ui::Theme& t = c.theme();
    const float sm = t.size("font.sm"), inner = width - 2 * t.size("space.4");
    const float lines = subtitle.empty() ? 0.0f : static_cast<float>(c.wrap(ui::Face::Ui, sm, subtitle, inner).size());
    const float title_lines = static_cast<float>(c.wrap(ui::Face::Historic, t.size("font.xl"), title, inner - t.size("control.compact") - t.size("space.2")).size());
    return 2 * t.size("space.4") + c.line_height(ui::Face::Historic, t.size("font.xl"), "title") * title_lines + t.size("space.1") +
           (lines > 0 ? c.line_height(ui::Face::Ui, sm) * lines + t.size("space.2") : 0.0f);
}

}  // namespace

void Application::draw_left_column() {
    left_column_ms_ = 0;
    journal_box_ = army_box_ = war_box_ = chronicle_box_ = game::ScreenBox{0, 0, 0, 0};
    if (!ui_ || editing() || shell_.scene() != Scene::Map) return;
    const bool journal = journal_open_ && sim_;
    std::optional<ArmyPanelModel> army = army_panel_model();
    std::optional<WarPanelModel> war = war_panel_model();
    if (!journal && !army && !war && !(chronicle_open_ && sim_)) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float gap = t.size("space.2");
    const game::ScreenBox column = game::left_column(chrome_, gap);  // logical units (tests/test_hud_chrome.cpp)
    const float x = column.x0, top = column.y0, bottom = column.y1, width = column.x1 - column.x0;
    if (bottom - top < 120 || width < 200) return;  // nothing readable fits
    // ED-3.7: the world chronicle takes the whole column, wider than the other surfaces (chronicle_ui.cpp).
    if (chronicle_open_ && sim_) {
        const float vw = c.viewport().w;
        const float cw = std::min(vw - x - gap, std::clamp(vw * 0.58f, width, 1000.0f));
        const ui::Rect r{x, top, cw, bottom - top};
        const float s = c.scale();
        chronicle_box_ = game::ScreenBox{r.x * s, r.y * s, (r.x + r.w) * s, (r.y + r.h) * s};
        panel_blockers_.push_back(chronicle_box_);
        const ui::Layer was = c.layer();
        c.set_layer(ui::Layer::Panel);
        draw_chronicle_panel(r);
        c.set_layer(was);
        left_column_ms_ = ms_since(t0);
        return;
    }

    // The room each surface wants: its top, then its content at this width (a scroll area when it does not fit).
    const float pad = t.size("space.4"), content_w = ui::scroll_view_width(width - 2 * pad);
    std::string none;
    const auto rows_height = [&](const std::vector<PanelRow>& rows, float buttons_h) {
        return layout_rows(rows, ui::Rect{0, 0, content_w, 1e6f}, 0, false, none) + buttons_h;
    };
    struct Slot {
        int kind;  // 0 journal, 1 army, 2 war
        float want;
        float h = 0;
    };
    std::vector<Slot> slots;
    // The journal's subtitle: its counts, one short line.
    if (journal) slots.push_back({0, surface_chrome(c, "Registro della campagna", "0 messaggi", width) + journal_content_height(content_w)});
    if (army) slots.push_back({1, surface_chrome(c, army->title, army->subtitle, width) + rows_height(army->rows, army_buttons_height(*army, content_w))});
    if (war) slots.push_back({2, surface_chrome(c, war->title, war->subtitle, width) + rows_height(war->rows, 0)});
    // Each gets what it wants when everything fits; otherwise an equal share first, then the rest in order.
    std::vector<float> want;
    for (const Slot& slot : slots) want.push_back(slot.want);
    const std::vector<float> heights = game::share_column(bottom - top - gap * static_cast<float>(slots.size() - 1), want);
    for (std::size_t i = 0; i < slots.size(); ++i) slots[i].h = heights[i];
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    float y = top;
    const float s = c.scale();
    for (const Slot& slot : slots) {
        const ui::Rect r{x, y, width, slot.h};
        const game::ScreenBox box{r.x * s, r.y * s, (r.x + r.w) * s, (r.y + r.h) * s};
        panel_blockers_.push_back(box);  // map labels keep clear
        if (slot.kind == 0) {
            journal_box_ = box;
            draw_journal_panel(r);
        } else if (slot.kind == 1) {
            army_box_ = box;
            draw_army_surface(*army, r);
        } else {
            war_box_ = box;
            draw_war_surface(*war, r);
        }
        y += slot.h + gap;
    }
    c.set_layer(was);
    left_column_ms_ = ms_since(t0);
}

float Application::army_buttons_height(const ArmyPanelModel& m, float width) {
    if (m.buttons.empty()) return 0;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float bh = t.size("control.compact"), gap = t.size("space.2"), sm = t.size("font.sm");
    float x = 0, rows = 1;
    for (const ArmyButton& b : m.buttons) {
        const float bw = std::min(width, c.text_width(ui::Face::UiBold, sm, b.label) + 2 * t.size("space.3"));
        if (x > 0 && x + bw > width) {
            ++rows;
            x = 0;
        }
        x += bw + gap;
    }
    return t.size("space.3") + rows * bh + (rows - 1) * gap;
}

void Application::draw_army_surface(const ArmyPanelModel& m, const ui::Rect& r) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ColumnSurface surface = column_surface(c, "army", r, m.title, m.subtitle, "game.back", "Chiude il pannello dell'esercito (Esc).");
    if (surface.closed) {
        selected_army_ = 0;
        clear_route_preview();
        return;
    }
    const ui::Rect body = surface.inner;
    const float buttons_h = army_buttons_height(m, ui::scroll_view_width(body.w));
    std::string clicked;
    const auto lay = [&](const ui::Rect& area, float offset, bool draw) {
        float h = layout_rows(m.rows, area, offset, draw, clicked);
        if (m.buttons.empty()) return h;
        // The buttons, in rows that wrap: an action that cannot be done now is off, and says why (mouse or keyboard).
        const float bh = t.size("control.compact"), gap = t.size("space.2"), sm = t.size("font.sm");
        float bx = area.x, by = area.y - offset + h + t.size("space.3");
        for (const ArmyButton& b : m.buttons) {
            const float bw = std::min(area.w, c.text_width(ui::Face::UiBold, sm, b.label) + 2 * t.size("space.3"));
            if (bx > area.x && bx + bw > area.x + area.w) {
                bx = area.x;
                by += bh + gap;
            }
            if (draw) {  // every one, in view or not: Tab reaches it and the scroll area brings it into view (clipped)
                ui::ButtonOptions o = ui::ButtonOptions::of(b.id == "disband" ? ui::ButtonStyle::Danger : ui::ButtonStyle::Secondary);
                o.enabled = b.why.empty();
                o.reason = b.why.empty() ? std::string() : "Non possibile: " + b.why + ".";
                o.description = b.description;
                o.command = b.command;
                if (ui::button(c, "army.action." + b.id, b.label, ui::Rect{bx, by, bw, bh}, o)) clicked = "army:" + b.id;
            }
            bx += bw + gap;
        }
        return h + buttons_h;
    };
    const float content = lay(ui::Rect{body.x, body.y, ui::scroll_view_width(body.w), body.h}, 0, false);
    const ui::Scroll scroll = ui::begin_scroll(c, "army.page", body, content);
    lay(scroll.view, scroll.offset, true);
    ui::end_scroll(c, scroll);
    if (clicked.rfind("army:", 0) == 0) run_army_action(clicked.substr(5));  // the same path as before (phase 2.8)
    if (clicked.rfind("army.pick.", 0) == 0) {  // P1: another army of the group; the group stays listed
        selected_army_ = std::stoull(clicked.substr(10));
        clear_route_preview();
    }
}

void Application::draw_war_surface(const WarPanelModel& m, const ui::Rect& r) {
    ui::Context& c = *ui_;
    const ColumnSurface surface = column_surface(c, "war", r, m.title, m.subtitle, "game.back", "Chiude il pannello (Esc).");
    if (surface.closed) {
        selected_battle_ = 0;
        selected_siege_.clear();
        if (selected_army_ != 0) selected_army_ = 0;  // the panel followed the army's battle or siege
        return;
    }
    const ui::Rect body = surface.inner;
    std::string clicked;
    const float content = layout_rows(m.rows, ui::Rect{body.x, body.y, ui::scroll_view_width(body.w), body.h}, 0, false, clicked);
    const ui::Scroll scroll = ui::begin_scroll(c, "war.page", body, content);
    layout_rows(m.rows, scroll.view, scroll.offset, true, clicked);
    ui::end_scroll(c, scroll);
    if (clicked.rfind("war.open.", 0) == 0) open_nation_panel(clicked.substr(9), "Guerra");
}

// --- the legends -------------------------------------------------------------------------------------------------------

void Application::draw_legend_surface(const std::string& id, const std::string& title, const std::vector<std::string>& head, const std::vector<LegendItem>& items,
                                      const std::vector<std::string>& notes, const std::function<void()>& close) {
    legend_box_ = {0, 0, 0, 0};
    legend_rows_ = 0;
    if (!ui_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const float s = c.scale(), gap = t.size("space.2"), pad = t.size("space.3");
    const float sm = t.size("font.sm"), xs = t.size("font.xs"), lh = c.line_height(ui::Face::Ui, sm), note_lh = c.line_height(ui::Face::Ui, xs);
    const float swatch_w = 22, top_limit = chrome_.top_bar.y1 + gap, bottom = chrome_.minimap_frame.y0 - gap;
    // Above the minimap; past the left column when it is open; never over the navigation column.
    float x = chrome_.minimap_frame.x0;
    for (const game::ScreenBox& b : {journal_box_, army_box_, war_box_, province_on_right_ ? game::ScreenBox{0, 0, 0, 0} : province_box_})
        if (b.x1 > b.x0) x = std::max(x, b.x1 / s + gap);  // and past the province panel on the left (last frame's)
    const float width = std::min({380.0f, vp.w - x - gap, std::max(240.0f, vp.w * 0.32f)});
    if (width < 160 || bottom - top_limit < 80) return;
    const float text_w = ui::scroll_view_width(width - 2 * pad);
    std::vector<std::vector<std::string>> head_lines, item_lines, note_lines;
    float content = 0;
    for (const std::string& h : head) {
        head_lines.push_back(c.wrap(ui::Face::Ui, xs, h, text_w));
        content += note_lh * static_cast<float>(head_lines.back().size());
    }
    if (!head.empty()) content += t.size("space.2");
    for (const LegendItem& it : items) {
        item_lines.push_back(c.wrap(ui::Face::Ui, sm, it.label, text_w - swatch_w - gap));
        content += lh * static_cast<float>(item_lines.back().size());
    }
    if (!notes.empty()) content += t.size("space.2");
    for (const std::string& n : notes) {
        note_lines.push_back(c.wrap(ui::Face::Ui, xs, n, text_w));
        content += note_lh * static_cast<float>(note_lines.back().size());
    }
    // The title whole, on as many lines as it needs beside the close button (phase 2.9: never cut).
    const float button = t.size("control.compact"), md = t.size("font.md"), title_lh = c.line_height(ui::Face::UiBold, md);
    const std::vector<std::string> title_lines = c.wrap(ui::Face::UiBold, md, title, width - 2 * pad - button);
    const float title_h = title_lh * static_cast<float>(title_lines.size()) + t.size("space.2");
    const float h = std::min(bottom - top_limit, content + title_h + 2 * pad);
    ui::Rect r{x, bottom - h, width, h};
    if (game::overlaps({r.x, r.y, r.x + r.w, r.y + r.h}, chrome_.rail)) r.x = chrome_.rail.x1 + gap;
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    c.block(id, r);
    c.fill(r, t.color("surface.primary", 0.94f), t.size("radius.panel"));
    c.fill(ui::Rect{r.x, r.y, r.w, 1}, t.color("accent.gold"));
    for (std::size_t i = 0; i < title_lines.size(); ++i)
        c.text(ui::Face::UiBold, md, title_lines[i], r.x + pad, c.centred_baseline(ui::Face::UiBold, md, r.y + pad + title_lh * static_cast<float>(i), title_lh), t.color("text.primary"));
    ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
    o.description = "Nasconde la legenda (il pulsante «Legenda» della minimappa la riporta).";
    const bool closed = ui::icon_button(c, id + ".close", "action.close", ui::Rect{r.x + r.w - pad - button + 4, r.y + pad - 4, button, button}, o);
    legend_box_ = {r.x * s, r.y * s, (r.x + r.w) * s, (r.y + r.h) * s};
    panel_blockers_.push_back(legend_box_);
    const ui::Rect body{r.x + pad, r.y + pad + title_h, r.w - 2 * pad, r.h - 2 * pad - title_h};
    const ui::Scroll scroll = ui::begin_scroll(c, id + ".page", body, content);
    const ui::Rect& v = scroll.view;
    float y = v.y - scroll.offset;
    const auto in_view = [&](float y0, float hh) { return y0 + hh >= v.y && y0 <= v.y + v.h; };
    for (const auto& lines : head_lines)
        for (const std::string& l : lines) {
            if (in_view(y, note_lh)) c.text(ui::Face::Ui, xs, l, v.x, c.centred_baseline(ui::Face::Ui, xs, y, note_lh), t.color(&lines == &head_lines.front() ? "text.primary" : "text.secondary"));
            y += note_lh;
        }
    if (!head.empty()) y += t.size("space.2");
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float ih = lh * static_cast<float>(item_lines[i].size());
        if (in_view(y, ih)) {
            if (items[i].swatch) {
                const ui::Rect sw{v.x, y + (lh - 12) * 0.5f, swatch_w, 12};
                c.push_clip(ui::Rect{sw.x - 2, sw.y - 3, sw.w + 4, sw.h + 6});
                items[i].swatch(c, sw);
                c.pop_clip();
            }
            float ly = y;
            for (const std::string& l : item_lines[i]) {
                c.text(ui::Face::Ui, sm, l, v.x + swatch_w + gap, c.centred_baseline(ui::Face::Ui, sm, ly, lh), t.color("text.secondary"));
                ly += lh;
            }
        }
        y += ih;
        ++legend_rows_;
    }
    if (!notes.empty()) y += t.size("space.2");
    for (const auto& lines : note_lines)
        for (const std::string& l : lines) {
            if (in_view(y, note_lh)) c.text(ui::Face::Ui, xs, l, v.x, c.centred_baseline(ui::Face::Ui, xs, y, note_lh), t.color("text.secondary", 0.85f));
            y += note_lh;
        }
    ui::end_scroll(c, scroll);
    c.set_layer(was);
    if (closed && close) close();
}

// --- the journal ---------------------------------------------------------------------------------------------------------

namespace {

constexpr game::MessageFilter kFilters[] = {game::MessageFilter::All, game::MessageFilter::Unread, game::MessageFilter::Warnings, game::MessageFilter::Own,
                                            game::MessageFilter::World};

}  // namespace

const std::vector<Application::JournalRow>& Application::journal_rows(float width) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const std::vector<const game::Message*> items = inbox_.recent(game::MessageInbox::kKeep, journal_filter_);
    // The wrapped lines are kept while the same messages are shown at the same width (the read marks are read live).
    const bool same = journal_cache_.width == width && journal_cache_.scale == c.scale() && journal_cache_.filter == journal_filter_ &&
                      journal_cache_.rows.size() == items.size() && (items.empty() || journal_cache_.rows.front().key == items.front()->key) &&
                      (items.empty() || journal_cache_.rows.back().key == items.back()->key);
    if (!same) {
        journal_cache_ = JournalCache{};
        journal_cache_.width = width;
        journal_cache_.scale = c.scale();
        journal_cache_.filter = journal_filter_;
        const float sm = t.size("font.sm"), lh = c.line_height(ui::Face::Ui, sm), dh = c.line_height(ui::Face::UiBold, t.size("font.xs"));
        for (const game::Message* m : items) {
            JournalRow row;
            row.key = m->key;
            row.lines = c.wrap(ui::Face::Ui, sm, place_names_.humanize(m->notice.text), width - t.size("space.4"));  // phase 2.10: names, not ids
            const bool link = !m->notice.subject.empty() && campaign_ && campaign_->nation(m->notice.subject) != nullptr && m->notice.subject != sim_->state().player;
            row.link = link ? m->notice.subject : std::string();
            row.height = t.size("space.2") * 2 + dh + lh * static_cast<float>(row.lines.size()) + (link ? t.size("control.compact") + t.size("space.1") : 0.0f);
            journal_cache_.total += row.height;
            journal_cache_.rows.push_back(std::move(row));
        }
    }
    journal_cache_.items = items;
    return journal_cache_.rows;
}

float Application::journal_content_height(float width) {
    const ui::Theme& t = ui_theme_;
    const float filters = t.size("control.compact") + t.size("space.2");
    const auto& rows = journal_rows(width);
    return filters + (rows.empty() ? ui_->line_height(ui::Face::Ui, t.size("font.sm")) * 2 : journal_cache_.total);
}

void Application::draw_journal_panel(const ui::Rect& r) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const int unread = inbox_.unread();
    const std::string subtitle = std::to_string(inbox_.size()) + (inbox_.size() == 1 ? " messaggio" : " messaggi") + " · " +
                                 (unread == 0 ? std::string("tutti letti") : std::to_string(unread) + (unread == 1 ? " non letto" : " non letti"));
    const ColumnSurface surface = column_surface(c, "journal", r, "Registro della campagna", subtitle, "ui.journal", "Chiude il registro (J o Esc).");
    if (surface.closed) {
        journal_open_ = false;
        return;
    }
    ui::Rect body = surface.inner;
    // The filters, from what each message says (its own state, a warning, read or not); one with nothing is off.
    {
        const ui::Rect bar = ui::take_top(body, t.size("control.compact"), t.size("space.2"));
        std::vector<ui::Tab> tabs;
        int active = 0;
        for (std::size_t i = 0; i < std::size(kFilters); ++i) {
            const std::size_t n = inbox_.count(kFilters[i]);
            tabs.push_back({std::string(game::message_filter_name(kFilters[i])) + " " + std::to_string(n), n > 0 || kFilters[i] == game::MessageFilter::All,
                            "Nessun messaggio di questo tipo in questa partita."});
            if (kFilters[i] == journal_filter_) active = static_cast<int>(i);
        }
        // "Segna tutti letti" at the right of the filters.
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.enabled = unread > 0;
        o.reason = "Nessun messaggio da segnare.";
        o.description = "Segna come letti tutti i messaggi di questa sessione.";
        o.icon = "action.confirm";
        const float mark_w = t.size("control.compact");
        if (ui::icon_button(c, "journal.all_read", "action.confirm", ui::Rect{bar.x + bar.w - mark_w, bar.y, mark_w, bar.h}, o)) inbox_.mark_all_read();
        const ui::TabBarResult tr = ui::tab_bar(c, "journal.filter", tabs, active, ui::Rect{bar.x, bar.y, bar.w - mark_w - t.size("space.2"), bar.h}, "Altri");
        if (tr.clicked >= 0) journal_filter_ = kFilters[static_cast<std::size_t>(tr.clicked)];
    }
    const float view_w = ui::scroll_view_width(body.w);
    const auto& rows = journal_rows(view_w);
    const std::vector<const game::Message*>& items = journal_cache_.items;
    const float content = rows.empty() ? c.line_height(ui::Face::Ui, t.size("font.sm")) * 2 : journal_cache_.total;
    const ui::Scroll scroll = ui::begin_scroll(c, "journal.list", body, content);
    const ui::Rect& v = scroll.view;
    if (rows.empty()) {
        c.text(ui::Face::Ui, t.size("font.sm"), inbox_.size() == 0 ? "Ancora nessun avvenimento." : "Nessun messaggio con questo filtro.", v.x,
               c.centred_baseline(ui::Face::Ui, t.size("font.sm"), v.y, c.line_height(ui::Face::Ui, t.size("font.sm"))), t.color("text.secondary"));
    }
    const float sm = t.size("font.sm"), xs = t.size("font.xs"), lh = c.line_height(ui::Face::Ui, sm), dh = c.line_height(ui::Face::UiBold, xs);
    const float pad = t.size("space.2");
    float y = v.y - scroll.offset;
    std::string open_tag, read_key;
    for (std::size_t i = 0; i < rows.size() && i < items.size(); ++i) {
        const JournalRow& row = rows[i];
        const game::Message& m = *items[i];
        if (y + row.height < v.y || y > v.y + v.h) {
            // Out of view: nothing drawn, but still in the Tab order (the scroll area brings the focused row into view).
            if (c.interact("journal.row." + std::to_string(i), ui::Rect{v.x, y, v.w, row.height}, true, true).triggered()) read_key = m.key;
            y += row.height;
            continue;
        }
        {
            const std::string id = "journal.row." + std::to_string(i);
            const ui::Rect rr{v.x, y, v.w, row.height};
            const ui::Interaction in = c.interact(id, rr, true, true);
            if (in.hovered) c.fill(rr, t.color("surface.raised"), t.size("radius.control"));
            float ty = y + pad;
            // Unread: a gold mark and a bold date; a warning: its icon and the word (never colour alone).
            if (!m.read) c.fill(ui::Rect{v.x + 2, ty + dh * 0.5f - 3, 6, 6}, t.color("text.gold"));
            std::string when = sim::format_it(sim::from_serial(m.notice.day)) + " · " + game::message_category(m.notice.kind);
            if (m.notice.warning) when += " · avviso";
            if (!m.read) when += " · nuovo";
            const float tx = v.x + t.size("space.4");
            if (m.notice.warning) c.icon("status.warning", ui::Rect{v.x + v.w - 18, ty, 16, 16}, t.color("status.warning"));
            c.text(m.read ? ui::Face::Ui : ui::Face::UiBold, xs, c.ellipsize(ui::Face::UiBold, xs, when, v.w - t.size("space.4") - 22), tx,
                   c.centred_baseline(ui::Face::UiBold, xs, ty, dh), t.color(m.notice.warning ? "status.warning" : "text.secondary"));
            ty += dh;
            for (const std::string& l : row.lines) {
                c.text(ui::Face::Ui, sm, l, tx, c.centred_baseline(ui::Face::Ui, sm, ty, lh), t.color(m.read ? "text.secondary" : "text.primary"));
                ty += lh;
            }
            ui::focus_ring(c, id, rr);
            ui::TooltipContent tip;
            tip.title = when;
            tip.consequence = m.read ? std::string("Già letto.") : std::string("Un clic (o Invio) lo segna come letto.");
            c.tooltip(id, std::move(tip));
            if (in.triggered()) read_key = m.key;
            if (!row.link.empty()) {
                const world::Nation* n = campaign_->nation(row.link);
                ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
                o.icon = "nav.next";
                o.description = "Il pannello di " + n->name + ".";
                const std::string label = "Apri " + n->name;
                const float bw = std::min(v.w - t.size("space.4"), c.text_width(ui::Face::UiBold, sm, label) + 2 * t.size("space.2") + t.size("icon.sm") + pad);
                if (ui::button(c, "journal.link." + std::to_string(i), label, ui::Rect{tx, ty + t.size("space.1"), bw, t.size("control.compact")}, o)) {
                    open_tag = row.link;
                    read_key = m.key;
                }
            }
        }
        y += row.height;
    }
    ui::end_scroll(c, scroll);
    if (!read_key.empty()) inbox_.mark_read(read_key);
    if (!open_tag.empty()) open_nation_panel(open_tag, "Panoramica");
}

}  // namespace aeternum::app
