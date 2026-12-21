#pragma once
#include "lsm/land.hpp"
#include <chrono>
#include <iosfwd>
#include <string>
#include <vector>

namespace lsm {
using Day = std::chrono::sys_days;
using Hour = std::chrono::sys_seconds;
inline constexpr Day begin_day{std::chrono::year{2017} / 10 / 1};
inline constexpr Day end_day{std::chrono::year{2021} / 10 / 1};
Hour midnight(Day day, const std::string &basin);
std::string date_string(Day day);

struct Weight {
    size_t column;
    double fraction;
};
struct Catchment {
    LandParameters parameters;
    std::vector<Weight> weather;
    double area_m2{};
};

struct Forcing {
    Hour first;
    size_t zones;
    std::vector<Weather> samples;
    std::vector<Catchment> land;
    Weather mean(size_t hour, const Catchment &unit) const;
    size_t index(Hour end) const;
};
Forcing load_forcing(std::istream &input);
} // namespace lsm
