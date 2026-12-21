#pragma once
#include <array>

namespace lsm {
// Accumulated mm in the preceding hour, K, kg/kg, Pa, W/m², W/m², m/s, m/s.
struct Weather {
    double precipitation{}, temperature{}, humidity{}, pressure{}, shortwave{}, longwave{}, u{},
        v{};
};

// Capacities and stores are catchment-equivalent water depths in mm.
struct LandParameters {
    std::array<double, 2> capacity{}; // 0–25 cm and 25–100 cm
    double soil_fraction{};
    double infiltration_mm_h{}; // per unit soil area
    double vegetation{};
    double forest{};
    double albedo{};
};

struct LandState {
    std::array<double, 2> soil{};
    double canopy{}, snow{}, groundwater{};
    double storage() const;
};

struct LandFlux {
    double precipitation{}, snow_in{}, melt{}, potential_et{}, et{}, surface{}, interflow{},
        baseflow{};
    double net_radiation{}; // hourly mean W/m²
    double runoff() const { return surface + interflow + baseflow; }
};

LandState initialize(const LandParameters &p, double saturation);
// Advance one catchment by one hour.
LandFlux step_land(const LandParameters &p, LandState &s, const Weather &w);
} // namespace lsm
