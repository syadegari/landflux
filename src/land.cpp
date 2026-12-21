#include "lsm/land.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lsm {
double LandState::storage() const { return canopy + snow + groundwater + soil[0] + soil[1]; }

LandState initialize(const LandParameters &p, double saturation) {
    if (!(saturation >= 0 && saturation <= 1))
        throw std::invalid_argument("Invalid initial land state");
    LandState s;
    for (size_t i = 0; i < p.capacity.size(); ++i) {
        double c = p.capacity[i];
        if (!(c >= 0 && std::isfinite(c)))
            throw std::invalid_argument("Invalid soil capacity");
        s.soil[i] = c * saturation;
    }
    return s;
}

namespace {
// Bulk Penman–Monteith in SI units. Approximate skin temperature by air
// temperature and neglect ground heat storage in this diagnostic.
double potential_et(const Weather &w, double net_radiation) {
    constexpr double cp = 1004, lambda = 2.45e6, epsilon = 0.622;
    double c = w.temperature - 273.15;
    double es = 610.8 * std::exp(17.27 * c / (c + 237.3));
    double slope = 4098 * es / ((c + 237.3) * (c + 237.3));
    double ea = w.pressure * w.humidity / (epsilon + (1 - epsilon) * w.humidity);
    double rho = w.pressure / (287.05 * w.temperature);
    double gamma = cp * w.pressure / (epsilon * lambda);
    // Neutral reference canopy. Convert 10 m wind to 2 m.
    double ra = 208 / std::max(0.1, 0.748 * std::hypot(w.u, w.v));
    double latent = (slope * net_radiation + rho * cp * std::max(0.0, es - ea) / ra) /
                    (slope + gamma * (1 + 70 / ra));
    return std::max(0.0, latent) * 3600 / lambda;
}
double withdraw(double &store, double requested) {
    double amount = std::min(store, requested);
    store -= amount;
    return amount;
}
} // namespace

LandFlux step_land(const LandParameters &p, LandState &s, const Weather &w) {
    LandFlux f;
    double c = w.temperature - 273.15;
    f.precipitation = w.precipitation;
    f.snow_in = w.precipitation * std::clamp((2 - c) / 2, 0.0, 1.0);
    s.snow += f.snow_in;
    f.melt = withdraw(s.snow, std::max(0.0, c) * 3 / 24);
    double albedo = s.snow > 0 ? 0.65 : p.albedo;
    double t2 = w.temperature * w.temperature;
    f.net_radiation = (1 - albedo) * w.shortwave + 0.97 * (w.longwave - 5.670374419e-8 * t2 * t2);
    f.potential_et = potential_et(w, f.net_radiation);

    double rain = w.precipitation - f.snow_in;
    double interception =
        std::min(rain * p.vegetation, std::max(0.0, p.vegetation + p.forest - s.canopy));
    s.canopy += interception;
    f.et = withdraw(s.canopy, f.potential_et);
    double liquid = rain - interception + f.melt;
    double wetness = p.capacity.front() > 0 ? s.soil.front() / p.capacity.front() : 1;
    double inflow = p.soil_fraction * std::min(liquid, p.infiltration_mm_h * (1 - 0.9 * wetness));
    f.surface = liquid - inflow;

    // Pass excess down through successive layers. A missing soil profile
    // contributes direct runoff only. Never count drainage as new precipitation.
    for (size_t i = 0; i < s.soil.size(); ++i) {
        auto &store = s.soil[i];
        double capacity = p.capacity[i];
        if (capacity == 0)
            continue;
        double accepted = std::min(inflow, std::max(0.0, capacity - store));
        store += accepted;
        inflow -= accepted;
        double stress = std::min(1.0, 2 * store / capacity);
        double exposed = i == 0 ? p.soil_fraction : std::min(p.vegetation, p.soil_fraction);
        f.et += withdraw(store, std::max(0.0, f.potential_et - f.et) * stress * exposed);
        double saturation = store / capacity;
        // Nonlinear lateral flow above a wetness threshold.
        double excess = std::max(0.0, (saturation - 0.65) / 0.35);
        f.interflow += withdraw(store, store * excess * excess / 48);
        double drainage = store * saturation * saturation / 240;
        if (i + 1 == s.soil.size())
            s.groundwater += withdraw(store, drainage);
        else {
            // Reserve room for incident water before transferring drainage.
            double room = std::max(0.0, p.capacity[i + 1] - s.soil[i + 1] - inflow);
            inflow += withdraw(store, std::min(room, drainage));
        }
    }
    f.surface += inflow;
    f.baseflow = withdraw(s.groundwater, s.groundwater * (-std::expm1(-1.0 / (24 * 30))));
    return f;
}
} // namespace lsm
