#pragma once

/// @file
/// housing.Construction: the construction sector. Each month it builds the houses needed to keep
/// the housing stock at its target (houses per household times the population, up to the target
/// population) and gives each new house, of random quality, to a random household as an
/// inheritance.
///
/// It owns every House of the run. Java numbers houses from a static counter (++id_pool, so the
/// first is 1); here the counter belongs to the run's construction sector.

#include <cstdint>
#include <memory>
#include <vector>

#include "housing/environment.hpp"
#include "housing/house.hpp"
#include "housing/house_owner.hpp"

namespace housing {

class Construction : public IHouseOwner {
public:
    Construction(Environment& env, Population& households);

    /// Start of a simulation: no houses
    /// (a new object starts there; call init() only to restart a simulation on the same object).
    void init();

    /// One month: cut the price of its unsold houses by 5%, then build up to the target stock.
    void step();

    void completeHouseSale(HouseOfferRecord& sale) override;
    void endOfLettingAgreement(House& house, PaymentAgreement& contract) override;
    void completeHouseLet(HouseOfferRecord& sale, const std::shared_ptr<RentalAgreement>& rentalAgreement) override;

    [[nodiscard]] std::int32_t getHousingStock() const noexcept { return housingStock_; }
    [[nodiscard]] std::int32_t getnNewBuild() const noexcept { return nNewBuild_; }
    /// Every house built so far, oldest first.
    [[nodiscard]] const std::vector<std::unique_ptr<House>>& houses() const noexcept { return houses_; }

private:
    Environment* env_;
    Population* households_;
    std::vector<std::unique_ptr<House>> houses_;
    /// Houses it offers for sale itself, in insertion order. Nothing adds to it (as in Java: new
    /// houses go to households), so it stays empty.
    std::vector<House*> onMarket_;
    std::int32_t housingStock_ = 0;
    std::int32_t nNewBuild_ = 0;
};

}  // namespace housing
