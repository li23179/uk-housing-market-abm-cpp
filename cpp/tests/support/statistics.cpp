#include "support/statistics.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace housing::test {
namespace {

/// Upper-tail standard normal quantile for kAlpha = 0.001.
constexpr double kZ = 3.090232306167813;

}  // namespace

double ksStatistic(std::vector<double>& samples, const std::function<double(double)>& cdf) {
    if (samples.empty()) throw std::invalid_argument("ksStatistic: no samples");
    std::sort(samples.begin(), samples.end());
    const auto n = static_cast<double>(samples.size());
    double d = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double f = cdf(samples[i]);
        d = std::max({d, f - static_cast<double>(i) / n, static_cast<double>(i + 1) / n - f});
    }
    return d;
}

double ksCriticalValue(std::size_t n) {
    // P(sqrt(n) D > c) ~ 2 exp(-2 c^2)  =>  c = sqrt(-ln(alpha / 2) / 2)
    return std::sqrt(-std::log(kAlpha / 2.0) / 2.0) / std::sqrt(static_cast<double>(n));
}

double chiSquare(const std::vector<double>& observed, const std::vector<double>& expected) {
    if (observed.size() != expected.size()) throw std::invalid_argument("chiSquare: size mismatch");
    double sum = 0.0;
    for (std::size_t i = 0; i < observed.size(); ++i) {
        const double diff = observed[i] - expected[i];
        sum += diff * diff / expected[i];
    }
    return sum;
}

double chiSquareCriticalValue(std::size_t degreesOfFreedom) {
    const auto k = static_cast<double>(degreesOfFreedom);
    const double h = 2.0 / (9.0 * k);
    return k * std::pow(1.0 - h + kZ * std::sqrt(h), 3.0);
}

}  // namespace housing::test
