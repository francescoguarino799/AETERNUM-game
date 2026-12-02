#pragma once
// Synthetic provinces with known months, for the tests of the march (E4.1, E4.2).

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "sim/date.hpp"
#include "sim/military.hpp"
#include "sim/movement_environment.hpp"

namespace sim = aeternum::sim;
namespace world = aeternum::world;

#ifndef AETERNUM_SOURCE_DIR
#define AETERNUM_SOURCE_DIR "."
#endif

namespace {

const std::filesystem::path kRoot = AETERNUM_SOURCE_DIR;

// January and July means of a sinusoidal year; rain a month.
std::array<world::MonthClimate, 12> year_of(double january_c, double july_c, double rain_mm) {
    std::array<world::MonthClimate, 12> out;
    for (int m = 0; m < 12; ++m) {
        const double t = (january_c + july_c) / 2 + (january_c - july_c) / 2 * std::cos(2 * 3.14159265358979 * m / 12);
        auto& x = out[static_cast<std::size_t>(m)];
        x.mean = static_cast<std::int16_t>(std::lround(t * 10));
        x.low = static_cast<std::int16_t>(std::lround((t - 5) * 10));
        x.high = static_cast<std::int16_t>(std::lround((t + 5) * 10));
        x.rain = static_cast<std::int16_t>(std::lround(rain_mm * 10));
    }
    return out;
}

const auto kCold = year_of(-12, 18, 60);    // a continental plain
const auto kMild = year_of(9, 25, 60);      // never below zero on average
const auto kWet = year_of(8, 16, 220);      // rain all year: the ground stays saturated
const auto kHigh = year_of(-12, 12, 110);   // high ground: snow in winter, none in summer
const auto kBrief = year_of(-1.5, 22, 60);  // below zero on average in January, and briefly

struct Place {
    std::string id;
    double lon = 0;
    std::array<world::MonthClimate, 12> months = kMild;
    int terrain = world::kPlain;  // the only class of the province
    int wetland = 0;              // thousandths of the area
};
struct Border {
    std::uint16_t a = 0, b = 0;
    std::int16_t low = 100;  // height of the lowest passage
    std::int16_t median = 100;
    bool range = false;
    int river_m = 0;  // measured width of a river cut by the line; 0 none
};

struct World {
    std::shared_ptr<sim::MovementGraph> graph;
    std::shared_ptr<const sim::MovementEnvironment> model;
};

sim::MilitaryRules real_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_military_rules(kRoot / "data/rules/military.json", log);
}

World make_world(const std::vector<Place>& places, const std::vector<Border>& borders, const sim::MovementEnvironmentRules& rules = real_rules().movement_environment) {
    std::vector<std::string> ids;
    std::vector<aeternum::geo::LonLat> points;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> links;
    sim::MovementEnvironment::Inputs in;
    for (const Place& p : places) {
        ids.push_back(p.id);
        points.push_back({p.lon, 50.0});
        world::ProvinceEnvironment e;
        e.id = p.id;
        e.terrain.status = world::DataStatus::Measured;
        e.terrain.share[static_cast<std::size_t>(p.terrain)] = 1000;
        e.surface.status = world::DataStatus::Measured;
        e.surface.wetland = static_cast<std::uint16_t>(p.wetland);
        in.environment.provinces.push_back(e);
        world::ProvinceExtra x;
        x.id = p.id;
        x.climate.status = world::DataStatus::Measured;
        x.climate.groups[0].share = 1000;
        x.climate.groups[0].months = p.months;
        const auto group = static_cast<std::size_t>(p.terrain + 1);
        x.climate.groups[group].share = 1000;
        x.climate.groups[group].months = p.months;
        in.climate.provinces.push_back(x);
    }
    for (const Border& b : borders) {
        links.emplace_back(b.a, b.b);
        world::LinkEnvironment l;
        l.a = b.a;
        l.b = b.b;
        l.border.status = world::DataStatus::Measured;
        l.border.low = b.low;
        l.border.median = b.low;
        l.border.climb_a = static_cast<std::int16_t>(b.low - b.median);
        l.border.climb_b = static_cast<std::int16_t>(b.low - b.median);
        l.relief.status = world::DataStatus::Derived;
        l.relief.crosses_range = b.range;
        if (b.river_m > 0) {
            l.crossing.presence = world::DataStatus::Derived;
            l.crossing.count = 1;
            l.crossing.width_status = world::DataStatus::Measured;
            l.crossing.width_m = static_cast<std::uint16_t>(b.river_m);
        }
        in.environment.links.push_back(l);
        // The passage reads the months of a high bin on both sides, as a real range would.
        if (b.range || b.low >= 1000) {
            for (const std::uint16_t side : {b.a, b.b}) {
                world::ElevationBinClimate bin;
                bin.bin = 9;  // from 2000 m
                bin.months = kHigh;
                auto& rows = in.climate.provinces[side].climate.by_elevation;
                if (rows.empty()) rows.push_back(bin);
            }
        }
    }
    World w;
    w.graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(ids, points, links));
    in.seasonal = world::SeasonalParams{};
    std::string error;
    w.model = sim::MovementEnvironment::build(*w.graph, std::move(in), rules, error);
    EXPECT_TRUE(w.model) << error;
    w.graph->set_time_model(w.model);
    return w;
}

int day_of(int year, int month, int day) { return sim::to_serial({year, month, day}); }

}  // namespace
