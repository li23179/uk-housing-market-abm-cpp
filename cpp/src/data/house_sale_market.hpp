#pragma once

/// @file
/// data.HouseSaleMarket: reference sale price and rent per quality band, the mid-band quantiles of
/// log-normal price and rent distributions.

#include <vector>

#include "config/config.hpp"

namespace housing::data {

/// data.HouseSaleMarket: reference sale prices and rents per quality band.
class HouseSaleMarket {
public:
    /// From HOUSE/RENTAL_PRICES_SCALE/SHAPE and N_QUALITIES; throws std::domain_error if a shape <= 0.
    explicit HouseSaleMarket(const config::Config& config);

    /// Quantiles (q + 0.5) / nQualities of a log-normal (scale = mean of log, shape = sd of log),
    /// by Boost.Math; within about 1e-9 of commons-math.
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
