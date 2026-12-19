#include "housing/construction.hpp"

#include <algorithm>
#include <iostream>
#include <random>

#include "housing/household.hpp"
#include "housing/housing_market_record.hpp"
#include "utilities/uniform.hpp"

namespace housing {

Construction::Construction(Environment& env, Population& households) : env_(&env), households_(&households) {
    init();
}

void Construction::init() {
    houses_.clear();
    onMarket_.clear();
    housingStock_ = 0;
    nNewBuild_ = 0;
}

void Construction::step() {
    const config::Config& c = env_->config;
    nNewBuild_ = 0;
    // Cut the price of houses still unsold from earlier months
    for (House* house : onMarket_) {
        env_->saleMarket.updateOffer(*house->getSaleRecord(), house->getSaleRecord()->getPrice() * 0.95);
    }
    // Target stock: houses per household times the population, up to the target population
    const auto population = static_cast<std::int32_t>(households_->size());
    const std::int32_t targetStock =
        static_cast<std::int32_t>(std::min(population, c.TARGET_POPULATION) * c.derivedParams.UK_HOUSES_PER_HOUSEHOLD);
    std::int32_t shortFall = targetStock - housingStock_;
    if (shortFall > 0) nNewBuild_ += shortFall;
    // Build the shortfall: each house of random quality goes to a random household, as if inherited
    // at the reference price of its quality
    while (shortFall > 0) {
        const auto quality = static_cast<std::int32_t>(utilities::uniform01(env_->rng) * c.derivedParams.N_QUALITIES);
        const auto id = static_cast<std::int32_t>(houses_.size()) + 1;
        House& newHouse = *houses_.emplace_back(std::make_unique<House>(id, quality));
        const auto heir = std::uniform_int_distribution<std::size_t>(0, households_->size() - 1)(env_->rng);
        (*households_)[heir]->inheritHouse(newHouse, env_->housingMarketStats.getReferencePriceForQuality(quality));
        ++housingStock_;
        --shortFall;
    }
}

void Construction::completeHouseSale(HouseOfferRecord& sale) {
    onMarket_.erase(std::remove(onMarket_.begin(), onMarket_.end(), &sale.getHouse()), onMarket_.end());
}

void Construction::endOfLettingAgreement(House& /*house*/, PaymentAgreement& /*contract*/) {
    std::cout << "Strange: a tenant is moving out of a house owned by the construction sector!\n";
}

void Construction::completeHouseLet(HouseOfferRecord& /*sale*/, const std::shared_ptr<RentalAgreement>& /*rentalAgreement*/) {
    std::cout << "Strange: the construction sector is trying to let a house!\n";
}

}  // namespace housing
