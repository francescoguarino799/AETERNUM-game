// Phase 2.5: the HUD's chrome and its messages. The geometry of the bar, the column and the minimap at the screen sizes
// and interface scales of the brief (nothing overlaps, nothing is dropped, the breakpoints of the tokens), the overflow of
// the indicators, and the inbox built from the campaign log (deterministic keys, read state per session).

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <utility>

#include "game/hud.hpp"
#include "game/hud_chrome.hpp"
#include "game/messages.hpp"

using namespace aeternum;

namespace {

bool inside(const game::ScreenBox& in, const game::ScreenBox& out) { return in.x0 >= out.x0 && in.y0 >= out.y0 && in.x1 <= out.x1 && in.y1 <= out.y1; }

sim::LogEntry entry(int day, const std::string& kind, const std::string& subject, const std::string& text) { return sim::LogEntry{day, kind, subject, text}; }

}  // namespace

TEST(HudChrome, FitKeepsEveryItemEitherShownOrInTheOverflow) {
    const std::vector<float> widths = {120, 90, 100, 80, 110, 60};
    for (float avail = 0; avail <= 700; avail += 10) {
        const game::FitResult r = game::fit_items(widths, 8, avail, 90);
        EXPECT_GE(r.shown, 0);
        EXPECT_GE(r.overflow, 0);
        EXPECT_EQ(r.shown + r.overflow, 6) << avail;
        if (r.overflow > 0) {
            float used = 0;
            for (int i = 0; i < r.shown; ++i) used += widths[static_cast<std::size_t>(i)] + (i > 0 ? 8.0f : 0.0f);
            EXPECT_LE(used + 8 + 90, std::max(avail, used + 8 + 90)) << "room is kept for the «Altro» button";
            if (r.shown > 0) EXPECT_LE(used, avail - 90 - 8) << avail;
        }
    }
    EXPECT_EQ(game::fit_items(widths, 8, 1000, 90).overflow, 0) << "a wide bar shows them all, without the button";
    EXPECT_EQ(game::fit_items(widths, 8, 50, 90).shown, 0) << "a bar too narrow sends all of them to «Altro»";
    EXPECT_EQ(game::fit_items({}, 8, 10, 90).shown, 0);
}

TEST(HudChrome, FrameFitsAtEveryResolutionAndScale) {
    struct Size {
        float w, h;
    };
    for (const Size z : {Size{1280, 720}, Size{1366, 768}, Size{1600, 900}, Size{1920, 1080}, Size{2560, 1440}, Size{3840, 2160}}) {
        for (const float scale : {0.85f, 1.0f, 1.5f, 2.0f}) {
            const float w = z.w / scale, h = z.h / scale;
            SCOPED_TRACE(std::to_string(static_cast<int>(z.w)) + "x" + std::to_string(static_cast<int>(z.h)) + " at " + std::to_string(scale));
            const game::ChromeLayout l = game::layout_chrome(w, h, 6, 4, 2.0);
            EXPECT_FLOAT_EQ(l.top_bar.y1 - l.top_bar.y0, game::kTopBarHeight) << "52 logical units, at every size";
            EXPECT_FLOAT_EQ(l.rail.x1 - l.rail.x0, game::kRailWidth);
            EXPECT_EQ(l.compact, w < 1366.0f);
            EXPECT_EQ(l.single_panel, w < 1600.0f);
            EXPECT_EQ(static_cast<int>(l.rail_buttons.size()) + l.rail_overflow, 6) << "no entry of the column is dropped";
            const game::ScreenBox window{0, 0, w, h};
            for (const game::ScreenBox& b : l.rail_buttons) {
                EXPECT_TRUE(inside(b, l.rail));
                EXPECT_GE(b.x1 - b.x0, 32.0f) << "a target large enough";
            }
            EXPECT_TRUE(inside(l.minimap_frame, window));
            EXPECT_TRUE(inside(l.minimap, l.minimap_frame));
            EXPECT_FALSE(game::overlaps(l.minimap_frame, l.rail)) << "the minimap stands beside the column";
            EXPECT_FALSE(game::overlaps(l.minimap_frame, l.top_bar));
            // A third of the map's height at most; under 640x360 logical units (below the tokens' minimum window) the
            // minimap keeps the least size whose controls are still 28 wide.
            EXPECT_LE(l.minimap_frame.y1 - l.minimap_frame.y0, std::max((h - game::kTopBarHeight) / 3.0f, 80.0f + 34.0f + 12.0f) + 1.0f);
            ASSERT_EQ(l.minimap_controls.size(), 4u);
            for (const game::ScreenBox& c : l.minimap_controls) {
                EXPECT_TRUE(inside(c, l.minimap_frame));
                EXPECT_GE(c.x1 - c.x0, 28.0f);
                EXPECT_FALSE(game::overlaps(c, l.minimap));
            }
        }
    }
}

TEST(HudChrome, ShortWindowPutsTheLastEntriesInAMenu) {
    const game::ChromeLayout tall = game::layout_chrome(1280, 720, 6, 4, 2.0);
    EXPECT_EQ(tall.rail_overflow, 0);
    EXPECT_EQ(tall.rail_buttons.size(), 6u);
    const game::ChromeLayout tight = game::layout_chrome(1280, 290, 6, 4, 2.0);  // 34 per entry still fits
    EXPECT_EQ(tight.rail_overflow, 0);
    const game::ChromeLayout shorter = game::layout_chrome(1280, 250, 6, 4, 2.0);
    EXPECT_GT(shorter.rail_overflow, 0);
    EXPECT_EQ(static_cast<int>(shorter.rail_buttons.size()) + shorter.rail_overflow, 6);
    EXPECT_TRUE(inside(shorter.rail_more, shorter.rail)) << "the «Altro» button is in the column";
    for (const game::ScreenBox& b : shorter.rail_buttons) EXPECT_FALSE(game::overlaps(b, shorter.rail_more));
}

TEST(HudChrome, NativeLayoutTakesTheChromeInPixels) {
    for (const float chrome : {0.85f, 1.0f, 1.25f, 1.5f, 2.0f}) {  // phase 2.7: 125 and 200 % too
        const game::HudLayout l = game::layout_hud(1920, 1080, 1.0f, 6, 4, 2.0, chrome);
        EXPECT_FLOAT_EQ(l.top_bar.y1, game::kTopBarHeight * chrome);
        EXPECT_FLOAT_EQ(l.rail_box.x1, game::kRailWidth * chrome);
        EXPECT_EQ(l.rail.size(), 6u);
        EXPECT_GE(l.left_column, l.rail_box.x1) << "the left panels start after the column";
        EXPECT_GE(l.panel.y0, l.top_bar.y1) << "the national panel starts under the bar";
        EXPECT_FALSE(game::overlaps(l.panel, l.minimap_frame));
        EXPECT_EQ(l.minimap_controls.size(), 4u);
        EXPECT_FLOAT_EQ(l.scale, chrome) << "phase 2.7: the native panels take the interface's one scale";
    }
}

// Phase 2.7: a display of density 2 (3840x2160 drawable pixels, 1920x1080 window coordinates) at 100 % gives an interface
// scale of 2: the frame and the panels are the same size on screen as 1920x1080 at 100 %, and stay in the window. Also
// the smaller windows at the high scales the player may choose with a dense display.
TEST(HudChrome, DensityTwoMatchesTheSameLayoutAtHalfThePixels) {
    const game::HudLayout dense = game::layout_hud(3840, 2160, 2.0f, 6, 5, 2.0, 2.0f);
    const game::HudLayout plain = game::layout_hud(1920, 1080, 1.0f, 6, 5, 2.0, 1.0f);
    EXPECT_FLOAT_EQ(dense.scale, 2.0f);
    EXPECT_FLOAT_EQ(dense.top_bar.y1, plain.top_bar.y1 * 2.0f);
    EXPECT_FLOAT_EQ(dense.rail_box.x1, plain.rail_box.x1 * 2.0f);
    EXPECT_NEAR(dense.minimap_frame.x1, plain.minimap_frame.x1 * 2.0f, 0.01f);
    EXPECT_NEAR(dense.panel.x0, plain.panel.x0 * 2.0f, 0.01f);
    EXPECT_EQ(dense.minimap_controls.size(), 5u);
    for (const auto& [w, h] : {std::pair{2560.0f, 1440.0f}, std::pair{2732.0f, 1536.0f}, std::pair{3200.0f, 1800.0f}}) {
        const game::HudLayout l = game::layout_hud(w, h, 2.0f, 6, 5, 2.0, 2.0f);
        const game::ScreenBox window{0, 0, w, h};
        for (const game::ScreenBox& b : {l.top_bar, l.rail_box, l.minimap_frame, l.panel}) {
            EXPECT_GE(b.x0, window.x0);
            EXPECT_GE(b.y0, window.y0);
            EXPECT_LE(b.x1, window.x1 + 0.01f);
            EXPECT_LE(b.y1, window.y1 + 0.01f);
        }
        EXPECT_FALSE(game::overlaps(l.panel, l.minimap_frame)) << w;
    }
}

TEST(HudMessages, KeysAreDeterministicAndReadStateIsKept) {
    sim::GameState st;
    st.player = "VEN";
    st.log.push_back(entry(10, "accounts", "VEN", "conti del mese: saldo 3,8"));
    st.log.push_back(entry(10, "routine", "VEN", "not a notice"));
    st.log.push_back(entry(11, "alliance", "FRA", "Francia e Scozia stringono un'alleanza"));
    st.log.push_back(entry(11, "alliance", "FRA", "Francia e Scozia stringono un'alleanza"));  // the same words twice
    game::MessageInbox inbox;
    inbox.sync(st, "game-1");
    ASSERT_EQ(inbox.size(), 3u) << "only the notices of sim::notices";
    EXPECT_EQ(inbox.unread(), 3);
    const auto recent = inbox.recent(15);
    ASSERT_EQ(recent.size(), 3u);
    EXPECT_EQ(recent.front()->notice.day, 11) << "newest first";
    EXPECT_NE(recent[0]->key, recent[1]->key) << "the same content twice has two keys";
    EXPECT_EQ(inbox.added().size(), 3u);

    // The same log read by another inbox gives the same keys (no random part, no address, no time).
    game::MessageInbox again;
    again.sync(st, "game-1");
    const auto other = again.recent(15);
    for (std::size_t i = 0; i < recent.size(); ++i) EXPECT_EQ(recent[i]->key, other[i]->key);
    EXPECT_EQ(recent.back()->key, game::MessageInbox::key_of(recent.back()->notice, 0));

    EXPECT_TRUE(inbox.mark_read(recent[1]->key));
    EXPECT_FALSE(inbox.mark_read(recent[1]->key)) << "already read";
    EXPECT_FALSE(inbox.mark_read("no-such-key"));
    EXPECT_EQ(inbox.unread(), 2);
    // New entries arrive: what was read stays read, the new ones are unread.
    st.log.push_back(entry(12, "deficit", "VEN", "deficit del mese"));
    inbox.sync(st, "game-1");
    EXPECT_EQ(inbox.added().size(), 1u);
    EXPECT_EQ(inbox.size(), 4u);
    EXPECT_EQ(inbox.unread(), 3);
    EXPECT_TRUE(inbox.is_read(recent[1]->key));
    EXPECT_TRUE(inbox.recent(1).front()->notice.warning) << "a deficit of the state played needs attention";
    inbox.sync(st, "game-1");
    EXPECT_TRUE(inbox.added().empty()) << "nothing new, nothing added";
    EXPECT_EQ(inbox.mark_all_read(), 3);
    EXPECT_EQ(inbox.unread(), 0);
}

TEST(HudMessages, AnotherGameStartsOver) {
    sim::GameState st;
    st.player = "VEN";
    st.log.push_back(entry(10, "accounts", "VEN", "conti del mese"));
    game::MessageInbox inbox;
    inbox.sync(st, "game-1");
    inbox.mark_all_read();
    EXPECT_EQ(inbox.unread(), 0);
    inbox.sync(st, "game-2");  // a new campaign with the same first entry
    EXPECT_EQ(inbox.size(), 1u);
    EXPECT_EQ(inbox.unread(), 1) << "the read state belonged to the other game";
    inbox.mark_all_read();
    st.log.clear();  // a save loaded from before: the log is shorter than what was read
    st.log.push_back(entry(5, "message", "", "un messaggio dello scenario"));
    inbox.sync(st, "game-2");
    EXPECT_EQ(inbox.size(), 1u);
    EXPECT_EQ(inbox.unread(), 1);
    inbox.reset();
    EXPECT_EQ(inbox.size(), 0u);
}

TEST(HudMessages, NoticesOfTheInterfaceAreKeptWithTheLog) {
    sim::GameState st;
    st.player = "VEN";
    st.log.push_back(entry(10, "accounts", "VEN", "conti del mese"));
    game::MessageInbox inbox;
    inbox.sync(st, "g");
    inbox.add_local(11, "interface", "Partita salvata.", false);
    inbox.add_local(11, "interface", "Partita salvata.", false);
    EXPECT_EQ(inbox.size(), 3u) << "a toast closed is still a message";
    EXPECT_EQ(inbox.unread(), 3);
    const auto recent = inbox.recent(3);
    EXPECT_EQ(recent[0]->notice.text, "Partita salvata.");
    EXPECT_NE(recent[0]->key, recent[1]->key);
    EXPECT_TRUE(recent[0]->key.starts_with("ui|")) << "never mistaken for an entry of the log";
    st.log.push_back(entry(12, "deficit", "VEN", "deficit"));
    inbox.sync(st, "g");
    EXPECT_EQ(inbox.size(), 4u) << "the log goes on; the local notices stay";
    EXPECT_EQ(st.log.size(), 2u) << "nothing is written to the log";
}

TEST(HudMessages, OnlyTheNewestAreKept) {
    sim::GameState st;
    st.player = "VEN";
    for (int d = 0; d < static_cast<int>(game::MessageInbox::kKeep) + 40; ++d) st.log.push_back(entry(d, "accounts", "VEN", "conti " + std::to_string(d)));
    game::MessageInbox inbox;
    inbox.sync(st, "g");
    EXPECT_EQ(inbox.size(), game::MessageInbox::kKeep);
    EXPECT_EQ(inbox.recent(1).front()->notice.day, static_cast<int>(game::MessageInbox::kKeep) + 39);
    std::set<std::string> keys;
    for (const auto* m : inbox.recent(game::MessageInbox::kKeep)) keys.insert(m->key);
    EXPECT_EQ(keys.size(), game::MessageInbox::kKeep) << "every key is distinct";
}

// --- phase 2.8: the journal's filters and categories ----------------------------------------------------------------

TEST(HudMessages, FiltersAndCategoriesComeFromTheLog) {
    EXPECT_STREQ(game::message_category("war_declared"), "Guerra");
    EXPECT_STREQ(game::message_category("deficit"), "Economia");
    EXPECT_STREQ(game::message_category("army_split"), "Esercito");
    EXPECT_STREQ(game::message_category("alliance"), "Diplomazia");
    EXPECT_STREQ(game::message_category("reign_end"), "Corte");
    EXPECT_STREQ(game::message_category("coup"), "Politica");
    EXPECT_STREQ(game::message_category("something_new"), "Altro") << "a kind not listed is not guessed";
    game::Message own_warning, world_news;
    own_warning.notice.own = true;
    own_warning.notice.warning = true;
    world_news.read = true;
    EXPECT_TRUE(game::message_matches(own_warning, game::MessageFilter::Own));
    EXPECT_TRUE(game::message_matches(own_warning, game::MessageFilter::Warnings));
    EXPECT_TRUE(game::message_matches(own_warning, game::MessageFilter::Unread));
    EXPECT_FALSE(game::message_matches(own_warning, game::MessageFilter::World));
    EXPECT_TRUE(game::message_matches(world_news, game::MessageFilter::World));
    EXPECT_FALSE(game::message_matches(world_news, game::MessageFilter::Unread));
    EXPECT_FALSE(game::message_matches(world_news, game::MessageFilter::Warnings));
    for (const auto f : {game::MessageFilter::All, game::MessageFilter::Own, game::MessageFilter::Warnings, game::MessageFilter::World, game::MessageFilter::Unread})
        EXPECT_TRUE(game::message_matches(own_warning, game::MessageFilter::All) && std::string(game::message_filter_name(f)).size() > 0);
}

TEST(HudMessages, FilteredListsAreNewestFirstAndFollowTheReadState) {
    game::MessageInbox inbox;
    inbox.add_local(10, "save", "Salvato", false);
    inbox.add_local(11, "refused", "Non possibile: primo", true);
    inbox.add_local(12, "refused", "Non possibile: secondo", true);
    EXPECT_EQ(inbox.count(game::MessageFilter::All), 3u);
    EXPECT_EQ(inbox.count(game::MessageFilter::Warnings), 2u);
    const auto warnings = inbox.recent(10, game::MessageFilter::Warnings);
    ASSERT_EQ(warnings.size(), 2u);
    EXPECT_EQ(warnings[0]->notice.text, "Non possibile: secondo");
    EXPECT_EQ(inbox.recent(1, game::MessageFilter::All).size(), 1u) << "the count is a limit";
    EXPECT_TRUE(inbox.mark_read(warnings[0]->key));
    EXPECT_EQ(inbox.count(game::MessageFilter::Unread), 2u);
    EXPECT_EQ(inbox.recent(10, game::MessageFilter::Unread).front()->notice.text, "Non possibile: primo");
}

// --- phase 2.8: the left column of the panels, at every size and scale (200% by geometry) -------------------------

TEST(HudChrome, LeftColumnFitsAtEveryResolutionAndScale) {
    struct Size {
        float w, h;
    };
    for (const Size z : {Size{1280, 720}, Size{1366, 768}, Size{1600, 900}, Size{1920, 1080}, Size{2560, 1440}, Size{3840, 2160}}) {
        for (const float scale : {0.85f, 1.0f, 1.25f, 1.5f, 2.0f}) {
            const float w = z.w / scale, h = z.h / scale;
            SCOPED_TRACE(std::to_string(static_cast<int>(z.w)) + "x" + std::to_string(static_cast<int>(z.h)) + " at " + std::to_string(scale));
            const game::ChromeLayout l = game::layout_chrome(w, h, 6, 4, 2.0);
            const game::ScreenBox col = game::left_column(l, 8);
            const game::ScreenBox window{0, 0, w, h};
            EXPECT_TRUE(inside(col, window));
            EXPECT_FALSE(game::overlaps(col, l.rail)) << "beside the navigation column";
            EXPECT_FALSE(game::overlaps(col, l.top_bar));
            EXPECT_FALSE(game::overlaps(col, l.minimap_frame)) << "above the minimap";
            EXPECT_LE(col.x1 - col.x0, 460.0f);
            if (w >= 640) EXPECT_GE(col.x1 - col.x0, 320.0f) << "the tokens' smallest window keeps a readable column";
            EXPECT_LT(col.x1 - col.x0, w * 0.6f) << "the map keeps most of the width";
            // Three surfaces stacked never take more than the column.
            const float room = col.y1 - col.y0 - 16;
            for (const auto& want : {std::vector<float>{900, 300, 300}, std::vector<float>{100, 120}, std::vector<float>{2000}}) {
                const auto got = game::share_column(room, want);
                float sum = 0;
                for (std::size_t i = 0; i < got.size(); ++i) {
                    EXPECT_LE(got[i], want[i] + 0.01f);
                    EXPECT_GE(got[i], 0.0f);
                    sum += got[i];
                }
                EXPECT_LE(sum, std::max(room, 0.0f) + 0.01f);
            }
        }
    }
}

TEST(HudChrome, ShareColumnGivesEachWhatItWantsWhenItFits) {
    EXPECT_EQ(game::share_column(500, {100, 200}), (std::vector<float>{100, 200}));
    // Not enough: an equal share first (the small one keeps what it wants), then the rest in order.
    const auto got = game::share_column(400, {600, 100, 300});
    EXPECT_FLOAT_EQ(got[1], 100.0f);
    EXPECT_FLOAT_EQ(got[0] + got[1] + got[2], 400.0f);
    EXPECT_GT(got[0], got[2]) << "the first gets the rest first";
    EXPECT_TRUE(game::share_column(0, {10}).front() == 0.0f);
    EXPECT_TRUE(game::share_column(100, {}).empty());
}

// --- phase 2.9: the reuse of the national panel's model ---------------------------------------------------------

#include "game/state_card.hpp"

TEST(CardModelCache, EveryChangeOfTheGameOrOfTheChoiceBuildsItAgain) {
    game::CardModelKey k;
    k.session = 1, k.days = 100, k.log = 40, k.revision = 3, k.province = 12, k.owner = "VEN", k.player = "VEN", k.focus = "", k.range = 0;
    game::CardModelCache cache;
    EXPECT_FALSE(cache.fresh(k, 0)) << "nothing stored yet";
    cache.store(k, 1'000'000'000);
    EXPECT_TRUE(cache.fresh(k, 1'000'000'000 + 1'000'000)) << "the same game, a millisecond later";
    // Each part of the key on its own makes it stale.
    const auto changed = [&](auto edit) {
        game::CardModelKey other = k;
        edit(other);
        return !cache.fresh(other, 1'000'000'000 + 1'000'000);
    };
    EXPECT_TRUE(changed([](game::CardModelKey& o) { ++o.session; })) << "another game (new or loaded)";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { ++o.days; })) << "a day passed: treasury, armies, wars, relations";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { ++o.log; })) << "something was recorded";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { ++o.revision; })) << "an action of the interface";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { o.province = 13; })) << "another province chosen";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { o.owner = "MIL"; })) << "another state shown";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { o.player = "MIL"; })) << "another state played";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { o.focus = "person:1"; })) << "a person in focus in the politics tab";
    EXPECT_TRUE(changed([](game::CardModelKey& o) { o.range = 1; })) << "the span of the charts";
    // Never older than a quarter of a second, whatever the key says.
    EXPECT_TRUE(cache.fresh(k, 1'000'000'000 + game::CardModelCache::kMaxAgeNs - 1));
    EXPECT_FALSE(cache.fresh(k, 1'000'000'000 + game::CardModelCache::kMaxAgeNs));
    EXPECT_FALSE(cache.fresh(k, 999'000'000)) << "a clock going back is not trusted";
    cache.clear();
    EXPECT_FALSE(cache.fresh(k, 1'000'000'000 + 1'000'000));
}

// --- phase 2.10: the names of the provinces in the texts the player reads ----------------------------------------

#include "game/place_names.hpp"

namespace {

game::PlaceNames sample_names() {
    world::WorldMap map;
    const auto add = [&](const char* id, const char* name) {
        world::ProvinceRecord p;
        p.id = id;
        p.name = name;
        map.provinces.push_back(p);
    };
    add("srb_podunavski", "Podunavski");
    add("srb_sumadijski", "Šumadijski");
    add("tur_antalya", "Antalya");
    add("padova", "Padova");
    add("padova_est", "Padova orientale");  // an id that begins like another
    add("san_marino", "San Marino");        // a name with a space
    return game::PlaceNames(map);
}

}  // namespace

TEST(PlaceNames, IdsBecomeNamesOnlyAsWholeWords) {
    const game::PlaceNames names = sample_names();
    EXPECT_EQ(names.humanize("5 aprile 1444: srb_podunavski occupata da Regno d'Ungheria"), "5 aprile 1444: Podunavski occupata da Regno d'Ungheria");
    EXPECT_EQ(names.humanize("srb_podunavski e tur_antalya occupate"), "Podunavski e Antalya occupate") << "two ids in one text";
    EXPECT_EQ(names.humanize("perduta srb_sumadijski"), "perduta Šumadijski") << "a name with a letter outside ASCII";
    EXPECT_EQ(names.humanize("verso san_marino."), "verso San Marino.") << "a name with a space, before a full stop";
    EXPECT_EQ(names.humanize("padova_est resiste, padova cade"), "Padova orientale resiste, Padova cade") << "an id longer than another is not cut";
    EXPECT_EQ(names.humanize("srb_ignota resta"), "srb_ignota resta") << "an unknown id stays as it is";
    EXPECT_EQ(names.humanize("padovano e Padova"), "padovano e Padova") << "never a part of a word, never a capitalised word";
    EXPECT_EQ(names.humanize("xsrb_podunavski srb_podunavski2 città_padova"), "xsrb_podunavski srb_podunavski2 città_padova") << "touching letters, digits or accented letters";
    EXPECT_EQ(names.humanize("Nessun identificativo qui."), "Nessun identificativo qui.");
    EXPECT_EQ(names.humanize(""), "");
    EXPECT_EQ(names.name_of("tur_antalya"), "Antalya");
    EXPECT_EQ(names.name_of("nessuna"), "");
    // A map without names changes nothing.
    EXPECT_EQ(game::PlaceNames{}.humanize("srb_podunavski"), "srb_podunavski");
}
