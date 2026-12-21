#include "lsm/input.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace lsm {
using namespace std::chrono;
Hour midnight(Day day, const std::string &basin) {
    if (basin == "tn")
        return day + hours(5);
    if (basin == "az")
        return day + hours(7);
    if (basin != "ca")
        throw std::invalid_argument("Unknown basin " + basin);
    // Pacific civil midnight still uses the old offset on the DST transition day.
    auto y = year_month_day(day).year();
    return day +
           hours(day > Day(y / March / Sunday[2]) && day <= Day(y / November / Sunday[1]) ? 7 : 8);
}
std::string date_string(Day day) {
    auto d = year_month_day(day);
    std::ostringstream s;
    s << int(d.year()) << '-' << std::setfill('0') << std::setw(2) << unsigned(d.month()) << '-'
      << std::setw(2) << unsigned(d.day());
    return s.str();
}

namespace {
// Binary fields use little-endian byte order, without native struct padding.
template <typename T> void read_values(std::istream &input, T *values, size_t count = 1) {
    auto bytes = reinterpret_cast<char *>(values);
    if (!input.read(bytes, count * sizeof(T)))
        throw std::runtime_error("Incomplete input stream");
    if constexpr (std::endian::native == std::endian::big)
        for (size_t i = 0; i < count; ++i)
            std::reverse(bytes + i * sizeof(T), bytes + (i + 1) * sizeof(T));
}

template <typename T> T read_value(std::istream &input) {
    T value;
    read_values(input, &value);
    return value;
}

std::uint32_t row_count(std::istream &input) {
    auto count = read_value<std::uint32_t>(input);
    if (!count || count > 1000000)
        throw std::runtime_error("Invalid land table size");
    return count;
}

struct Soil {
    double top, bottom, rate;
};
std::map<int, Soil> read_soils(std::istream &input) {
    std::map<int, Soil> soils;
    for (auto n = row_count(input); n; --n) {
        auto key = read_value<std::int32_t>(input);
        auto upper = read_value<double>(input);
        auto total = read_value<double>(input);
        char code[4]{};
        read_values(input, code, 3);
        Soil value{};
        // Rock, rubble and water map units have no reported storage.
        if (!std::isnan(total)) {
            if (!std::isfinite(total) || !std::isfinite(upper) || upper < 0 || total < upper)
                throw std::runtime_error("Invalid soil storage");
            value.top = 10 * upper;
            value.bottom = 10 * total - value.top;
            // Illustrative infiltration rates by hydrologic soil group (mm/h).
            std::string_view group(code);
            value.rate = group == "A"    ? 25
                         : group == "B"  ? 12
                         : group == "C"  ? 5
                         : group.empty() ? 8
                                         : 2;
        }
        if (!soils.emplace(key, value).second)
            throw std::runtime_error("Duplicate soil unit");
    }
    return soils;
}
std::vector<Catchment> read_land(std::istream &input, const std::map<int, size_t> &zones) {
    std::map<int, size_t> index;
    std::vector<Catchment> land;
    for (auto n = row_count(input); n; --n) {
        if (!index.emplace(read_value<std::int32_t>(input), land.size()).second)
            throw std::runtime_error("Duplicate catchment");
        auto &p = land.emplace_back().parameters;
        std::array<double, 9> cover;
        read_values(input, cover.data(), cover.size());
        for (auto &pct : cover) {
            if (!(pct >= 0 && pct <= 100))
                throw std::runtime_error("Invalid land cover percentage");
            pct /= 100;
        }
        auto [decid, mixed, conif, shrub, grass, crop, hay, woody, herb] = cover;
        p.forest = std::clamp(decid + mixed + conif, 0., 1.);
        p.vegetation = std::clamp(p.forest + shrub + grass + crop + hay + woody + herb, 0., 1.);
        p.albedo = 0.23 - 0.09 * p.forest;
    }
    std::vector<double> soil_sum(land.size()), zone_sum(land.size());
    auto soils = read_soils(input);
    for (auto n = row_count(input); n; --n) {
        auto i = index.at(read_value<std::int32_t>(input));
        auto &p = land[i].parameters;
        Soil s = soils.at(read_value<std::int32_t>(input));
        double w = read_value<double>(input);
        if (!std::isfinite(w) || w <= 0)
            throw std::runtime_error("Invalid soil weight");
        soil_sum[i] += w;
        if (s.rate == 0)
            continue;
        p.soil_fraction += w;
        p.capacity[0] += w * s.top;
        p.capacity[1] += w * s.bottom;
        p.infiltration_mm_h += w * s.rate;
    }
    for (auto n = row_count(input); n; --n) {
        auto i = index.at(read_value<std::int32_t>(input));
        auto zone = zones.at(read_value<std::int32_t>(input));
        double area = read_value<double>(input);
        double w = read_value<double>(input);
        if (!std::isfinite(w) || !std::isfinite(area) || w <= 0 || area <= 0)
            throw std::runtime_error("Invalid zone weight or area");
        land[i].area_m2 += area;
        land[i].weather.push_back({zone, w});
        zone_sum[i] += w;
    }
    for (auto [id, i] : index) {
        if (std::abs(soil_sum[i] - 1) > 1e-8 || std::abs(zone_sum[i] - 1) > 1e-8)
            throw std::runtime_error("Missing or inconsistent weights for " + std::to_string(id));
        auto &p = land[i].parameters;
        if (p.soil_fraction > 0)
            p.infiltration_mm_h /= p.soil_fraction;
        p.soil_fraction = std::min(p.soil_fraction, 1.0);
    }
    return land;
}

} // namespace

Forcing load_forcing(std::istream &input) {
    static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    char magic[8];
    if (!input.read(magic, 8) || std::string_view(magic, 8) != "LFLUX002")
        throw std::runtime_error("Invalid forcing stream header");
    std::uint32_t nt, nz;
    std::int64_t first;
    read_values(input, &nt);
    read_values(input, &nz);
    read_values(input, &first);
    // Bound the allocation before reading the arrays from the pipe.
    if (!nt || !nz || std::uint64_t(nt) * nz > (1u << 24))
        throw std::runtime_error("Invalid forcing dimensions");
    const Hour start{seconds(first)};
    if (first % 3600 || start < Day(year{1} / January / 1) ||
        start >= Day(year{10000} / January / 1))
        throw std::runtime_error("Invalid first UTC hour");

    std::vector<std::int32_t> ids(nz);
    read_values(input, ids.data(), ids.size());
    std::map<int, size_t> columns;
    for (size_t i = 0; i < nz; ++i)
        if (!columns.emplace(ids[i], i).second)
            throw std::runtime_error("Duplicate forcing zone");
    const size_t count = size_t(nt) * nz;
    Forcing data{start, nz, std::vector<Weather>(count), read_land(input, columns)};
    std::vector<float> buffer(count);
    auto load = [&](const char *name, double Weather::*field, double low, double high) {
        read_values(input, buffer.data(), buffer.size());
        for (size_t j = 0; j < buffer.size(); ++j) {
            if (!(buffer[j] >= low && buffer[j] <= high))
                throw std::runtime_error(std::string("Invalid weather value for ") + name);
            data.samples[j].*field = buffer[j];
        }
    };
    load("precipitation", &Weather::precipitation, 0, 1000);
    load("air_temperature", &Weather::temperature, 180, 350);
    load("specific_humidity", &Weather::humidity, 0, 0.1);
    load("surface_pressure", &Weather::pressure, 30000, 115000);
    load("longwave_down", &Weather::longwave, 0, 1000);
    load("shortwave_down", &Weather::shortwave, 0, 1600);
    load("eastward_wind", &Weather::u, -150, 150);
    load("northward_wind", &Weather::v, -150, 150);
    if (input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing bytes after weather fields");
    return data;
}

size_t Forcing::index(Hour end) const {
    auto dt = end - first;
    if (dt < seconds(0) || dt % hours(1) != seconds(0) ||
        size_t(dt / hours(1)) >= samples.size() / zones)
        throw std::out_of_range("Forcing time outside file");
    return dt / hours(1);
}
Weather Forcing::mean(size_t hour, const Catchment &unit) const {
    Weather result{};
    for (auto [col, w] : unit.weather) {
        const auto &x = samples[hour * zones + col];
        result.precipitation += w * x.precipitation;
        result.temperature += w * x.temperature;
        result.humidity += w * x.humidity;
        result.pressure += w * x.pressure;
        result.shortwave += w * x.shortwave;
        result.longwave += w * x.longwave;
        result.u += w * x.u;
        result.v += w * x.v;
    }
    return result;
}

} // namespace lsm
