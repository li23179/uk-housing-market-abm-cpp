#include "housing/markets/housing_market_record.hpp"

#include <iostream>

#include "housing/contracts/house.hpp"

namespace housing {

//----- HousingMarketRecord -----//

double HousingMarketRecord::getYield() const {
    std::cout << "Strange: The program shouldn't have entered here!" << std::endl;
    return 0.0;
}

// A NaN price is unordered against everything, which std::set and std::sort treat as equivalent.

std::partial_ordering HousingMarketRecord::PQComparator::XYCompare(const HousingMarketRecord* arg0,
                                                                   const HousingMarketRecord* arg1) const {
    if (const auto c = arg0->getPrice() <=> arg1->getPrice(); c != 0) return c;
    if (const auto c = arg1->getQuality() <=> arg0->getQuality(); c != 0) return c;  // note the reverse order
    return arg0->getId() <=> arg1->getId();
}

std::partial_ordering HousingMarketRecord::PQComparator::XCompare(const HousingMarketRecord* arg0,
                                                                  const HousingMarketRecord* arg1) const {
    return arg0->getPrice() <=> arg1->getPrice();
}

std::partial_ordering HousingMarketRecord::PQComparator::YCompare(const HousingMarketRecord* arg0,
                                                                  const HousingMarketRecord* arg1) const {
    return arg0->getQuality() <=> arg1->getQuality();
}

std::partial_ordering HousingMarketRecord::PYComparator::XYCompare(const HousingMarketRecord* arg0,
                                                                   const HousingMarketRecord* arg1) const {
    if (const auto c = arg0->getPrice() <=> arg1->getPrice(); c != 0) return c;
    if (const auto c = arg1->getYield() <=> arg0->getYield(); c != 0) return c;  // note the reverse order
    return arg0->getId() <=> arg1->getId();
}

std::partial_ordering HousingMarketRecord::PYComparator::XCompare(const HousingMarketRecord* arg0,
                                                                  const HousingMarketRecord* arg1) const {
    return arg0->getPrice() <=> arg1->getPrice();
}

std::partial_ordering HousingMarketRecord::PYComparator::YCompare(const HousingMarketRecord* arg0,
                                                                  const HousingMarketRecord* arg1) const {
    return arg0->getYield() <=> arg1->getYield();
}

//----- HouseOfferRecord -----//

HouseOfferRecord::HouseOfferRecord(std::int32_t id, House& house, double price, bool BTLOffer, std::int32_t time,
                                   const OfferYieldSource& yieldSource)
    : HousingMarketRecord(id, price),
      house_(&house),
      yieldSource_(&yieldSource),
      initialListedPrice_(price),
      tInitialListing_(time),
      BTLOffer_(BTLOffer) {
    matchedBids_.reserve(8);
    recalculateHouseSpecificYield(price);
}

void HouseOfferRecord::recalculateHouseSpecificYield(double price) {
    const std::int32_t q = house_->getQuality();
    if (price > 0) {
        houseSpecificYield_ =
            yieldSource_->getAvFlowYieldForQuality(q) * yieldSource_->getExpAvSalePriceForQuality(q) / price;
    }
}

std::int32_t HouseOfferRecord::getQuality() const { return house_->getQuality(); }

void HouseOfferRecord::setPrice(double newPrice) {
    HousingMarketRecord::setPrice(newPrice);
    recalculateHouseSpecificYield(newPrice);
}

//----- HouseBidderRecord -----//

std::partial_ordering HouseBidderRecord::PComparator::compare(const HouseBidderRecord* arg0,
                                                             const HouseBidderRecord* arg1) const {
    if (const auto c = arg0->getPrice() <=> arg1->getPrice(); c != 0) return c;
    return arg0->getId() <=> arg1->getId();
}

}  // namespace housing
