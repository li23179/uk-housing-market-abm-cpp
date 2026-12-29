#pragma once

/// @file
/// A uniform draw on [0, 1).

#include <random>

namespace housing::utilities {

/// A uniform draw on [0, 1). std::uniform_real_distribution can return 1.0 (LWG 2524), which would
/// index past the end of a bin, so 1.0 is redrawn.
[[nodiscard]] inline double uniform01(std::mt19937_64& rng) {
    std::uniform_real_distribution<double> uniform(0.0, 1.0);
    double u = uniform(rng);
    while (u >= 1.0) u = uniform(rng);
    return u;
}

}  // namespace housing::utilities
