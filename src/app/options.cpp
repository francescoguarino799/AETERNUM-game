#include "app/options.hpp"

#include <charconv>

namespace aeternum::app {

namespace {

bool parse_double(const std::string& text, double& value) {
    try {
        std::size_t used = 0;
        value = std::stod(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

bool parse_pair(const std::string& text, double& a, double& b) {
    const auto comma = text.find(',');
    return comma != std::string::npos && parse_double(text.substr(0, comma), a) && parse_double(text.substr(comma + 1), b);
}

}  // namespace

std::string usage() {
    return "usage: aeternum [options]\n"
           "  --root DIR            repository root (default: searched upwards from the executable)\n"
           "  --campaign ID         campaign in data/campaigns (default world_1444)\n"
           "  --size WxH            window size (default 1600x900)\n"
           "  --mode M              physical | political | provinces | review | diagnostics | seas\n"
           "  --view LON,LAT,PPD    centre and zoom (pixels per degree)\n"
           "  --select LON,LAT      select what is at this point\n"
           "  --modern-borders      show the modern reference borders\n"
           "  --debug               open the F3 data panel (sources and verification state)\n"
           "  --no-state-labels     hide the names of the states (for benchmarks)\n"
           "  --no-emblems          hide the heraldic emblems on the map (key C)\n"
           "  --rmlui               RmlUi interface prototype: top bar and national panel (key F7)\n"
           "  --seed N              seed of the campaign simulation (default 1444)\n"
           "  --saves DIR           directory of the saved games (default: the user data folder)\n"
           "  --skip-menu           open the map directly instead of the main menu\n"
           "                        (implied by --view, --select, --mode, --edit, --editor-script)\n"
           "  --edit ID             open the province editor on this province (key E in the game)\n"
           "  --author WHO          author recorded when saving edits (github:<user> or person:<name>)\n"
           "  --reference NAME      reference layer shown in the editor (regioni, province, comuni)\n"
           "  --editor-script FILE  run editor commands after loading (see docs/editor.md)\n"
           "  --screenshot FILE     render offscreen to FILE (.bmp) and exit\n"
           "  --hidden              do not show the window\n"
           "  --no-vsync            do not wait for the display (benchmarking)\n"
           "  --frames N            exit after N frames (smoke test)\n";
}

std::string parse_options(const std::vector<std::string>& args, Options& options) {
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        auto next = [&](std::string& out) -> bool {
            if (i + 1 >= args.size()) return false;
            out = args[++i];
            return true;
        };
        std::string value;
        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--root") {
            if (!next(value)) return "--root needs a directory";
            options.root = value;
        } else if (arg == "--campaign") {
            if (!next(options.campaign)) return "--campaign needs an id";
        } else if (arg == "--size") {
            if (!next(value)) return "--size needs WxH";
            const auto x = value.find('x');
            double w = 0, h = 0;
            if (x == std::string::npos || !parse_double(value.substr(0, x), w) || !parse_double(value.substr(x + 1), h) ||
                w < 320 || h < 240 || w > 8192 || h > 8192) {
                return "--size must be WxH between 320x240 and 8192x8192";
            }
            options.width = static_cast<int>(w);
            options.height = static_cast<int>(h);
        } else if (arg == "--mode") {
            if (!next(value)) return "--mode needs a value";
            if (value == "physical") options.mode = StartMode::Physical;
            else if (value == "political") options.mode = StartMode::Political;
            else if (value == "provinces") options.mode = StartMode::Provinces;
            else if (value == "review") options.mode = StartMode::Review;
            else if (value == "diagnostics") options.mode = StartMode::Diagnostics;
            else if (value == "seas") options.mode = StartMode::Seas;
            else return "--mode must be physical, political, provinces, review, diagnostics or seas";
            options.skip_menu = true;
        } else if (arg == "--view") {
            if (!next(value)) return "--view needs LON,LAT,PPD";
            const auto last = value.rfind(',');
            double lon = 0, lat = 0, ppd = 0;
            if (last == std::string::npos || !parse_pair(value.substr(0, last), lon, lat) ||
                !parse_double(value.substr(last + 1), ppd) || ppd <= 0) {
                return "--view must be LON,LAT,PIXELS_PER_DEGREE";
            }
            options.view_center = geo::LonLat{lon, lat};
            options.view_pixels_per_degree = ppd;
            options.skip_menu = true;
        } else if (arg == "--select") {
            double lon = 0, lat = 0;
            if (!next(value) || !parse_pair(value, lon, lat)) return "--select must be LON,LAT";
            options.select = geo::LonLat{lon, lat};
            options.skip_menu = true;
        } else if (arg == "--modern-borders") {
            options.modern_borders = true;
        } else if (arg == "--debug") {
            options.debug_panel = true;
        } else if (arg == "--no-state-labels") {
            options.state_labels = false;
        } else if (arg == "--rmlui") {
            options.rmlui = true;
        } else if (arg == "--no-emblems") {
            options.emblems = false;
        } else if (arg == "--saves") {
            if (!next(value)) return "--saves needs a directory";
            options.saves = value;
        } else if (arg == "--seed") {
            double n = 0;
            if (!next(value) || !parse_double(value, n) || n < 0) return "--seed needs a non-negative number";
            options.seed = static_cast<std::uint64_t>(n);
        } else if (arg == "--skip-menu") {
            options.skip_menu = true;
        } else if (arg == "--edit") {
            if (!next(options.edit_province)) return "--edit needs a province id";
            options.skip_menu = true;
        } else if (arg == "--author") {
            if (!next(options.author)) return "--author needs github:<user> or person:<name>";
        } else if (arg == "--reference") {
            if (!next(options.reference_layer)) return "--reference needs a layer name";
        } else if (arg == "--editor-script") {
            if (!next(value)) return "--editor-script needs a file";
            options.editor_script = value;
            options.skip_menu = true;
        } else if (arg == "--screenshot") {
            if (!next(value)) return "--screenshot needs a file";
            options.screenshot = value;
        } else if (arg == "--no-vsync") {
            options.vsync = false;
        } else if (arg == "--hidden") {
            options.hidden = true;
        } else if (arg == "--frames") {
            double n = 0;
            if (!next(value) || !parse_double(value, n) || n < 1) return "--frames needs a positive number";
            options.frames = static_cast<int>(n);
        } else {
            return "unknown option: " + arg;
        }
    }
    return {};
}

}  // namespace aeternum::app
