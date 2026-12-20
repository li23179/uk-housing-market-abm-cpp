#pragma once

/// @file
/// housing.House: a house, its quality band, owner and resident, and its records on the sale and
/// rental markets.
///
/// Java numbers houses from a static counter (++id_pool, so the first house is 1) reset at the
/// start of each simulation. Here the id is passed in: whoever creates houses for a run keeps
/// the counter, so runs on different threads never share one.
///
/// All pointers are non-owning; null means none (Java null).

#include <cstdint>

namespace housing {

class Household;
class HouseOfferRecord;
class IHouseOwner;

class House {
public:
    House(std::int32_t iid, std::int32_t quality) : id(iid), quality_(quality) {}

    [[nodiscard]] bool isOnMarket() const noexcept { return saleRecord_ != nullptr; }
    [[nodiscard]] HouseOfferRecord* getSaleRecord() const noexcept { return saleRecord_; }
    [[nodiscard]] HouseOfferRecord* getRentalRecord() const noexcept { return rentalRecord_; }
    [[nodiscard]] bool isOnRentalMarket() const noexcept { return rentalRecord_ != nullptr; }
    void putForSale(HouseOfferRecord* saleRecord) noexcept { saleRecord_ = saleRecord; }
    void resetSaleRecord() noexcept { saleRecord_ = nullptr; }
    void putForRent(HouseOfferRecord* rentalRecord) noexcept { rentalRecord_ = rentalRecord; }
    void resetRentalRecord() noexcept { rentalRecord_ = nullptr; }

    [[nodiscard]] std::int32_t getQuality() const noexcept { return quality_; }

    IHouseOwner* owner = nullptr;
    Household* resident = nullptr;
    const std::int32_t id;

private:
    HouseOfferRecord* saleRecord_ = nullptr;
    HouseOfferRecord* rentalRecord_ = nullptr;
    std::int32_t quality_;
};

/// Orders houses by id, as Java's TreeMap<House, ...> does (Household keeps its houses in one, and
/// iterates over them in this order).
struct HouseIdLess {
    bool operator()(const House* a, const House* b) const noexcept { return a->id < b->id; }
};

}  // namespace housing
