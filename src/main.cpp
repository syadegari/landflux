#include "lsm/input.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
using namespace lsm;
using namespace std::chrono;

void run(const std::string &basin, double saturation) {
    const auto forcing = load_forcing(std::cin);
    std::vector<LandState> states;
    double area = 0, previous = 0;
    for (const auto &unit : forcing.land) {
        states.push_back(initialize(unit.parameters, saturation));
        area += unit.area_m2;
        previous += states.back().storage() * unit.area_m2;
    }
    previous /= area;
    std::ostringstream daily, annual;
    daily << std::setprecision(15);
    annual << std::setprecision(15);
    daily << "date\tprecip_mm\tsnowfall_mm\tmelt_mm\tet_mm\tpet_mm\tsurface_mm\tinterflow_mm\t"
             "baseflow_mm\trunoff_mm\tcanopy_mm\tswe_mm\tsoil_upper_mm\tsoil_lower_mm\t"
             "groundwater_mm\tnet_radiation_W_m2\tstorage_change_mm\tresidual_mm\n";
    annual << "water_year\tprecip_mm\tet_mm\trunoff_mm\tstorage_change_mm\tresidual_mm\n";

    double initial = previous, rain_and_snow = 0, evaporation = 0, runoff = 0;
    for (Day d = begin_day; d < end_day; d += days(1)) {
        // Each forcing timestamp ends an hour. Account for local 23/25-hour days.
        size_t first = forcing.index(midnight(d, basin) + hours(1));
        size_t last = forcing.index(midnight(d + days(1), basin));
        LandFlux total;
        LandState mean;
        for (size_t i = 0; i < states.size(); ++i) {
            const auto &unit = forcing.land[i];
            auto &s = states[i];
            double w = unit.area_m2 / area;
            for (size_t h = first; h <= last; ++h) {
                auto f = step_land(unit.parameters, s, forcing.mean(h, unit));
                total.precipitation += w * f.precipitation;
                total.snow_in += w * f.snow_in;
                total.melt += w * f.melt;
                total.et += w * f.et;
                total.potential_et += w * f.potential_et;
                total.surface += w * f.surface;
                total.interflow += w * f.interflow;
                total.baseflow += w * f.baseflow;
                total.net_radiation += w * f.net_radiation;
            }
            mean.soil[0] += w * s.soil[0];
            mean.soil[1] += w * s.soil[1];
            mean.canopy += w * s.canopy;
            mean.snow += w * s.snow;
            mean.groundwater += w * s.groundwater;
        }
        total.net_radiation /= last - first + 1;
        double change = mean.storage() - previous;
        previous = mean.storage();
        double residual = total.precipitation - total.et - total.runoff() - change;
        daily << date_string(d) << '\t' << total.precipitation << '\t' << total.snow_in << '\t'
              << total.melt << '\t' << total.et << '\t' << total.potential_et << '\t'
              << total.surface << '\t' << total.interflow << '\t' << total.baseflow << '\t'
              << total.runoff() << '\t' << mean.canopy << '\t' << mean.snow << '\t' << mean.soil[0]
              << '\t' << mean.soil[1] << '\t' << mean.groundwater << '\t' << total.net_radiation
              << '\t' << change << '\t' << residual << '\n';

        rain_and_snow += total.precipitation;
        evaporation += total.et;
        runoff += total.runoff();
        auto date = year_month_day(d);
        if (date.month() == September && date.day() == day(30)) {
            double delta = mean.storage() - initial;
            double error = rain_and_snow - evaporation - runoff - delta;
            annual << int(date.year()) << '\t' << rain_and_snow << '\t' << evaporation << '\t'
                   << runoff << '\t' << delta << '\t' << error << '\n';
            if (!std::isfinite(error) || std::abs(error) > std::max(1e-8, 1e-4 * rain_and_snow))
                throw std::runtime_error("Water balance failure in " + basin + " on " +
                                         date_string(d));
            initial = mean.storage();
            rain_and_snow = evaporation = runoff = 0;
        }
    }
    std::cout << daily.str() << '\n' << annual.str();
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::invalid_argument("Run the lsm launcher to supply land and weather data");
        const std::string basin = argv[1], value = argv[2];
        if (basin != "tn" && basin != "ca" && basin != "az")
            throw std::invalid_argument("Unknown basin " + basin);
        double saturation;
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, saturation);
        if (result.ec != std::errc{} || result.ptr != end || !(saturation >= 0 && saturation <= 1))
            throw std::invalid_argument("Initial saturation must be between 0 and 1");
        std::ios::sync_with_stdio(false);
        run(basin, saturation);
    } catch (const std::exception &e) {
        std::cerr << "lsm: " << e.what() << '\n';
        return 1;
    }
}
