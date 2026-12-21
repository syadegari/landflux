#pragma once
#include <cmath>
#include <stdexcept>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition))                                                                          \
            throw std::runtime_error("Failed: " #condition);                                       \
    } while (false)

inline void near(double a, double b, double tol = 1e-10) {
    CHECK(std::abs(a - b) <= tol);
}
