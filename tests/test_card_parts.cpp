// Phase 2.11: the national panel's model in parts (game::card_parts_due, state_card.hpp). What is rebuilt in a frame:
// everything for a new card; the base and the part shown as soon as the game moves on or when old; a hidden part only
// when older than its own longer limit, one per frame, the oldest first, and never in a frame that already built a
// part. The data stay fresh: no part shown is older than the limit, no hidden part waits more than its limit plus one
// frame per part, and a hidden part becomes the part shown (rebuilt at once) when its tab is opened.

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "game/state_card.hpp"

using namespace aeternum;
using game::CardPart;

namespace {

constexpr std::uint64_t kMs = 1'000'000;
constexpr std::uint64_t kAge = 250 * kMs;
constexpr std::uint64_t kHidden = 2000 * kMs;  // a hidden tab: only its title is seen

// Every part built at `t`, none stale.
game::CardParts built_at(std::uint64_t t) {
    game::CardParts p;
    p.built.fill(true);
    p.built_at.fill(t);
    return p;
}

bool has(const std::vector<CardPart>& v, CardPart part) { return std::find(v.begin(), v.end(), part) != v.end(); }

// Builds what is due, as Application::refresh_card_parts does.
void build(game::CardParts& p, const std::vector<CardPart>& due, std::uint64_t now) {
    for (const CardPart part : due) {
        const auto i = static_cast<std::size_t>(part);
        p.built[i] = true;
        p.stale[i] = false;
        p.built_at[i] = now;
    }
}

}  // namespace

TEST(CardParts, ANewCardBuildsEveryPartAtOnce) {
    const game::CardParts p;
    const auto due = game::card_parts_due(p, 0, 0, kAge, kHidden, true);
    EXPECT_EQ(due.size(), game::kCardParts);
}

TEST(CardParts, NothingIsRebuiltWhileTheGameStandsStillAndThePartsAreYoung) {
    const game::CardParts p = built_at(1000 * kMs);
    EXPECT_TRUE(game::card_parts_due(p, static_cast<int>(CardPart::War), 1100 * kMs, kAge, kHidden, false).empty());
}

TEST(CardParts, WhenTheGameMovesOnTheShownPartAndTheBaseAreRebuiltAtOnceAndTheHiddenOnesWait) {
    game::CardParts p = built_at(1000 * kMs);
    p.stale.fill(true);
    const auto due = game::card_parts_due(p, static_cast<int>(CardPart::War), 1010 * kMs, kAge, kHidden, false);
    EXPECT_EQ(due.size(), 2u);
    EXPECT_TRUE(has(due, CardPart::Base));
    EXPECT_TRUE(has(due, CardPart::War));
    EXPECT_FALSE(has(due, CardPart::Economy)) << "the hidden economy tab, 6 ms, is not rebuilt in the same frame";
}

TEST(CardParts, OnTheOverviewOnlyTheBaseIsRebuiltWhenTheGameMovesOn) {
    game::CardParts p = built_at(1000 * kMs);
    p.stale.fill(true);
    const auto due = game::card_parts_due(p, 0, 1010 * kMs, kAge, kHidden, false);
    ASSERT_EQ(due.size(), 1u);
    EXPECT_EQ(due.front(), CardPart::Base);
}

TEST(CardParts, OldHiddenPartsAreRebuiltOnePerFrameTheOldestFirst) {
    game::CardParts p = built_at(1000 * kMs);
    p.built_at[static_cast<std::size_t>(CardPart::Court)] = 900 * kMs;  // the oldest
    const std::uint64_t now = 3100 * kMs;                                 // everything is older than 2 s
    auto due = game::card_parts_due(p, static_cast<int>(CardPart::War), now, kAge, kHidden, false);
    // The base and the part shown are old: rebuilt, and no hidden part in that frame.
    EXPECT_TRUE(has(due, CardPart::Base));
    EXPECT_TRUE(has(due, CardPart::War));
    EXPECT_EQ(due.size(), 2u);
    build(p, due, now);
    // Next frames: one hidden part each, the court first.
    std::vector<CardPart> order;
    for (int frame = 1; frame <= 6; ++frame) {
        due = game::card_parts_due(p, static_cast<int>(CardPart::War), now + static_cast<std::uint64_t>(frame) * 16 * kMs, kAge, kHidden, false);
        EXPECT_LE(due.size(), 1u) << "frame " << frame;
        for (const CardPart part : due) order.push_back(part);
        build(p, due, now + static_cast<std::uint64_t>(frame) * 16 * kMs);
    }
    ASSERT_EQ(order.size(), 4u);  // economy, trade, court, politics: all four hidden parts, then nothing
    EXPECT_EQ(order.front(), CardPart::Court);
}

TEST(CardParts, NoPartShownIsEverOlderThanTheLimitAndNoHiddenPartMuchOlder) {
    // A minute of frames at 30 fps with the game paused: no part may be older than its bound when looked at.
    game::CardParts p = built_at(0);
    const int visible = static_cast<int>(CardPart::Economy);
    std::uint64_t worst_shown = 0, worst_hidden = 0;
    int heavy_frames = 0;
    for (std::uint64_t now = 0; now < 60'000 * kMs; now += 33 * kMs) {
        const auto due = game::card_parts_due(p, visible, now, kAge, kHidden, false);
        int non_base = 0;
        for (const CardPart part : due) non_base += part != CardPart::Base ? 1 : 0;
        EXPECT_LE(non_base, 1) << "never two heavy parts in one frame";
        heavy_frames += non_base;
        build(p, due, now);
        for (std::size_t i = 0; i < game::kCardParts; ++i) {
            const std::uint64_t age = now - p.built_at[i];
            (i == 0 || static_cast<int>(i) == visible ? worst_shown : worst_hidden) = std::max(i == 0 || static_cast<int>(i) == visible ? worst_shown : worst_hidden, age);
        }
    }
    EXPECT_LT(worst_shown, kAge);
    EXPECT_LT(worst_hidden, kHidden + game::kCardParts * 33 * kMs);
    EXPECT_GT(heavy_frames, 0);
}

TEST(CardParts, HiddenPartsWaitForTheirOwnLimitButAreRebuiltAtOnceWhenShown) {
    game::CardParts p = built_at(1000 * kMs);
    const auto economy = static_cast<int>(CardPart::Economy);
    // 500 ms later: the base and the part shown (war) are old; the hidden economy is not, for a hidden part.
    auto due = game::card_parts_due(p, static_cast<int>(CardPart::War), 1500 * kMs, kAge, kHidden, false);
    build(p, due, 1500 * kMs);
    due = game::card_parts_due(p, static_cast<int>(CardPart::War), 1516 * kMs, kAge, kHidden, false);
    EXPECT_FALSE(has(due, CardPart::Economy));
    // The player opens the economy tab: it is the part shown now, older than 250 ms, rebuilt in this frame.
    due = game::card_parts_due(p, economy, 1532 * kMs, kAge, kHidden, false);
    EXPECT_TRUE(has(due, CardPart::Economy));
}

TEST(CardParts, IdentityIsTheCardNotTheMomentOfTheGame) {
    game::CardModelKey a;
    a.session = 1, a.days = 10, a.log = 5, a.revision = 2, a.province = 7, a.owner = "OTT", a.player = "OTT";
    game::CardModelKey later = a;
    later.days = 11, later.log = 9, later.revision = 3;
    EXPECT_TRUE(game::same_card_identity(a, later)) << "the same card later in the game";
    game::CardModelKey other = a;
    other.owner = "VEN";
    EXPECT_FALSE(game::same_card_identity(a, other));
    other = a;
    other.focus = "person:1";
    EXPECT_FALSE(game::same_card_identity(a, other)) << "a person in focus changes the politics tab at once";
}

TEST(CardParts, TheTabShownBelongsToThePartThatAddsIt) {
    game::CardParts p;
    p.base.tabs.push_back(game::CardTab{"Diplomazia", {}, {}});
    p.tabs[static_cast<std::size_t>(CardPart::War)].push_back(game::CardTab{"Guerra", {}, {}});
    p.tabs[static_cast<std::size_t>(CardPart::Economy)].push_back(game::CardTab{"Economia", {}, {}});
    EXPECT_EQ(game::card_part_of(p, "Panoramica"), 0);
    EXPECT_EQ(game::card_part_of(p, "Diplomazia"), 0);
    EXPECT_EQ(game::card_part_of(p, "Guerra"), static_cast<int>(CardPart::War));
    EXPECT_EQ(game::card_part_of(p, "Economia"), static_cast<int>(CardPart::Economy));
    EXPECT_EQ(game::card_part_of(p, "Storia"), -1);
}
