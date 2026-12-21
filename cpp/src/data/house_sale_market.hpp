#pragma once

/// @file
/// data.HouseSaleMarket: the reference sale and rental price of each house quality band, the
/// quantiles at the middle of each band of log-normal house and rental price distributions.

#include <vector>

#include "config/config.hpp"

namespace housing::data {

/// data.HouseSaleMarket: reference sale prices and rents per quality band.
class HouseSaleMarket {
public:
    /// Uses HOUSE_PRICES_SCALE/SHAPE, RENTAL_PRICES_SCALE/SHAPE and derived N_QUALITIES. Throws
    /// std::domain_error if a shape is not positive.
    explicit HouseSaleMarket(const config::Config& config);

    /// Quantile (q + 0.5) / nQualities, q = 0 ... nQualities - 1, of the log-normal distribution
    /// with this scale (mean of the log) and shape (standard deviation of the log), the
    /// parameterisation of commons-math LogNormalDistribution. Computed with Boost.Math; agrees
    /// with commons-math to about 1e-9 relative, the accuracy of commons-math's own solver.
    [[nodiscard]] static std::vector<double> setupReferencePrices(double scale, double shape, int nQualities);

    /// Reference sale price of each quality band, cheapest first.
    [[nodiscard]] const std::vector<double>& getReferencePricePerQuality() const noexcept { return referencePrices_; }
    /// Reference monthly rent of each quality band, cheapest first.
    [[nodiscard]] const std::vector<double>& getReferenceRentalPricePerQuality() const noexcept {
        return referenceRentalPrices_;
    }

private:
    std::vector<double> referencePrices_;
    std::vector<double> referenceRentalPrices_;
};

}  // namespace housing::data
