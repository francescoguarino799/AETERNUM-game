#pragma once
// Findings of the province tools, with four levels:
//   error      blocks CI and the review to "verified"
//   warning    to fix, does not block
//   review     needs a human judgement (possible strait, point contact, ...)
//   exception  matched a documented exception in set.json: reported, accepted

#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "geo/types.hpp"
#include "provinces/model.hpp"

namespace aeternum::provinces {

enum class Level { Error, Warning, Review, Exception };

struct Issue {
    Level level = Level::Warning;
    std::string code;
    std::string set;
    std::string province;  // empty = whole set
    std::string message;
    std::optional<geo::LonLat> at;  // where to look
    int polygon = -1, ring = -1, vertex = -1;
    std::string other;              // second province involved (overlaps, borders, adjacency)
    std::optional<double> value;    // measured value (area, distance, count)
    std::string unit;               // of value: "km2", "m", "km", "count"
};

// What a finding code means: its category, the usual cause and what to do.
struct IssueInfo {
    std::string_view category;  // geometry, coordinates, overlap, gap, border, multipart, adjacency, graph,
                                // coverage, render, duplicate, schema, metadata, revision, sources, lineage, repair
    std::string_view cause;
    std::string_view suggestion;
};
[[nodiscard]] IssueInfo issue_info(std::string_view code);

class Report {
public:
    Issue& add(Level level, std::string code, std::string set, std::string province, std::string message);
    void note(std::string line) { lines_.push_back(std::move(line)); }

    // Downgrades issues matched by documented exceptions of `set`.
    void apply_exceptions(const ProvinceSetDefinition& set);

    [[nodiscard]] const std::vector<Issue>& issues() const { return issues_; }
    [[nodiscard]] const std::vector<std::string>& lines() const { return lines_; }
    [[nodiscard]] std::size_t count(Level level) const;
    [[nodiscard]] std::size_t count(const std::string& code) const;
    [[nodiscard]] bool has_errors() const { return count(Level::Error) > 0; }
    [[nodiscard]] bool has_issue(const std::string& code, const std::string& province) const;
    void append(const Report& other);
    // Deterministic order (set, province, code, position, other province):
    // the same data always gives the same report.
    void sort();

    void write_text(std::ostream& out) const;
    void write_json(std::ostream& out) const;
    // Readable report grouped by level and category; `region_of` maps a
    // province id to its region label for the per-region table (may be empty).
    void write_markdown(std::ostream& out, const std::string& title,
                        const std::vector<std::pair<std::string, std::string>>& region_of = {}) const;
    // GitHub Actions annotations (errors and warnings only).
    void write_github(std::ostream& out) const;

private:
    std::vector<Issue> issues_;
    std::vector<std::string> lines_;
};

[[nodiscard]] std::string_view to_string(Level level);

}  // namespace aeternum::provinces
