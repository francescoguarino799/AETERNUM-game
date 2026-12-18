#include "game/messages.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

namespace aeternum::game {

namespace {

std::uint64_t fnv1a(const std::string& text) {
    std::uint64_t h = 14695981039346656037ull;
    for (const char c : text) {
        h ^= static_cast<unsigned char>(c);
        h *= 1099511628211ull;
    }
    return h;
}

// What an entry says: day, kind, subject and a hash of the text.
std::string identity(int day, const std::string& kind, const std::string& subject, const std::string& text) {
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(fnv1a(text)));
    return std::to_string(day) + "|" + kind + "|" + subject + "|" + hash;
}

std::string fingerprint(const sim::LogEntry& e) { return identity(e.day, e.kind, e.subject, e.text); }
std::string content_key(const sim::Notice& n) { return identity(n.day, n.kind, n.subject, n.text); }

}  // namespace

std::string MessageInbox::key_of(const sim::Notice& n, int occurrence) { return content_key(n) + "|" + std::to_string(occurrence); }

void MessageInbox::reset() {
    messages_.clear();
    added_.clear();
    seen_.clear();
    read_.clear();
    scanned_ = 0;
    last_.clear();
    campaign_.clear();
}

void MessageInbox::sync(const sim::GameState& state, const std::string& campaign) {
    added_.clear();
    // Another game, or another log under the same game (a save loaded): the entry read last is no longer there.
    const bool replaced = scanned_ > 0 && (state.log.size() < scanned_ || fingerprint(state.log[scanned_ - 1]) != last_);
    if (campaign != campaign_ || replaced) {
        reset();
        campaign_ = campaign;
    }
    if (state.log.size() == scanned_) return;
    for (sim::Notice& n : sim::notices(state, scanned_)) {
        const int occurrence = seen_[content_key(n)]++;
        Message m{key_of(n, occurrence), std::move(n), false};
        m.read = read_.contains(m.key);
        added_.push_back(m);
        messages_.push_back(std::move(m));
    }
    scanned_ = state.log.size();
    if (scanned_ > 0) last_ = fingerprint(state.log[scanned_ - 1]);
    if (messages_.size() > kKeep) messages_.erase(messages_.begin(), messages_.end() - static_cast<std::ptrdiff_t>(kKeep));
}

void MessageInbox::add_local(int day, const std::string& kind, const std::string& text, bool warning) {
    sim::Notice n;
    n.day = day;
    n.kind = kind;
    n.text = text;
    n.own = true;
    n.warning = warning;
    const std::string content = "ui|" + content_key(n);
    const int occurrence = seen_[content]++;
    Message m{content + "|" + std::to_string(occurrence), std::move(n), false};
    m.read = read_.contains(m.key);
    messages_.push_back(std::move(m));
    if (messages_.size() > kKeep) messages_.erase(messages_.begin());
}

int MessageInbox::unread() const {
    return static_cast<int>(std::count_if(messages_.begin(), messages_.end(), [](const Message& m) { return !m.read; }));
}

std::vector<const Message*> MessageInbox::recent(std::size_t count) const {
    std::vector<const Message*> out;
    for (auto it = messages_.rbegin(); it != messages_.rend() && out.size() < count; ++it) out.push_back(&*it);
    return out;
}

std::vector<const Message*> MessageInbox::recent(std::size_t count, MessageFilter filter) const {
    std::vector<const Message*> out;
    for (auto it = messages_.rbegin(); it != messages_.rend() && out.size() < count; ++it)
        if (message_matches(*it, filter)) out.push_back(&*it);
    return out;
}

std::size_t MessageInbox::count(MessageFilter filter) const {
    return static_cast<std::size_t>(std::count_if(messages_.begin(), messages_.end(), [&](const Message& m) { return message_matches(m, filter); }));
}

bool message_matches(const Message& m, MessageFilter filter) {
    switch (filter) {
        case MessageFilter::All: return true;
        case MessageFilter::Own: return m.notice.own;
        case MessageFilter::Warnings: return m.notice.warning;
        case MessageFilter::World: return !m.notice.own;
        case MessageFilter::Unread: return !m.read;
    }
    return true;
}

const char* message_filter_name(MessageFilter filter) {
    switch (filter) {
        case MessageFilter::All: return "Tutti";
        case MessageFilter::Own: return "Il tuo Stato";
        case MessageFilter::Warnings: return "Avvisi";
        case MessageFilter::World: return "Mondo";
        case MessageFilter::Unread: return "Non letti";
    }
    return "Tutti";
}

// The kinds of the log the journal shows (sim/journal.cpp), grouped as the panels of the game are.
const char* message_category(const std::string& kind) {
    struct Group {
        const char* name;
        std::initializer_list<const char*> kinds;
    };
    static const Group groups[] = {
        {"Guerra", {"war_declared", "war_declared_on", "peace", "truce_ended", "battle_started", "battle_won", "battle_lost", "army_destroyed", "occupied", "province_occupied", "liberated"}},
        {"Esercito", {"recruit", "recruit_done", "recruit_cancelled", "disband", "army_split", "army_merged", "order", "order_stopped", "order_cancelled", "army_arrived", "commander_hired",
                      "commander_assigned", "commander_removed"}},
        {"Economia", {"accounts", "deficit", "forced_loan", "tax", "invest", "loan", "repay", "bankruptcy"}},
        {"Diplomazia", {"alliance", "alliance_broken", "ally_joins", "pact", "pact_broken", "pact_expired", "denounce", "gift", "proposal_received", "proposal_declined", "proposal_expired",
                        "marriage", "marriage_ended",
                        // ED-3.6
                        "treaty_violated", "treaty_expired", "military_access", "access", "guarantee", "guarantor_joins", "guarantee_prevented", "guarantee_ended", "access_refused", "treaty_reaction",
                        "recognition", "recognition_revoked", "state_recognized", "state_not_recognized", "trade_treaty", "trade_treaty_ended", "trade_treaty_expired",
                        "embargo", "embargo_lifted"}},
        {"Politica", {"revolution", "coup", "regime_change", "political_crisis", "politics", "election", "heraldry_adopted", "heraldry_changed"}},
        {"Corte", {"reign_end", "succession", "succession_crisis", "heir_born", "heir_died", "court_event"}},
    };
    for (const Group& g : groups)
        for (const char* k : g.kinds)
            if (kind == k) return g.name;
    return "Altro";
}

bool MessageInbox::mark_read(const std::string& key) {
    for (Message& m : messages_) {
        if (m.key != key) continue;
        read_.insert(key);
        const bool changed = !m.read;
        m.read = true;
        return changed;
    }
    return false;
}

int MessageInbox::mark_all_read() {
    int changed = 0;
    for (Message& m : messages_) {
        if (m.read) continue;
        m.read = true;
        read_.insert(m.key);
        ++changed;
    }
    return changed;
}

}  // namespace aeternum::game
