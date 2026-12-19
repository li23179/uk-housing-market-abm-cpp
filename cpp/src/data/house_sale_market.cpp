#include "data/house_sale_market.hpp"

#include <boost/math/distributions/lognormal.hpp>

namespace housing::data {

HouseSaleMarket::HouseSaleMarket(const config::Config& config)
    : referencePrices_(setupReferencePrices(config.HOUSE_PRICES_SCALE, config.HOUSE_PRICES_SHAPE,
                                            config.derivedParams.N_QUALITIES)),
      referenceRentalPrices_(setupReferencePrices(config.RENTAL_PRICES_SCALE, config.RENTAL_PRICES_SHAPE,
                                                  config.derivedParams.N_QUALITIES)) {}

std::vector<double> HouseSaleMarket::setupReferencePrices(double scale, double shape, int nQualities) {
    const boost::math::lognormal distribution(scale, shape);
    std::vector<double> result(nQualities > 0 ? static_cast<std::size_t>(nQualities) : 0);
    for (int q = 0; q < nQualities; ++q) {
        result[static_cast<std::size_t>(q)] = boost::math::quantile(distribution, (q + 0.5) / nQualities);
    }
    return result;
}

}  // namespace housing::data
