#include "lsm/land.hpp"
#include "check.hpp"
#include <random>
using namespace lsm;

int main() {
    LandParameters p{{40, 90}, 1, 10, 0.8, 0.5, 0.17};
    Weather w{10, 270, 0.002, 95000, 0, 290, 3, 4};
    auto s = initialize(p, 0);
    auto f = step_land(p, s, w);
    near(s.snow, 10);
    near(f.runoff(), 0);
    w.precipitation = 0;
    w.temperature = 281.15;
    f = step_land(p, s, w);
    near(f.melt, 1);
    near(s.storage() + f.runoff() + f.et, 10);
    w.temperature = 298.15;
    w.shortwave = 700;
    w.longwave = 340;
    auto dry = initialize(p, 0);
    f = step_land(p, dry, w);
    CHECK(f.potential_et > 0 && f.potential_et < 2);
    near(f.et, 0);
    auto wet = initialize(p, 1);
    double reference = step_land(p, wet, w).potential_et;
    w.v = 0;
    w.u = 5;
    near(step_land(p, wet, w).potential_et, reference);
    w.precipitation = 8;
    LandParameters rock{{0, 0}, 0, 0, 0, 0, 0.2};
    auto empty = initialize(rock, 0);
    near(step_land(rock, empty, w).surface, 8);

    std::mt19937 rng(42);
    p.capacity = {30, 30};
    s = initialize(p, 0.4);
    for (int i = 0; i < 10000; ++i) {
        w.precipitation = rng() % 7 == 0 ? rng() % 80 : 0;
        w.temperature = 260 + rng() % 50;
        double before = s.storage();
        f = step_land(p, s, w);
        near(before + w.precipitation, s.storage() + f.et + f.runoff());
        CHECK(f.et >= 0 && f.et <= f.potential_et + 1e-12 && f.runoff() >= 0);
        CHECK(s.snow >= 0 && s.canopy >= 0 && s.groundwater >= 0);
        for (auto m : s.soil)
            CHECK(m >= 0 && m <= 30);
    }
}
