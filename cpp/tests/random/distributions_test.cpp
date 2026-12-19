// The distributions the model uses, from libraries: sampling from the standard <random>, CDFs and
// inverse CDFs from Boost.Math. These tests do not re-test the libraries; they check that we call
// them with the same meaning as the Java model's commons-math classes (same parameterisation,
// same edge cases), which is where a port can silently go wrong.

#include <catch2/catch_test_macros.hpp>

#include <boost/math/distributions/lognormal.hpp>
#include <boost/math/distributions/normal.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "support/statistics.hpp"

using namespace housing::test;

namespace {

constexpr std::size_t kSamples = 200000;

// Tolerance 
bool close(double expected, double actual, double relative) {
    return std::fabs(expected - actual) <= relative * std::fabs(expected);
}

}  // namespace

// Test 1: the standard normal quantile (inverse CDF).
//
// What:  quantile(p) is the z with P(Z <= z) = p. Compare Boost.Math's answer with values from a
//        different implementation (Python's statistics.NormalDist().inv_cdf, Wichura's AS241).
// Why:   every log-normal quantile below is built on this one, so it is checked first, against an
//        outside source rather than against itself.
// Fails: if Boost.Math is set up wrongly (e.g. a policy that trades accuracy for speed) or the
//        wrong header/distribution is used.
TEST_CASE("Boost.Math normal quantiles match an independent implementation", "[phase2][distributions]") {
    const boost::math::normal z;  // mean 0, standard deviation 1
    CHECK(boost::math::quantile(z, 0.5) == 0.0);                                // the median is exactly 0
    CHECK(close(1.9599639845400534, boost::math::quantile(z, 0.975), 1e-14));  // the familiar 1.96
    CHECK(close(-2.3263478740408408, boost::math::quantile(z, 0.01), 1e-14));  // lower tail
    CHECK(close(-8.222082216130437, boost::math::quantile(z, 1e-16), 1e-14));  // far tail: still accurate
    CHECK_THROWS_AS(boost::math::quantile(z, -0.1), std::domain_error);         // not a probability
}

// Test 2: the log-normal quantile, the one the model actually calls.
//
// What:  Java's HouseSaleMarket (reference prices) and HouseholdBehaviour (downpayments) call
//        commons-math LogNormalDistribution(scale, shape).inverseCumulativeProbability(p). The C++
//        will call boost::math::quantile(boost::math::lognormal(scale, shape), p). Check that the
//        two mean the same thing: in both, log(X) is normal with mean `scale` and standard
//        deviation `shape`, so quantile(p) must equal exp(scale + shape * z_p).
// How:   for parameter pairs taken from the real configs, at 999 probabilities spread over (0, 1):
//        the formula above, the median exp(scale), and the round trip cdf(quantile(p)) = p.
//        Then the edge cases, including where Boost.Math and commons-math behave differently.
// Fails: if the parameters are passed in the wrong order or with another meaning (e.g. the
//        variance instead of the standard deviation, or exp(scale) instead of scale).
TEST_CASE("Boost.Math lognormal(scale, shape) is commons-math's LogNormalDistribution(scale, shape)",
          "[phase2][distributions]") {
    // The standard log-normal, then values from the configs: house prices (v3.x), first-time-buyer
    // downpayments, and a rental-price scale
    for (const auto& [scale, shape] : {std::pair{0.0, 1.0}, {12.5485368828, 0.4709218593}, {10.35, 0.898},
                                       {6.26469, 1.0}}) {
        INFO("scale " << scale << ", shape " << shape);
        const boost::math::lognormal dist(scale, shape);
        const boost::math::normal z;
        CHECK(close(std::exp(scale), boost::math::quantile(dist, 0.5), 1e-15));  // the median
        for (int i = 1; i < 1000; ++i) {
            const double p = (i + 0.5) / 1001.0;
            // log(X) is normal with mean `scale` and standard deviation `shape`
            CHECK(close(std::exp(scale + shape * boost::math::quantile(z, p)), boost::math::quantile(dist, p), 1e-13));
            CHECK(close(p, boost::math::cdf(dist, boost::math::quantile(dist, p)), 1e-13));
        }
        CHECK(boost::math::cdf(dist, 0.0) == 0.0);       // a log-normal is never <= 0
        CHECK(boost::math::quantile(dist, 0.0) == 0.0);  // same as commons-math
    }
    // Where Boost.Math differs from commons-math, which returns +inf for p = 1. The model never
    // asks for p = 1: its probabilities are (q + 0.5) / N_QUALITIES and income percentiles drawn
    // on [0, 1).
    const boost::math::lognormal dist(0.0, 1.0);
    CHECK_THROWS_AS(boost::math::quantile(dist, 1.0), std::overflow_error);  // commons-math: +inf
    CHECK_THROWS_AS(boost::math::quantile(dist, 1.5), std::domain_error);    // not a probability
    CHECK_THROWS_AS(boost::math::lognormal(0.0, 0.0), std::domain_error);    // shape must be > 0
}

// Test 3: random log-normal draws.
//
// What:  Java draws log-normal values through commons-math; the C++ will use
//        std::lognormal_distribution(scale, shape). Check that its draws follow the same
//        distribution as Test 2's Boost.Math lognormal(scale, shape), i.e. the same as Java's.
// How:   draw 200,000 values with a fixed seed and run a Kolmogorov–Smirnov test: the largest gap
//        between the samples' empirical CDF and Boost.Math's exact CDF must be below the critical
//        value for α = 0.001 (about 0.0044 here). Fixed seed, so the result never changes from
//        run to run on one machine.
// Fails: if std::lognormal_distribution read (scale, shape) differently from Boost.Math and
//        commons-math. The KS test notices a shift or spread error of a few percent.
TEST_CASE("std::lognormal_distribution(scale, shape) samples Boost.Math's lognormal(scale, shape)",
          "[phase2][distributions][statistics]") {
    const double scale = 12.5485368828, shape = 0.4709218593;  // house prices, v3.x configs
    const boost::math::lognormal reference(scale, shape);
    std::mt19937_64 rng(17);
    std::lognormal_distribution<double> dist(scale, shape);
    std::vector<double> xs(kSamples);
    for (double& x : xs) x = dist(rng);
    const double d = ksStatistic(xs, [&](double x) { return boost::math::cdf(reference, x); });
    INFO("KS statistic " << d);
    CHECK(d < ksCriticalValue(kSamples));
}

// Test 4: random geometric draws (the number of bid-ups in market clearing).
//
// What:  Java's HousingMarket.clearMatches draws the number of bid-ups from commons-math
//        GeometricDistribution(p), which counts FAILURES before the first success:
//        P(X = k) = (1 - p)^k p for k = 0, 1, 2, ... Another common convention counts TRIALS
//        (k = 1, 2, ...), which would add one bid-up to every sale. Check that
//        std::geometric_distribution uses Java's convention.
// How:   draw 200,000 values with p = 0.25, count how often each k occurs (k >= 29 lumped
//        together), and compare with the exact probabilities using a chi-square test at
//        α = 0.001.
// Fails: if the convention differed (off by one) or p meant something else (e.g. 1 - p).
// Note:  std::geometric_distribution needs p < 1, but Java uses p = 1 when an offer has fewer
//        than 100 bids. The market code must return 0 for p = 1 itself (VERIFICATION.md).
TEST_CASE("std::geometric_distribution counts failures before the first success, like commons-math",
          "[phase2][distributions][statistics]") {
    const double p = 0.25;
    std::mt19937_64 rng(23);
    std::geometric_distribution<std::int32_t> dist(p);
    constexpr std::int32_t kCells = 30;  // the last cell collects k >= kCells - 1
    std::vector<double> observed(kCells, 0.0), expected(kCells, 0.0);
    for (std::size_t i = 0; i < kSamples; ++i) observed[static_cast<std::size_t>(std::min(dist(rng), kCells - 1))] += 1.0;
    for (std::int32_t k = 0; k < kCells; ++k) {
        // P(X = k) for each k, and P(X >= k) for the last, lumped cell
        const double pk = (k < kCells - 1) ? std::pow(1.0 - p, k) * p : std::pow(1.0 - p, k);
        expected[static_cast<std::size_t>(k)] = pk * static_cast<double>(kSamples);
    }
    const double chi2 = chiSquare(observed, expected);
    INFO("chi-square " << chi2);
    CHECK(chi2 < chiSquareCriticalValue(kCells - 1));
}
