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

/// A house: fixed id and quality, its owner and resident, and its records on the markets.
class House {
public:
    /// A new house (the construction sector numbers them from 1); quality is a band in [0, N_QUALITIES).
    House(std::int32_t iid, std::int32_t quality) : id(iid), quality_(quality) {}

    /// On the sale market.
    [[nodiscard]] bool isOnMarket() const noexcept { return saleRecord_ != nullptr; }
    /// Its offer on the sale market, or null.
    [[nodiscard]] HouseOfferRecord* getSaleRecord() const noexcept { return saleRecord_; }
    /// Its offer on the rental market, or null.
    [[nodiscard]] HouseOfferRecord* getRentalRecord() const noexcept { return rentalRecord_; }
    /// On the rental market.
    [[nodiscard]] bool isOnRentalMarket() const noexcept { return rentalRecord_ != nullptr; }
    /// The sale market listed it (called by the market).
    void putForSale(HouseOfferRecord* saleRecord) noexcept { saleRecord_ = saleRecord; }
    /// Off the sale market (withdrawn or sold).
    void resetSaleRecord() noexcept { saleRecord_ = nullptr; }
    /// The rental market listed it (called by the market).
    void putForRent(HouseOfferRecord* rentalRecord) noexcept { rentalRecord_ = rentalRecord; }
    /// Off the rental market (withdrawn or let).
    void resetRentalRecord() noexcept { rentalRecord_ = nullptr; }

    /// Quality band, fixed for life.
    [[nodiscard]] std::int32_t getQuality() const noexcept { return quality_; }

    IHouseOwner* owner = nullptr;   ///< a household, or the construction sector
    Household* resident = nullptr;  ///< the owner-occupier or tenant, or null if empty
    const std::int32_t id;          ///< unique within a run

private:
    HouseOfferRecord* saleRecord_ = nullptr;
    HouseOfferRecord* rentalRecord_ = nullptr;
    std::int32_t quality_;
};

/// Orders houses by id, as Java's TreeMap<House, ...> does (Household keeps its houses in one, and
/// iterates over them in this order).
struct HouseIdLess {
    /// a->id < b->id.
    bool operator()(const House* a, const House* b) const noexcept { return a->id < b->id; }
};

}  // namespace housing
