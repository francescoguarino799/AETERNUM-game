#pragma once
// Collected import / validation problems. Nothing in the data pipeline throws
// on bad input: every problem is recorded with a code and a readable message.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace aeternum::geo {

enum class Severity { Warning, Error };

struct Issue {
    Severity severity = Severity::Warning;
    std::string code;     // stable machine-readable id, e.g. "ring.unclosed"
    std::string message;  // human-readable, includes the feature context
};

class IssueLog {
public:
    void warn(std::string_view code, std::string message) { add(Severity::Warning, code, std::move(message)); }
    void error(std::string_view code, std::string message) { add(Severity::Error, code, std::move(message)); }

    [[nodiscard]] const std::vector<Issue>& items() const { return items_; }
    [[nodiscard]] std::size_t error_count() const { return errors_; }
    [[nodiscard]] std::size_t warning_count() const { return items_.size() - errors_; }
    [[nodiscard]] bool has_errors() const { return errors_ > 0; }
    [[nodiscard]] std::size_t count(std::string_view code) const {
        std::size_t n = 0;
        for (const Issue& i : items_) n += (i.code == code) ? 1u : 0u;
        return n;
    }
    void append(const IssueLog& other) {
        for (const Issue& i : other.items_) add(i.severity, i.code, i.message);
    }

private:
    void add(Severity severity, std::string_view code, std::string message) {
        items_.push_back(Issue{severity, std::string(code), std::move(message)});
        if (severity == Severity::Error) ++errors_;
    }

    std::vector<Issue> items_;
    std::size_t errors_ = 0;
};

}  // namespace aeternum::geo
