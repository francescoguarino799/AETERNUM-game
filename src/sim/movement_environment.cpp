#include "sim/movement_environment.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "sim/date.hpp"

namespace aeternum::sim {

namespace {

constexpr std::size_t kYearsKept = 3;  // a march reads this year and the next

std::int32_t milli(double v) { return static_cast<std::int32_t>(std::lround(v * 1000.0)); }
double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

// Group of the climate of each terrain class (world::ClimateGroup).
int group_of(int terrain) { return terrain + 1; }

// The highest bin of the province at or below the height; its lowest bin when all are above. No lapse
// rate: above the highest bin the highest stands, which may underrate the snow of a very high pass.
int bin_for(const world::ProvinceClimate& c, int height_m) {
    int best = -1;
    for (const world::ElevationBinClimate& b : c.by_elevation)
        if (world::kElevationBinEdges[b.bin] <= height_m) best = b.bin;
    if (best < 0 && !c.by_elevation.empty()) best = c.by_elevation.front().bin;
    return best;
}

int bin_slot(std::vector<std::uint8_t>& bins, int bin) {
    if (bin < 0) return -1;
    const auto it = std::find(bins.begin(), bins.end(), static_cast<std::uint8_t>(bin));
    if (it != bins.end()) return static_cast<int>(it - bins.begin());
    bins.push_back(static_cast<std::uint8_t>(bin));
    return static_cast<int>(bins.size()) - 1;
}

double river_days(const MovementEnvironmentRules& r, const world::EnvironmentDb& db, const world::RiverCrossing& c) {
    if (c.presence == world::DataStatus::Missing || c.count == 0) return 0;
    if (c.width_status == world::DataStatus::Measured) {
        for (const auto& k : r.river_classes)
            if (c.width_m >= k.from_m) return k.days;
        return 0;  // measured, and narrower than any class
    }
    if (c.river < db.rivers.size()) return db.rivers[c.river].scalerank <= r.major_river_rank ? r.major_river_days : r.minor_river_days;
    return r.minor_river_days;
}

// A month and the next or previous one around a day, with the share of the second.
struct Between {
    int year0 = 0, month0 = 0, year1 = 0, month1 = 0;  // months 0-11
    int numerator = 0, denominator = 1;
};
Between around(int day) {
    const Date d = from_serial(day);
    const int length = days_in_month(d.year, d.month);
    const int position = 2 * d.day - 1;  // half days from the start of the month; its middle is `length`
    Between b;
    if (position < length) {
        const int py = d.month == 1 ? d.year - 1 : d.year, pm = d.month == 1 ? 12 : d.month - 1;
        const int before = days_in_month(py, pm);
        b = {py, pm - 1, d.year, d.month - 1, before + position, before + length};
    } else {
        const int ny = d.month == 12 ? d.year + 1 : d.year, nm = d.month == 12 ? 1 : d.month + 1;
        b = {d.year, d.month - 1, ny, nm - 1, position - length, length + days_in_month(ny, nm)};
    }
    return b;
}

}  // namespace

std::string check_movement_environment(const MovementEnvironmentRules& r) {
    for (const double f : r.terrain_factor)
        if (f < 1) return "terrain factors must be at least 1";
    if (r.wetland_factor < 1 || r.range_factor < 1 || r.max_altitude_factor < 1 || r.max_climate_factor < 1 || r.max_total_factor < 1) return "factors and their ceilings must be at least 1";
    for (const double p : r.route_preference)
        if (p <= 0) return "route preferences must be above 0";
    for (const auto* a : {&r.snow_cover, &r.snow_depth})
        for (const double v : *a)
            if (v < 0) return "snow weights must not be negative";
    if (r.climb_km_per_1000m < 0 || r.high_per_1000m < 0 || r.freeze < 0 || r.mud < 0 || r.wetland_mud < 0 || r.passage_snow_cover < 0 || r.passage_snow_depth < 0) return "weights must not be negative";
    if (r.deep_snow_mm <= 0 || r.passage_km < 0) return "deep_snow_mm above 0, passage_km not negative";
    if (r.max_passage_share < 0 || r.max_passage_share > 1 || r.bare_drainage < 0 || r.bare_drainage > 1 || r.ice_relief < 0 || r.ice_relief > 1) return "shares must be in 0-1";
    if (r.ice_full_cm <= r.ice_from_cm || r.ice_from_cm < 0) return "ice limits out of order";
    if (r.major_river_days < 0 || r.minor_river_days < 0 || r.extra_river_days < 0 || r.high_water < 0) return "river days must not be negative";
    double last = -1;
    bool first = true;
    for (const auto& k : r.river_classes) {
        if (k.days < 0 || (!first && k.from_m >= last)) return "river classes must go from the widest down, with days not negative";
        last = k.from_m;
        first = false;
    }
    return {};
}

std::shared_ptr<const MovementEnvironment> MovementEnvironment::build(const MovementGraph& graph, Inputs in, const MovementEnvironmentRules& rules, std::string& error) {
    if (const std::string bad = check_movement_environment(rules); !bad.empty()) {
        error = bad;
        return nullptr;
    }
    const std::size_t n = graph.vertex_count();
    if (in.environment.provinces.size() != n || in.climate.provinces.size() != n) {
        error = "the environment data have another number of provinces than the map";
        return nullptr;
    }
    for (std::size_t i = 0; i < n; ++i)
        if (in.environment.provinces[i].id != graph.id(static_cast<int>(i)) || in.climate.provinces[i].id != graph.id(static_cast<int>(i))) {
            error = "the environment data are not in the order of the map at " + graph.id(static_cast<int>(i));
            return nullptr;
        }
    std::shared_ptr<MovementEnvironment> m(new MovementEnvironment());
    m->rules_ = rules;
    m->seasonal_ = in.seasonal;
    m->environment_ = std::move(in.environment);
    m->climate_ = std::move(in.climate);
    if (rules.use_history && in.history) {
        bool same = in.history->climate_fingerprint == m->climate_.fingerprint && in.history->provinces.size() == n;
        for (std::size_t i = 0; same && i < n; ++i) same = in.history->provinces[i].id == graph.id(static_cast<int>(i));
        if (same) m->history_ = std::move(in.history);
    }
    m->latitude_.resize(n);
    m->provinces_.resize(n);
    m->links_.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        m->latitude_[i] = graph.point(static_cast<int>(i)).lat;
        Province& p = m->provinces_[i];
        const world::ProvinceEnvironment& e = m->environment_.provinces[i];
        double total = 0;
        if (e.terrain.status != world::DataStatus::Missing)
            for (std::size_t c = 0; c < 4; ++c) {
                p.weight[c] = e.terrain.share[c] * rules.route_preference[c];
                total += p.weight[c];
            }
        // Nothing classified (ice sheets, missing data): no terrain cost, and climate from the whole province.
        if (total <= 0) {
            p.weight = {1, 0, 0, 0};
            total = 1;
        }
        double geography = 0;
        for (std::size_t c = 0; c < 4; ++c) {
            p.weight[c] /= total;
            geography += p.weight[c] * rules.terrain_factor[c];
        }
        const double wetland = e.surface.status == world::DataStatus::Missing ? 0.0 : e.surface.wetland / 1000.0;
        p.geography = geography * (1.0 + wetland * (rules.wetland_factor - 1.0));
    }
    // The static part of each link, in both directions.
    std::map<std::pair<int, int>, std::size_t> by_pair;
    for (std::size_t l = 0; l < m->environment_.links.size(); ++l) by_pair[{m->environment_.links[l].a, m->environment_.links[l].b}] = l;
    for (int a = 0; a < static_cast<int>(n); ++a)
        for (const int b : graph.neighbours(a)) {
            Link link;
            link.other = b;
            link.km = graph.link_km(a, b);
            const Province& pa = m->provinces_[static_cast<std::size_t>(a)];
            const Province& pb = m->provinces_[static_cast<std::size_t>(b)];
            link.geography = (pa.geography + pb.geography) / 2.0;
            const auto found = by_pair.find({std::min(a, b), std::max(a, b)});
            if (found != by_pair.end()) {
                const world::LinkEnvironment& e = m->environment_.links[found->second];
                const world::LinkPassage passage = world::link_passage(m->environment_, m->climate_, found->second);
                if (passage.status != world::DataStatus::Missing && e.border.status != world::DataStatus::Missing) {
                    // climb_* = lowest point of the border minus the median of the province.
                    const int median_from = e.border.low - (a == e.a ? e.border.climb_a : e.border.climb_b);
                    const double ascent = std::max(0, passage.height_m - median_from);
                    const bool on_passage = e.relief.crosses_range || passage.height_m >= rules.passage_from_m;
                    if (on_passage && link.km > 0) link.passage_share = std::min(rules.max_passage_share, rules.passage_km / link.km);
                    double altitude = 1.0 + ascent / 1000.0 * rules.climb_km_per_1000m / std::max(1.0, link.km);
                    altitude += link.passage_share * rules.high_per_1000m * std::max(0.0, passage.height_m - rules.high_from_m) / 1000.0;
                    if (e.relief.crosses_range) altitude *= rules.range_factor;
                    link.altitude = std::min(altitude, rules.max_altitude_factor);
                    if (link.passage_share > 0) {
                        link.passage_from = bin_slot(m->provinces_[static_cast<std::size_t>(a)].bins, bin_for(m->climate_.provinces[static_cast<std::size_t>(a)].climate, passage.height_m));
                        link.passage_to = bin_slot(m->provinces_[static_cast<std::size_t>(b)].bins, bin_for(m->climate_.provinces[static_cast<std::size_t>(b)].climate, passage.height_m));
                    }
                }
                // The widest river of the line between the provinces or of their border: one river is
                // not crossed twice because it appears in both measures.
                double days = river_days(rules, m->environment_, e.crossing);
                if (e.along.share >= rules.along_share_from) days = std::max(days, river_days(rules, m->environment_, e.along));
                if (e.crossing.count > 1) days += rules.extra_river_days * (e.crossing.count - 1);
                link.crossing_days = days;
            }
            m->links_[static_cast<std::size_t>(a)].push_back(link);
        }
    return m;
}

const MovementEnvironment::Link* MovementEnvironment::find_link(int from, int to) const {
    if (from < 0 || static_cast<std::size_t>(from) >= links_.size()) return nullptr;
    for (const Link& l : links_[static_cast<std::size_t>(from)])
        if (l.other == to) return &l;
    return nullptr;
}

std::shared_ptr<const MovementEnvironment::ProvinceYear> MovementEnvironment::make_year(int province, const world::ClimateAnomaly* anomaly) const {
    const auto i = static_cast<std::size_t>(province);
    const Province& p = provinces_[i];
    const world::ProvinceEnvironment& e = environment_.provinces[i];
    const world::ProvinceClimate& c = climate_.provinces[i].climate;
    const double lat = latitude_[i];
    auto out = std::make_shared<ProvinceYear>();
    out->ground.fill(1000);
    out->passage.assign(p.bins.size(), {});
    for (auto& row : out->passage) row.fill(1000);
    const ThermalDay mild;
    out->low.fill(mild.low);
    out->high.fill(mild.high);
    out->mean.fill(mild.mean);
    out->snow.fill(mild.snow);
    out->drought.fill(mild.drought);
    out->passage_low.assign(p.bins.size(), {});
    for (auto& row : out->passage_low) row.fill(mild.low);
    const world::SeasonalClimate whole = world::province_seasons(c, e.terrain, lat, 0, seasonal_, anomaly);
    if (whole.basis == world::ClimateBasis::Missing) return out;  // a missing value is no winter: the factor stays 1
    const auto& rules = rules_;
    // A month's mean value holds at its middle; snow is a state at the end of the month.
    const auto mid = [](const world::SeasonalClimate& s, int m, double world::SeasonalMonth::*field) {
        const auto& months = s.months;
        return (months[static_cast<std::size_t>((m + 11) % 12)].*field + months[static_cast<std::size_t>(m)].*field) / 2.0;
    };
    const double wetland = e.surface.status == world::DataStatus::Missing ? 0.0 : e.surface.wetland / 1000.0;
    const double bare = e.surface.status == world::DataStatus::Missing ? 0.0 : e.surface.bare / 1000.0;
    std::array<double, 12> ground{}, low{}, high{};
    for (int t = 0; t < 4; ++t) {
        const double weight = p.weight[static_cast<std::size_t>(t)];
        if (weight <= 0) continue;
        world::SeasonalClimate group = world::province_seasons(c, e.terrain, lat, group_of(t), seasonal_, anomaly);
        const world::SeasonalClimate& s = group.basis == world::ClimateBasis::Missing ? whole : group;
        for (int m = 0; m < 12; ++m) {
            const world::SeasonalMonth& sm = s.months[static_cast<std::size_t>(m)];
            const double cover = mid(s, m, &world::SeasonalMonth::snow_cover);
            const double depth = std::min(1.0, mid(s, m, &world::SeasonalMonth::snowpack_mm) / rules.deep_snow_mm);
            const double wet = sm.mud_potential * (1.0 + wetland * rules.wetland_mud) * (1.0 - bare * rules.bare_drainage);
            ground[static_cast<std::size_t>(m)] += weight * (1.0 + rules.snow_cover[static_cast<std::size_t>(t)] * cover + rules.snow_depth[static_cast<std::size_t>(t)] * depth + rules.freeze * sm.freeze_potential + rules.mud * wet);
            low[static_cast<std::size_t>(m)] += weight * sm.low_c;
            high[static_cast<std::size_t>(m)] += weight * sm.high_c;
        }
    }
    const double mean_runoff = [&] {
        double sum = 0;
        for (const world::SeasonalMonth& sm : whole.months) sum += sm.runoff_mm;
        return sum / 12.0;
    }();
    for (int m = 0; m < 12; ++m) {
        const auto k = static_cast<std::size_t>(m);
        const world::SeasonalMonth& sm = whole.months[k];
        out->ground[k] = milli(ground[k]);
        out->low[k] = static_cast<std::int32_t>(std::lround(low[k] * 10.0));
        out->high[k] = static_cast<std::int32_t>(std::lround(high[k] * 10.0));
        out->mean[k] = static_cast<std::int32_t>(std::lround(sm.mean_c * 10.0));
        out->snow[k] = milli(mid(whole, m, &world::SeasonalMonth::snow_cover));
        out->drought[k] = milli(clamp01(sm.drought));
        out->anomaly[k] = sm.anomaly_applied;
        out->high_water[k] = mean_runoff > 0 ? milli(clamp01(sm.runoff_mm / mean_runoff - 1.0)) : 0;
        // Cold is not ice: the month must be frozen on average and the cold season long enough to
        // grow it. The coefficient comes from one lake, and a river flows: an exploratory index.
        out->ice[k] = sm.mean_c < 0 ? milli(clamp01((sm.inland_ice_potential_cm - rules.ice_from_cm) / (rules.ice_full_cm - rules.ice_from_cm))) : 0;
    }
    for (std::size_t b = 0; b < p.bins.size(); ++b) {
        const world::SeasonalClimate s = world::elevation_seasons(c, e.terrain, lat, p.bins[b], seasonal_, anomaly);
        if (s.basis == world::ClimateBasis::Missing) continue;
        for (int m = 0; m < 12; ++m) {
            const double cover = mid(s, m, &world::SeasonalMonth::snow_cover);
            const double depth = std::min(1.0, mid(s, m, &world::SeasonalMonth::snowpack_mm) / rules.deep_snow_mm);
            const double frost = s.months[static_cast<std::size_t>(m)].freeze_potential;
            out->passage[b][static_cast<std::size_t>(m)] = milli(1.0 + rules.passage_snow_cover * cover + rules.passage_snow_depth * depth + rules.freeze * frost);
            out->passage_low[b][static_cast<std::size_t>(m)] = static_cast<std::int32_t>(std::lround(s.months[static_cast<std::size_t>(m)].low_c * 10.0));
        }
    }
    return out;
}

const MovementEnvironment::ProvinceYear& MovementEnvironment::year_of(int province, int year) const {
    const auto i = static_cast<std::size_t>(province);
    Province& p = provinces_[i];
    if (!p.reference) p.reference = make_year(province, nullptr);
    if (!history_ || year < history_->first_year || year > history_->last_year) return *p.reference;
    for (const auto& [y, data] : p.years)
        if (y == year) return *data;
    // The Constrained mode: only the months with relatively high support (docs/environment.md).
    const world::ClimateAnomaly anomaly = world::year_anomaly(*history_, i, year);
    bool any = false;
    for (std::size_t m = 0; m < 12; ++m) any = any || anomaly.temperature_c[m] || anomaly.rain_ratio[m];
    auto data = any ? make_year(province, &anomaly) : p.reference;
    if (p.years.size() >= kYearsKept) p.years.erase(p.years.begin());
    p.years.emplace_back(year, data);
    return *p.years.back().second;
}

MovementEnvironment::MonthValue MovementEnvironment::month_value(int from, const Link& link, int year, int month) const {
    const auto k = static_cast<std::size_t>(month);
    const ProvinceYear& a = year_of(from, year);
    const ProvinceYear& b = year_of(link.other, year);
    MonthValue v;
    const std::int64_t ground = (static_cast<std::int64_t>(a.ground[k]) + b.ground[k]) / 2;
    std::int64_t passage = ground;
    if (link.passage_share > 0) {
        const std::int32_t pa = link.passage_from >= 0 ? a.passage[static_cast<std::size_t>(link.passage_from)][k] : a.ground[k];
        const std::int32_t pb = link.passage_to >= 0 ? b.passage[static_cast<std::size_t>(link.passage_to)][k] : b.ground[k];
        passage = std::max(pa, pb);
    }
    const std::int64_t share = milli(link.passage_share);
    v.climate = static_cast<std::int32_t>(std::clamp<std::int64_t>((ground * (1000 - share) + passage * share) / 1000, 1000, milli(rules_.max_climate_factor)));
    // Both banks must hold the ice; either one may bring the flood.
    const std::int64_t high = std::max(a.high_water[k], b.high_water[k]);
    const std::int64_t ice = std::min(a.ice[k], b.ice[k]);
    v.crossing = static_cast<std::int32_t>((1000 + high * milli(rules_.high_water) / 1000) * (1000 - ice * milli(rules_.ice_relief) / 1000) / 1000);
    v.anomaly = a.anomaly[k] || b.anomaly[k];
    return v;
}

sim::LegCost MovementEnvironment::combine(const Link& link, double base_days, const MonthValue& v0, const MonthValue& v1, int numerator, int denominator) const {
    LegCost c;
    c.base_days = base_days;
    c.geography = link.geography;
    c.altitude = link.altitude;
    const auto between = [&](std::int32_t x, std::int32_t y) {
        return static_cast<double>(static_cast<std::int64_t>(x) * (denominator - numerator) + static_cast<std::int64_t>(y) * numerator) / denominator / 1000.0;
    };
    c.climate = between(v0.climate, v1.climate);
    c.crossing_days = link.crossing_days * between(v0.crossing, v1.crossing);
    c.anomaly = v0.anomaly || v1.anomaly;
    c.total_days = base_days * std::min(c.geography * c.altitude * c.climate, rules_.max_total_factor) + c.crossing_days;
    return c;
}

LegCost MovementEnvironment::cost(int from, int to, double base_days, int day) const {
    const Link* link = find_link(from, to);
    if (!link) {
        LegCost c;
        c.base_days = c.total_days = base_days;
        return c;
    }
    if (day == kNoDay) return combine(*link, base_days, {}, {}, 0, 1);
    const Between b = around(day);
    return combine(*link, base_days, month_value(from, *link, b.year0, b.month0), month_value(from, *link, b.year1, b.month1), b.numerator, b.denominator);
}

double MovementEnvironment::leg_days(int from, int to, double base_days, int day) const { return cost(from, to, base_days, day).total_days; }

int MovementEnvironment::march_days(int from, int to, double base_days, int first_day, std::int64_t progress) const {
    const Link* link = find_link(from, to);
    if (!link) return LegTimeModel::march_days(from, to, base_days, first_day, progress);
    // The months change far more rarely than the days: each pair is read once.
    MonthValue v0, v1;
    int year0 = 0, month0 = -1, year1 = 0, month1 = -1;
    int days = 0;
    for (int day = first_day; progress < kLegWhole; ++day, ++days) {
        const Between b = around(day);
        if (b.year0 != year0 || b.month0 != month0 || b.year1 != year1 || b.month1 != month1) {
            v0 = month_value(from, *link, b.year0, b.month0);
            v1 = month_value(from, *link, b.year1, b.month1);
            year0 = b.year0;
            month0 = b.month0;
            year1 = b.year1;
            month1 = b.month1;
        }
        progress += leg_step_for(combine(*link, base_days, v0, v1, b.numerator, b.denominator).total_days);
    }
    return days;
}

int MovementEnvironment::difficulty_permille(int from, int to, int day) const {
    const LegCost c = cost(from, to, 1.0, day);
    return std::max(1000, milli(std::min(c.geography * c.altitude * c.climate, rules_.max_total_factor)));
}

int MovementEnvironment::harshness_permille(int province, int day) const {
    if (province < 0 || static_cast<std::size_t>(province) >= provinces_.size() || day == kNoDay) return 1000;
    const Between b = around(day);
    const std::int64_t v0 = year_of(province, b.year0).ground[static_cast<std::size_t>(b.month0)];
    const std::int64_t v1 = year_of(province, b.year1).ground[static_cast<std::size_t>(b.month1)];
    return std::max(1000, static_cast<int>((v0 * (b.denominator - b.numerator) + v1 * b.numerator) / b.denominator));
}

ThermalDay MovementEnvironment::forecast_day(int province, int day) const {
    if (province < 0 || static_cast<std::size_t>(province) >= provinces_.size() || day == kNoDay) return {};
    const Between b = around(day);
    (void)year_of(province, b.year0);  // makes the reference if it is not there yet
    const ProvinceYear& y = *provinces_[static_cast<std::size_t>(province)].reference;
    const auto mix = [&](const std::array<std::int32_t, 12>& v) {
        return static_cast<int>((static_cast<std::int64_t>(v[static_cast<std::size_t>(b.month0)]) * (b.denominator - b.numerator) + static_cast<std::int64_t>(v[static_cast<std::size_t>(b.month1)]) * b.numerator) / b.denominator);
    };
    ThermalDay out;
    out.low = mix(y.low);
    out.high = mix(y.high);
    out.mean = mix(y.mean);
    out.snow = mix(y.snow);
    out.drought = mix(y.drought);
    return out;
}

ThermalDay MovementEnvironment::thermal_day(int province, int to, int day) const {
    if (province < 0 || static_cast<std::size_t>(province) >= provinces_.size() || day == kNoDay) return {};
    const Between b = around(day);
    const Link* link = to >= 0 ? find_link(province, to) : nullptr;
    const auto at = [&](int year, int month) {
        const auto k = static_cast<std::size_t>(month);
        const ProvinceYear& here = year_of(province, year);
        std::array<std::int64_t, 5> v{here.low[k], here.high[k], here.mean[k], here.snow[k], here.drought[k]};
        if (link) {
            // On the march: half the leg in each province, the stretch of the passage in its own cold.
            const ProvinceYear& there = year_of(link->other, year);
            const std::int64_t low = (v[0] + there.low[k]) / 2;
            std::int64_t pass = low;
            if (link->passage_from >= 0) pass = std::min<std::int64_t>(pass, here.passage_low[static_cast<std::size_t>(link->passage_from)][k]);
            if (link->passage_to >= 0) pass = std::min<std::int64_t>(pass, there.passage_low[static_cast<std::size_t>(link->passage_to)][k]);
            const std::int64_t share = milli(link->passage_share);
            v[0] = (low * (1000 - share) + pass * share) / 1000;
            v[1] = (v[1] + there.high[k]) / 2;
        }
        return v;
    };
    const auto v0 = at(b.year0, b.month0), v1 = at(b.year1, b.month1);
    ThermalDay out;
    out.low = static_cast<int>((v0[0] * (b.denominator - b.numerator) + v1[0] * b.numerator) / b.denominator);
    out.high = static_cast<int>((v0[1] * (b.denominator - b.numerator) + v1[1] * b.numerator) / b.denominator);
    out.mean = static_cast<int>((v0[2] * (b.denominator - b.numerator) + v1[2] * b.numerator) / b.denominator);
    out.snow = static_cast<int>((v0[3] * (b.denominator - b.numerator) + v1[3] * b.numerator) / b.denominator);
    out.drought = static_cast<int>((v0[4] * (b.denominator - b.numerator) + v1[4] * b.numerator) / b.denominator);
    return out;
}

void attach_movement_environment(MovementGraph& graph, const std::filesystem::path& root, const MovementEnvironmentRules& rules, geo::IssueLog& log) {
    if (!rules.enabled) return;
    std::string error;
    const std::filesystem::path build = root / "data/geo/build";
    auto environment = world::read_environment(build / "environment.aeenv", error);
    auto climate = environment ? world::read_climate(build / "climate.aeclim", error) : std::nullopt;
    auto seasonal = climate ? world::load_seasonal_params(root / "data/geo/climate_model.json", error) : std::nullopt;
    if (!seasonal) {
        log.warn("movement.environment", "movement without environment: " + error);
        return;
    }
    MovementEnvironment::Inputs in;
    in.environment = std::move(*environment);
    in.climate = std::move(*climate);
    in.seasonal = *seasonal;
    if (rules.use_history) {
        std::string history_error;
        in.history = world::read_climate_history(build / "climate_history.aehist", history_error);
        if (!in.history) log.warn("movement.history", "movement on the modern climate only: " + history_error);
    }
    auto model = MovementEnvironment::build(graph, std::move(in), rules, error);
    if (!model) {
        log.warn("movement.environment", "movement without environment: " + error);
        return;
    }
    if (rules.use_history && !model->has_history()) log.warn("movement.history", "movement on the modern climate only: the history was not built for this climate");
    graph.set_time_model(std::move(model));
}

}  // namespace aeternum::sim
