#pragma once

/// @file
/// housing.IHouseOwner: what the sale and rental markets need from a seller or landlord, so that
/// households and the construction sector can both sell and let houses.

#include <memory>

namespace housing {

class House;
class HouseOfferRecord;
class PaymentAgreement;
class RentalAgreement;

class IHouseOwner {
public:
    virtual ~IHouseOwner() = default;
    /// Called when the owner sells a house.
    virtual void completeHouseSale(HouseOfferRecord& saleRecord) = 0;
    /// Called when a tenant moves out of a house the owner owns.
    virtual void endOfLettingAgreement(House& house, PaymentAgreement& contract) = 0;
    /// Called when the owner lets a house. The tenant and the landlord share the agreement.
    virtual void completeHouseLet(HouseOfferRecord& saleRecord, const std::shared_ptr<RentalAgreement>& rentalAgreement) = 0;
};

}  // namespace housing
