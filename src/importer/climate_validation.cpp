#include "importer/climate_validation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

namespace aeternum::importer {
namespace {

constexpr std::uint32_t kCompactCells = 40000;  // 30" cells: about 35 000 km2

int koppen_index(char c) { return c >= 'A' && c <= 'E' ? c - 'A' : -1; }

double bin_middle_m(int bin) {
    const auto& e = world::kElevationBinEdges;
    const auto b = static_cast<std::size_t>(bin);
    return b + 1 < e.size() ? (e[b] + e[b + 1]) / 2.0 : e[b] + 500.0;
}

int bin_of(int elevation_m) {
    int b = 0;
    while (static_cast<std::size_t>(b) + 1 < world::kElevationBinEdges.size() && elevation_m >= world::kElevationBinEdges[static_cast<std::size_t>(b) + 1]) ++b;
    return b;
}

double median_of(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

double at_share(std::vector<double> v, double share) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, static_cast<std::size_t>(share * static_cast<double>(v.size())))];
}

// Slope of a month's temperature against elevation over the bins of a province, area-weighted; degrees C per km of cooling.
std::optional<double> gradient(const world::ProvinceExtra& p, std::size_t month) {
    double sw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, low = 1e9, high = -1e9;
    for (const auto& b : p.climate.by_elevation) {
        const double w = p.elevation.bins[b.bin];
        if (w <= 0) continue;
        const double x = bin_middle_m(b.bin) / 1000, y = b.months[month].mean / 10.0;
        sw += w;
        sx += w * x;
        sy += w * y;
        sxx += w * x * x;
        sxy += w * x * y;
        low = std::min(low, x);
        high = std::max(high, x);
    }
    const double d = sw * sxx - sx * sx;
    if (high - low < 0.5 || d <= 0) return std::nullopt;
    return -(sw * sxy - sx * sy) / d;
}

void mix(std::uint64_t& h, double v) {
    const auto rounded = static_cast<std::int64_t>(std::llround(v * 1000));
    for (int i = 0; i < 8; ++i) {
        h ^= static_cast<std::uint64_t>(rounded >> (i * 8)) & 0xFF;
        h *= 1099511628211ULL;
    }
}

std::string fixed(double v, int digits = 1) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", digits, v);
    return text;
}

}  // namespace

std::optional<std::vector<ClimateStation>> load_climate_stations(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        std::vector<ClimateStation> out;
        for (const auto& s : j.at("stations")) {
            ClimateStation c;
            c.id = s.at("id").get<std::string>();
            c.name = s.at("name").get<std::string>();
            c.province = s.at("province").get<std::string>();
            c.elevation_m = s.at("elevation_m").get<int>();
            c.jan = s.at("jan").get<std::array<double, 3>>();
            c.jul = s.at("jul").get<std::array<double, 3>>();
            c.annual_mm = s.at("annual_mm").get<double>();
            out.push_back(std::move(c));
        }
        return out;
    } catch (const std::exception& e) {
        error = path.filename().generic_string() + ": " + e.what();
        return std::nullopt;
    }
}

ClimateValidation validate_climate_model(const world::WorldMap& map, const world::EnvironmentDb& environment, const world::ClimateDb& climate, const world::SeasonalParams& params,
                                         const std::vector<ClimateStation>& stations) {
    ClimateValidation v;
    const std::size_t np = climate.provinces.size();
    v.provinces = np;
    std::vector<world::SeasonalClimate> seasons(np);
    std::map<std::string, std::size_t> index;
    std::uint64_t h = 14695981039346656037ULL;
    std::vector<double> gradients_jan, gradients_jul, alps;
    double wet_soil = 0, dry_soil = 0;
    std::size_t wet_months = 0, dry_months = 0;
    std::array<double, 4> range_sum{};

    for (std::size_t i = 0; i < np; ++i) {
        const world::ProvinceExtra& p = climate.provinces[i];
        index[p.id] = i;
        const double lat = map.provinces[i].label_point.lat;
        const world::SeasonalClimate s = world::province_seasons(p.climate, environment.provinces[i].terrain, lat, 0, params);
        seasons[i] = s;
        if (s.basis == world::ClimateBasis::Missing) {
            ++v.missing;
            continue;
        }
        (s.basis == world::ClimateBasis::PointSample ? v.point_samples : v.province_means) += 1;
        v.perennial += s.perennial_snow ? 1 : 0;

        std::size_t warmest = 0;
        for (std::size_t m = 0; m < 12; ++m) {
            const world::SeasonalMonth& x = s.months[m];
            if (x.mean_c > s.months[warmest].mean_c) warmest = m;
            if (x.low_c > x.mean_c || x.mean_c > x.high_c) ++v.order_violations;
            for (const double unit : {x.snow_share, x.snow_cover, x.soil, x.saturation_potential, x.mud_potential, x.thermal_load, x.hot_potential, x.frost_potential, x.freeze_potential, x.drought})
                if (unit < 0 || unit > 1) ++v.inactive;
            for (const double number : {x.frost_potential, x.freeze_potential, x.sea_ice_potential_cm, x.inland_ice_potential_cm, x.snowfall_mm, x.snowpack_mm, x.melt_mm, x.demand_mm, x.evaporation_mm, x.soil, x.surplus_mm, x.runoff_mm, x.saturation_potential, x.mud_potential, x.thermal_load, x.hot_potential, x.drought})
                mix(h, number);
            if (s.annual_rain_mm >= 1500) {
                wet_soil += x.soil;
                ++wet_months;
            } else if (s.annual_rain_mm < 250) {
                dry_soil += x.soil;
                ++dry_months;
            }
        }
        if (lat > 23.5) {
            ++v.north_checked;
            v.north_summer_ok += warmest >= 5 && warmest <= 7 ? 1 : 0;
        } else if (lat < -23.5) {
            ++v.south_checked;
            v.south_summer_ok += warmest == 11 || warmest <= 1 ? 1 : 0;
        }

        const world::ClimateClasses& kg = environment.provinces[i].climate;
        if (kg.status != world::DataStatus::Missing && kg.kg[0] != 0) {
            // The dominant main class, adding its subclasses.
            std::array<std::uint32_t, 5> by_main{};
            for (std::size_t k = 0; k < kg.kg.size(); ++k) {
                const int m = koppen_index(world::koppen_main_of_code(kg.kg[k]));
                if (m >= 0) by_main[static_cast<std::size_t>(m)] += kg.share[k];
            }
            const auto beck = static_cast<std::size_t>(std::max_element(by_main.begin(), by_main.end()) - by_main.begin());
            const int ours = koppen_index(s.koppen_main);
            if (ours >= 0) {
                ++v.koppen_checked;
                v.koppen_same += static_cast<std::size_t>(ours) == beck ? 1 : 0;
                ++v.koppen_table[beck][static_cast<std::size_t>(ours)];
            }
        }

        if (const auto g = gradient(p, 0)) gradients_jan.push_back(*g);
        if (const auto g = gradient(p, 6)) {
            gradients_jul.push_back(*g);
            if (p.id == "aut_tirol" || p.id == "che_graubunden" || p.id == "che_valais" || p.id == "aosta") alps.push_back(*g);
        }
        if (p.climate.has_group(1) && p.climate.has_group(4)) {
            ++v.plain_mountain_checked;
            v.plain_warmer += p.climate.groups[1].months[6].mean > p.climate.groups[4].months[6].mean ? 1 : 0;
        }
        if (std::abs(lat) >= 40 && std::abs(lat) <= 55 && p.coast.open_water.status != world::DataStatus::Missing && environment.provinces[i].elevation.mean < 500) {
            const int d = p.coast.open_water.median_km;
            const std::size_t k = d < 100 ? 0 : d < 500 ? 1 : d < 1000 ? 2 : 3;
            range_sum[k] += s.annual_range_c;
            ++v.count_by_distance[k];
        }
    }
    v.fingerprint = h;
    v.gradient_provinces = gradients_jul.size();
    v.gradient_median_jan = median_of(gradients_jan);
    v.gradient_median_jul = median_of(gradients_jul);
    v.gradient_alps_jul = median_of(alps);
    for (std::size_t k = 0; k < 4; ++k) v.range_by_distance[k] = v.count_by_distance[k] > 0 ? range_sum[k] / static_cast<double>(v.count_by_distance[k]) : 0;
    v.wet_mean_soil = wet_months > 0 ? wet_soil / static_cast<double>(wet_months) : 0;
    v.dry_mean_soil = dry_months > 0 ? dry_soil / static_cast<double>(dry_months) : 0;

    for (std::size_t i = 0; i < np; ++i) {
        if (seasons[i].basis == world::ClimateBasis::Missing) continue;
        const int ice = std::max<int>(environment.provinces[i].surface.snow_ice, climate.provinces[i].elevation.ice_cells);
        if (ice >= 500) {
            ++v.ice_provinces;
            v.ice_and_perennial += seasons[i].perennial_snow ? 1 : 0;
        }
        if (seasons[i].perennial_snow && ice < 100) {
            ++v.perennial_without_ice;
            v.perennial_without_ice_names += " " + climate.provinces[i].id + " (" + std::to_string(ice) + ")";
        }
    }
    for (const char* id : {"che_valais", "aosta", "aut_tirol", "che_graubunden", "nor_sogn_og_fjordane", "nor_nordland", "chn_xizang", "nep_karnali", "per_ancash", "tjk_gorno_badakhshan", "isl_vesturland", "can_british_columbia", "ind_ladakh", "ken_central"}) {
        for (std::size_t i = 0; i < np; ++i) {
            if (climate.provinces[i].id != id) continue;
            ClimateValidation::Snowline line{id, -1};
            for (const auto& b : climate.provinces[i].climate.by_elevation) {
                if (world::elevation_seasons(climate.provinces[i].climate, environment.provinces[i].terrain, map.provinces[i].label_point.lat, b.bin, params).perennial_snow) {
                    line.lower_edge_m = world::kElevationBinEdges[b.bin];
                    break;
                }
            }
            v.snowlines.push_back(line);
        }
    }
    // How much each parameter matters: the same provinces, the parameter 20 % off either way.
    {
        using Change = void (*)(world::SeasonalParams&, double);
        const std::array<std::pair<const char*, Change>, 9> parameters{{
            {"frost_margin_c", [](world::SeasonalParams& q, double f) { q.frost_margin_c *= f; }},
            {"soil_capacity_mm", [](world::SeasonalParams& q, double f) { q.soil_capacity_mm *= f; }},
            {"direct_runoff_fraction", [](world::SeasonalParams& q, double f) { q.direct_runoff_fraction *= f; }},
            {"all_rain_above_c", [](world::SeasonalParams& q, double f) { q.all_rain_above_c *= f; }},
            {"all_snow_below_c", [](world::SeasonalParams& q, double f) { q.all_snow_below_c *= f; }},
            {"melt_fraction_max", [](world::SeasonalParams& q, double f) { q.melt_fraction_max = std::min(1.0, q.melt_fraction_max * f); }},
            {"melt_all_above_c", [](world::SeasonalParams& q, double f) { q.melt_all_above_c *= f; }},
            {"wet_input_full_mm_per_day", [](world::SeasonalParams& q, double f) { q.wet_input_full_mm_per_day *= f; }},
            {"saturation_from", [](world::SeasonalParams& q, double f) { q.saturation_from *= f; }},
        }};
        for (const auto& [name, change] : parameters) {
            ClimateValidation::Sensitivity out;
            out.parameter = name;
            for (const double factor : {0.8, 1.2}) {
                world::SeasonalParams q = params;
                change(q, factor);
                double saturation = 0, drought = 0, pack = 0, frost = 0;
                std::size_t n = 0;
                for (std::size_t i = 0; i < np; ++i) {
                    if (seasons[i].basis == world::ClimateBasis::Missing) continue;
                    const auto other = world::province_seasons(climate.provinces[i].climate, environment.provinces[i].terrain, map.provinces[i].label_point.lat, 0, q);
                    for (std::size_t m = 0; m < 12; ++m) {
                        saturation += std::abs(other.months[m].saturation_potential - seasons[i].months[m].saturation_potential);
                        drought += std::abs(other.months[m].drought - seasons[i].months[m].drought);
                        pack += std::abs(other.months[m].snowpack_mm - seasons[i].months[m].snowpack_mm);
                        frost += std::abs(other.months[m].frost_potential - seasons[i].months[m].frost_potential);
                        ++n;
                    }
                }
                const double count = static_cast<double>(std::max<std::size_t>(n, 1));
                out.saturation = std::max(out.saturation, saturation / count);
                out.drought = std::max(out.drought, drought / count);
                out.snowpack_mm = std::max(out.snowpack_mm, pack / count);
                out.frost = std::max(out.frost, frost / count);
            }
            v.sensitivity.push_back(out);
        }
    }
    // The configuration of the report, with its two values of Tsnow.
    for (int variant = 0; variant < 2; ++variant) {
        ClimateValidation::UsgsVariant u;
        u.name = variant == 0 ? "USGS, Tsnow -1 C everywhere" : "USGS, Tsnow -10 C below 1000 m, -1 C above";
        double demand = 0, base_demand = 0, pack = 0, soil = 0;
        std::size_t n = 0;
        for (std::size_t i = 0; i < np; ++i) {
            if (seasons[i].basis == world::ClimateBasis::Missing) continue;
            const double t_snow = variant == 1 && environment.provinces[i].elevation.mean < 1000 ? -10.0 : -1.0;
            world::SeasonalParams q = world::usgs_reference_params(t_snow);
            const auto other = world::province_seasons(climate.provinces[i].climate, environment.provinces[i].terrain, map.provinces[i].label_point.lat, 0, q);
            for (std::size_t m = 0; m < 12; ++m) {
                demand += other.months[m].demand_mm;
                base_demand += seasons[i].months[m].demand_mm;
                pack += std::abs(other.months[m].snowpack_mm - seasons[i].months[m].snowpack_mm);
                soil += std::abs(other.months[m].soil - seasons[i].months[m].soil);
                ++n;
            }
            const int ice = std::max<int>(environment.provinces[i].surface.snow_ice, climate.provinces[i].elevation.ice_cells);
            u.perennial += other.perennial_snow ? 1 : 0;
            u.ice_and_perennial += other.perennial_snow && ice >= 500 ? 1 : 0;
            u.perennial_without_ice += other.perennial_snow && ice < 100 ? 1 : 0;
            if (climate.provinces[i].id == "rus_moskva") {
                u.moscow_april_mm = other.months[3].snowpack_mm;
                u.moscow_july_mm = other.months[6].snowpack_mm;
                u.moscow_snow_share_march = other.months[2].snow_share;
            }
            if (climate.provinces[i].id == "che_valais") {
                for (const auto& b : climate.provinces[i].climate.by_elevation) {
                    const double bin_snow = variant == 1 && world::kElevationBinEdges[b.bin] < 1000 ? -10.0 : -1.0;
                    if (world::elevation_seasons(climate.provinces[i].climate, environment.provinces[i].terrain, map.provinces[i].label_point.lat, b.bin, world::usgs_reference_params(bin_snow)).perennial_snow) {
                        u.valais_line_m = world::kElevationBinEdges[b.bin];
                        break;
                    }
                }
            }
        }
        const double count = static_cast<double>(std::max<std::size_t>(n, 1));
        u.demand_ratio = base_demand > 0 ? demand / base_demand : 0;
        u.snowpack_change_mm = pack / count;
        u.soil_change = soil / count;
        v.usgs.push_back(u);
    }

    // Adjacent provinces: a jump is explained by elevation, up to 8 C per km, or it is reported.
    std::vector<double> jumps;
    std::vector<WorstLink> links;
    for (const world::LinkEnvironment& l : environment.links) {
        if (l.a >= np || l.b >= np) continue;
        const auto& a = seasons[l.a];
        const auto& b = seasons[l.b];
        if (a.basis == world::ClimateBasis::Missing || b.basis == world::ClimateBasis::Missing) continue;
        double worst = 0;
        for (const std::size_t m : {std::size_t{0}, std::size_t{6}}) worst = std::max(worst, std::abs(a.months[m].mean_c - b.months[m].mean_c));
        const double dz = std::abs(environment.provinces[l.a].elevation.mean - environment.provinces[l.b].elevation.mean) / 1000.0;
        ++v.links_checked;
        v.links_over_5c += worst > 5 ? 1 : 0;
        jumps.push_back(worst);
        const bool compact = environment.provinces[l.a].elevation.cells < kCompactCells && environment.provinces[l.b].elevation.cells < kCompactCells;
        v.compact_links += compact ? 1 : 0;
        v.compact_unexplained += compact && worst > 5 + 8 * dz ? 1 : 0;
        if (worst > 5 + 8 * dz) {
            ++v.links_unexplained;
            links.push_back({climate.provinces[l.a].id, climate.provinces[l.b].id, worst, dz});
        }
    }
    v.link_p50 = at_share(jumps, 0.5);
    v.link_p99 = at_share(jumps, 0.99);
    std::sort(links.begin(), links.end(), [](const WorstLink& x, const WorstLink& y) {
        if (x.difference_c != y.difference_c) return x.difference_c > y.difference_c;
        return x.a + x.b < y.a + y.b;
    });
    if (links.size() > 15) links.resize(15);
    v.worst_links = links;

    std::ostringstream r;
    r << "Seasonal climate model: reference 1991-2020 (CHELSA V2.1), no historical anomaly\n";
    r << "Provinces " << v.provinces << ": spatial mean " << v.province_means << ", point sample " << v.point_samples << ", missing " << v.missing << "\n";
    r << "Model fingerprint: " << std::hex << v.fingerprint << std::dec << "\n\n";

    r << "Stations (model minus station, C; elevation bin of the station, then whole province; rain model / station)\n";
    for (const ClimateStation& st : stations) {
        StationCheck c;
        c.id = st.id;
        const auto found = index.find(st.province);
        if (found == index.end() || seasons[found->second].basis == world::ClimateBasis::Missing) {
            r << "  " << st.id << ": province " << st.province << " not found\n";
            v.stations.push_back(c);
            continue;
        }
        const std::size_t i = found->second;
        const auto bin = world::elevation_seasons(climate.provinces[i].climate, environment.provinces[i].terrain, map.provinces[i].label_point.lat, bin_of(st.elevation_m), params);
        const auto& whole = seasons[i];
        c.jan_province_error = whole.months[0].mean_c - st.jan[0];
        c.jul_province_error = whole.months[6].mean_c - st.jul[0];
        if (bin.basis != world::ClimateBasis::Missing) {
            c.bin_found = true;
            c.jan_error = bin.months[0].mean_c - st.jan[0];
            c.jul_error = bin.months[6].mean_c - st.jul[0];
            c.rain_ratio = bin.annual_rain_mm / st.annual_mm;
        }
        r << "  " << st.id << " (" << st.province << ", bin " << bin_of(st.elevation_m) << (c.bin_found ? "" : " absent") << "): jan " << fixed(c.jan_error) << " / " << fixed(c.jan_province_error) << ", jul " << fixed(c.jul_error) << " / "
          << fixed(c.jul_province_error) << ", rain " << fixed(c.rain_ratio, 2) << "\n";
        v.stations.push_back(c);
    }

    r << "\nHemispheres: warmest month in Jun-Aug " << v.north_summer_ok << " of " << v.north_checked << " north of 23.5; in Dec-Feb " << v.south_summer_ok << " of " << v.south_checked << " south of -23.5\n";
    r << "Koppen main class, same as Beck et al. 2018: " << v.koppen_same << " of " << v.koppen_checked << " (rows Beck, columns model, A B C D E)\n";
    for (std::size_t a = 0; a < 5; ++a) {
        r << "  " << static_cast<char>('A' + a);
        for (std::size_t b = 0; b < 5; ++b) r << " " << v.koppen_table[a][b];
        r << "\n";
    }
    r << "Temperature against elevation inside a province, median, C per km: january " << fixed(v.gradient_median_jan, 2) << ", july " << fixed(v.gradient_median_jul, 2) << " (" << v.gradient_provinces << " provinces); Alps, july " << fixed(v.gradient_alps_jul, 2) << "\n";
    r << "Plain warmer than mountain in July: " << v.plain_warmer << " of " << v.plain_mountain_checked << "\n";
    r << "Annual range at 40-55 degrees under 500 m, by median distance from open water: ";
    const std::array<const char*, 4> names{"<100 km", "100-500", "500-1000", ">1000"};
    for (std::size_t k = 0; k < 4; ++k) r << names[k] << " " << fixed(v.range_by_distance[k]) << " C (" << v.count_by_distance[k] << ")" << (k < 3 ? "; " : "\n");
    r << "Adjacent provinces, largest difference of january or july: " << v.links_checked << " links, median " << fixed(v.link_p50) << " C, 99% " << fixed(v.link_p99) << " C, over 5 C " << v.links_over_5c << ", not explained by elevation " << v.links_unexplained << "\n";
    r << "  both provinces under about 35 000 km2: " << v.compact_links << " links, not explained by elevation " << v.compact_unexplained << "\n";
    for (const WorstLink& l : v.worst_links) r << "  " << l.a << " / " << l.b << ": " << fixed(l.difference_c) << " C, elevation " << fixed(l.elevation_km, 2) << " km\n";
    r << "Mean soil water: annual rain over 1500 mm " << fixed(v.wet_mean_soil, 2) << ", under 250 mm " << fixed(v.dry_mean_soil, 2) << "\n";
    r << "Order low <= mean <= high broken in " << v.order_violations << " province-months; index out of 0-1: " << v.inactive << "; perennial snow in " << v.perennial << " provinces\n\n";

    r << "Permanent ice (WorldCover) over half of the province: " << v.ice_provinces << ", with perennial snow in the model " << v.ice_and_perennial << "; perennial with under a tenth in ice: " << v.perennial_without_ice << ":" << v.perennial_without_ice_names << "\n";
    r << "Lowest elevation bin with perennial snow in the model:\n";
    for (const auto& s : v.snowlines) r << "  " << s.province << ": " << (s.lower_edge_m < 0 ? std::string("none") : std::to_string(s.lower_edge_m) + " m") << "\n";
    r << "Sensitivity, parameter +-20 %: mean absolute change per province-month of saturation potential, drought, snowpack mm, frost potential\n";
    for (const auto& s : v.sensitivity) r << "  " << s.parameter << ": " << fixed(s.saturation, 3) << " " << fixed(s.drought, 3) << " " << fixed(s.snowpack_mm, 1) << " " << fixed(s.frost, 3) << "\n";
    r << "\nThe water balance of McCabe and Markstrom 2007 against the configuration in use\n";
    for (const auto& u : v.usgs) {
        r << "  " << u.name << ": annual demand ratio " << fixed(u.demand_ratio, 2) << ", snowpack change " << fixed(u.snowpack_change_mm) << " mm, soil change " << fixed(u.soil_change, 3) << ", perennial " << u.perennial << " (with ice " << u.ice_and_perennial << ", without " << u.perennial_without_ice << "), Moscow snowpack april " << fixed(u.moscow_april_mm, 0) << " mm, july " << fixed(u.moscow_july_mm, 1) << " mm, snow share of march " << fixed(u.moscow_snow_share_march, 2) << ", Valais line " << u.valais_line_m << " m\n";
    }
    r << "\n";

    r << "Places: month, mean C, low, high, rain mm | frost potential, snow share, snowpack mm, soil, saturation potential, thermal load, drought, inland ice potential cm\n";
    const std::array<const char*, 28> places{"prt_lisboa", "rus_moskva", "milano", "aosta", "aut_tirol", "fra_vaucluse", "fra_drome", "che_valais", "swe_skane", "swe_norrbotten", "grc_attiki", "ukr_kiev", "singapore", "bra_amazonas",
                                             "sau_ar_riyad", "chl_antofagasta", "grl_kommuneqarfik_sermersooq", "nor_svalbard", "rus_murmansk", "rus_sakha_yakutia", "ind_meghalaya", "vatican", "ata_antarctica", "padova", "venezia", "che_graubunden", "nor_finnmark", "rus_krasnoyarsk"};
    for (const char* id : places) {
        const auto found = index.find(id);
        if (found == index.end()) {
            r << id << ": absent\n";
            continue;
        }
        const auto& s = seasons[found->second];
        r << id << " [" << world::to_string(s.basis) << ", koppen " << s.koppen_main << ", range " << fixed(s.annual_range_c) << " C, rain " << fixed(s.annual_rain_mm, 0) << " mm, freezing months " << s.freezing_months << ", in a row " << s.longest_freeze_months << ", dry in a row " << s.longest_dry_months << ", perennial " << (s.perennial_snow ? "yes" : "no") << ", inland ice potential " << fixed(s.max_inland_ice_potential_cm, 0) << " cm]\n";
        for (const std::size_t m : {std::size_t{0}, std::size_t{3}, std::size_t{6}, std::size_t{9}}) {
            const auto& x = s.months[m];
            r << "  " << (m + 1) << ": " << fixed(x.mean_c) << " " << fixed(x.low_c) << " " << fixed(x.high_c) << " " << fixed(x.rain_mm, 0) << " | " << fixed(x.frost_potential, 2) << " " << fixed(x.snow_share, 2) << " " << fixed(x.snowpack_mm, 0) << " " << fixed(x.soil, 2) << " " << fixed(x.saturation_potential, 2) << " " << fixed(x.thermal_load, 2) << " " << fixed(x.drought, 2) << " " << fixed(x.inland_ice_potential_cm, 0) << "\n";
        }
    }
    v.report = r.str();
    return v;
}

}  // namespace aeternum::importer
