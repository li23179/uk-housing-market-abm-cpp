#pragma once

/// @file
/// housing.Construction: builds houses to keep the stock at its target and gives each, of random
/// quality, to a random household. Owns every House of the run and numbers them from 1.

#include <cstdint>
#include <memory>
#include <vector>

#include "housing/agents/environment.hpp"
#include "housing/contracts/house.hpp"
#include "housing/contracts/house_owner.hpp"

namespace housing {

/// The construction sector: builds and owns every house of a run.
class Construction : public IHouseOwner {
public:
    /// Builds for `households` (not owned), which receive the new houses.
    Construction(Environment& env, Population& households);

    /// Restart: no houses.
    void init();

    /// One month: build up to the target stock, giving each new house to a random household.
    void step();

    // IHouseOwner: never called (new houses go straight to households); they warn, as Java.

    /// Never called; prints a warning.
    void completeHouseSale(HouseOfferRecord& sale) override;
    /// Never called; prints a warning.
    void endOfLettingAgreement(House& house, PaymentAgreement& contract) override;
    /// Never called; prints a warning.
    void completeHouseLet(HouseOfferRecord& sale, const std::shared_ptr<RentalAgreement>& rentalAgreement) override;

    /// Houses built so far (none is ever demolished).
    [[nodiscard]] std::int32_t getHousingStock() const noexcept { return housingStock_; }
    /// Houses built this month.
    [[nodiscard]] std::int32_t getnNewBuild() const noexcept { return nNewBuild_; }
    /// Every house built so far, oldest first.
    [[nodiscard]] const std::vector<std::unique_ptr<House>>& houses() const noexcept { return houses_; }

private:
    Environment* env_;
    Population* households_;
    std::vector<std::unique_ptr<House>> houses_;
    std::int32_t housingStock_ = 0;
    std::int32_t nNewBuild_ = 0;
};

}  // namespace housing
