#pragma once
// Icons (phase 2.2b, registry 2.2C). Two levels:
// - resources: line icons of Lucide (ISC licence, assets/ui/icons/LICENSE-lucide.txt), converted once from the SVG
//   files of a recorded release into polylines by tools/ui_design/lucide_to_json.js (assets/ui/icons/lucide.json);
//   drawn as strokes over the 24-unit grid of the source, at any size and in any colour of the theme;
// - semantic names ("action.close", "time.pause"): what the interface asks for. Each maps to a resource, a size
//   token, a tone token and a tooltip, in one table (Icons::semantic), so the same meaning always has the same icon,
//   size and colour, and changing an icon is one line.

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace aeternum::ui {

struct IconPath {
    std::vector<std::array<float, 2>> points;  // units of the 24-unit grid
    bool closed = false;
};

struct IconSpec {
    std::string resource;  // a Lucide name
    std::string size;      // "icon.sm", "icon.md", "icon.lg"
    std::string tone;      // a colour token
    std::string tooltip;   // what the icon means, when it stands alone
};

class Icons {
public:
    // "" or the error. The file names the release it came from (source(), version()).
    [[nodiscard]] std::string load(const std::filesystem::path& json);
    [[nodiscard]] std::string load_text(const std::string& json, const std::string& source = "icons", bool check_required = true);
    // Phase 2.9: adds the icons of another file of the same grid (assets/ui/icons/aeternum.json, the project's own);
    // a name already loaded is refused. "" or the error.
    [[nodiscard]] std::string add(const std::filesystem::path& json);
    // A resource by its own name, or by a semantic name.
    [[nodiscard]] const std::vector<IconPath>* find(std::string_view name) const;
    [[nodiscard]] std::size_t size() const { return icons_.size(); }
    [[nodiscard]] float grid() const { return grid_; }
    [[nodiscard]] float stroke() const { return stroke_; }  // in grid units
    [[nodiscard]] const std::string& source() const { return source_; }
    [[nodiscard]] const std::string& version() const { return version_; }

    // The semantic table, the same for every screen.
    [[nodiscard]] static const std::map<std::string, IconSpec, std::less<>>& semantic();
    [[nodiscard]] static const IconSpec* spec(std::string_view semantic_name);
    // The resources the components and the semantic table use: a set without one of them is rejected.
    [[nodiscard]] static const std::vector<std::string>& required();
    // The project's own icons the semantic table uses ("aeternum-" names): required of add(), not of the Lucide file.
    [[nodiscard]] static const std::vector<std::string>& required_own();
    [[nodiscard]] static bool is_own(std::string_view resource) { return resource.starts_with("aeternum-"); }

private:
    std::map<std::string, std::vector<IconPath>, std::less<>> icons_;
    float grid_ = 24, stroke_ = 2;
    std::string source_, version_;
};

}  // namespace aeternum::ui
