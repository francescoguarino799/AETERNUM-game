#pragma once
// The messages of the HUD (phase 2.5, docs/interface.md): the notices of the campaign log (sim::notices) with a
// read/unread state kept for the session. The log stays the only record: this reads it and changes nothing of the
// game or of the save. A message is known by a deterministic key made of what it says — day, kind, subject, a
// FNV-1a hash of the text and the occurrence of that same content — so the same log always gives the same keys.
// The read state starts over with another campaign, and when the log is shorter than what was read (a game loaded).
// Notices of the interface itself (add_local) join them for the session; they are never written to the log.

#include <cstddef>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "sim/journal.hpp"

namespace aeternum::game {

struct Message {
    std::string key;
    sim::Notice notice;
    bool read = false;
};

// Phase 2.8: the journal's filters and the category of a message, read from what the log says (Notice::own, warning,
// kind); nothing is guessed. A kind not listed is "Altro".
enum class MessageFilter { All, Own, Warnings, World, Unread };
[[nodiscard]] bool message_matches(const Message& m, MessageFilter filter);
[[nodiscard]] const char* message_category(const std::string& kind);
[[nodiscard]] const char* message_filter_name(MessageFilter filter);

class MessageInbox {
public:
    // The messages kept: the newest; older ones stay in the log (J).
    static constexpr std::size_t kKeep = 500;

    // Reads the notices the log gained since the last call. `campaign`: what identifies the game being played; another
    // one starts the inbox over.
    void sync(const sim::GameState& state, const std::string& campaign);
    // A notice of the interface that is not in the log (a save done, an action refused): kept with the others for the
    // session, so closing its toast does not lose it. Its key is "ui|" + day, kind and text + its occurrence.
    void add_local(int day, const std::string& kind, const std::string& text, bool warning);
    void reset();

    [[nodiscard]] int unread() const;
    [[nodiscard]] std::size_t size() const { return messages_.size(); }
    // The newest `count`, newest first.
    [[nodiscard]] std::vector<const Message*> recent(std::size_t count) const;
    // The newest `count` that pass `filter`, newest first.
    [[nodiscard]] std::vector<const Message*> recent(std::size_t count, MessageFilter filter) const;
    [[nodiscard]] std::size_t count(MessageFilter filter) const;
    // The messages the last sync added, oldest first (they are the ones a toast may announce).
    [[nodiscard]] const std::vector<Message>& added() const { return added_; }
    bool mark_read(const std::string& key);
    int mark_all_read();
    [[nodiscard]] bool is_read(const std::string& key) const { return read_.contains(key); }

    [[nodiscard]] static std::string key_of(const sim::Notice& n, int occurrence);

private:
    std::vector<Message> messages_;  // oldest first
    std::vector<Message> added_;
    std::unordered_map<std::string, int> seen_;  // content key → occurrences so far
    std::set<std::string> read_;
    std::size_t scanned_ = 0;
    std::string last_;  // the last log entry read, to tell another log of the same length
    std::string campaign_;
};

}  // namespace aeternum::game
