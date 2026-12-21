#pragma once

/// @file
/// collectors.TransactionRecorder: writes every sale and letting (SaleTransactions-run<n>.csv,
/// RentalTransactions-run<n>.csv) and the monthly frequency of bid-ups (NBidUpFrequency-run<n>.csv),
/// in Java's format.
///
/// Java's markets write their bid-up counts at the end of clearMarket; here the run passes each
/// market's counts (HousingMarket::getnBidUpFrequency) to recordNBidUpFrequency after clearing it.
///
/// Java prints a stack trace and carries on when a file cannot be opened; here that throws.

#include <array>
#include <cstdint>
#include <fstream>
#include <string>

#include "config/config.hpp"
#include "housing/housing_market.hpp"
#include "housing/market_interfaces.hpp"

namespace housing {
class HouseBidderRecord;
class HouseOfferRecord;
class MortgageAgreement;
}  // namespace housing

namespace housing::collectors {

/// collectors.TransactionRecorder: per-run files of sales, lettings and bid-up counts.
class TransactionRecorder {
public:
    /// outputFolder is the prefix of every file name, as in Java (so it ends with a separator).
    TransactionRecorder(const config::Config& config, std::string outputFolder,
                        const housing::RentalMarketStatsView& rentalMarketStats, const std::int32_t& time);

    /// Open this run's files (those config asks for) and write their headers.
    void openSingleRunFiles(std::int32_t nRun);

    /// A sale, if transactions are recorded from this month on. The buyer's new mortgage gives the
    /// mortgage columns; a seller that is not a household is the construction sector.
    void recordSaleTransaction(const housing::HouseBidderRecord& purchase, const housing::HouseOfferRecord& sale,
                               const housing::MortgageAgreement* mortgage);
    /// A letting, if transactions are recorded from this month on.
    void recordRentalTransaction(const housing::HouseBidderRecord& purchase, const housing::HouseOfferRecord& sale);

    /// One row of bid-up counts (needs recordNBidUpFrequency).
    void recordNBidUpFrequency(std::int32_t time,
                               const std::array<std::int32_t, housing::HousingMarket::kBidUpBins>& nBidUpFrequency);

    /// Close this run's files.
    void finishRun();

private:
    /// recordTransactions is set and the month is at least TIME_TO_START_RECORDING_TRANSACTIONS.
    [[nodiscard]] bool recordingTransactions() const;

    const config::Config* config_;
    std::string outputFolder_;
    const housing::RentalMarketStatsView* rentalMarketStats_;
    const std::int32_t* time_;
    std::ofstream saleTransactions_;
    std::ofstream rentalTransactions_;
    std::ofstream nBidUpFrequency_;
};

/// Open a file for writing, as Java's PrintWriter(name, "UTF-8"), or throw.
[[nodiscard]] std::ofstream openOutputFile(const std::string& name);

}  // namespace housing::collectors
