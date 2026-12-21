#include "lsm/input.hpp"
#include "check.hpp"
#include <iostream>
using namespace lsm;
using namespace std::chrono;

int main(int argc, char **argv) {
    CHECK(argc == 3);
    bool checked = false;
    struct Basin {
        std::string code;
        size_t catchments;
        double area_km2;
    };
    for (const auto &b :
         {Basin{"tn", 143, 274.50}, Basin{"ca", 239, 468.13}, Basin{"az", 20, 94.02}}) {
        if (b.code != argv[1])
            continue;
        checked = true;
        auto data = load_forcing(std::cin);
        CHECK(data.zones == 64 && data.land.size() == b.catchments);
        CHECK(data.first == Hour(begin_day) && data.samples.size() == 35073 * data.zones);
        if (b.code == "tn") {
            // Reference values at the largest hourly precipitation sample.
            // In particular, both radiation components and wind directions must stay distinct.
            const auto &w = data.samples.at(32779 * data.zones + 31);
            near(w.precipitation, 48.14423370361328);
            near(w.temperature, 295.3550720214844);
            near(w.humidity, 0.013649010099470615);
            near(w.pressure, 91002.03125);
            near(w.longwave, 415.0477294921875);
            near(w.shortwave, 323.8382263183594);
            near(w.u, -0.4512050151824951);
            near(w.v, 2.6332898139953613);
        }
        auto start = midnight(begin_day, b.code), stop = midnight(end_day, b.code);
        CHECK(data.index(stop) - data.index(start) == 35064);
        double area = 0;
        for (const auto &unit : data.land) {
            area += unit.area_m2;
            auto weather = data.mean(data.index(start + hours(1)), unit);
            CHECK(weather.temperature > 220 && weather.temperature < 330);
            initialize(unit.parameters, 0.5);
        }
        near(area / 1e6, b.area_km2, 0.005);
    }
    CHECK(checked);
    for (auto [d, h] :
         {std::pair{Day(2020y / March / 8), 23}, std::pair{Day(2020y / November / 1), 25}})
        CHECK(midnight(d + days(1), "ca") - midnight(d, "ca") == hours(h));
}
