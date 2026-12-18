#pragma once

// Goodness-of-fit tests for the sampling tests (tests/random/distributions_test.cpp).
//
// Every test that uses these draws from a fixed seed, so it is deterministic: it passes or fails
// the same way every run. The significance level is 0.001, so a correct sampler fails a given
// check for about one seed in a thousand; a wrongly parameterised one fails by a wide margin.

#include <cstddef>
#include <functional>
#include <vector>

namespace housing::test {

/// Significance level of the checks below.
inline constexpr double kAlpha = 0.001;

/// Kolmogorov-Smirnov statistic: the largest gap between the empirical CDF of `samples` and
/// `cdf`. (The samples are sorted in place.)
[[nodiscard]] double ksStatistic(std::vector<double>& samples, const std::function<double(double)>& cdf);

/// The KS statistic a correct sampler stays below with probability 1 - kAlpha (asymptotic, good
/// for n above a few hundred).
[[nodiscard]] double ksCriticalValue(std::size_t n);

/// Pearson chi-square statistic of observed counts against expected counts.
[[nodiscard]] double chiSquare(const std::vector<double>& observed, const std::vector<double>& expected);

/// The chi-square statistic with `degreesOfFreedom` that a correct sampler stays below with
/// probability 1 - kAlpha (Wilson-Hilferty approximation).
[[nodiscard]] double chiSquareCriticalValue(std::size_t degreesOfFreedom);

}  // namespace housing::test
