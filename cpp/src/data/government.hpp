#pragma once

/// @file
/// data.Government: income tax and national insurance bands and rates, read from
/// config.DATA_TAX_RATES and config.DATA_NATIONAL_INSURANCE_RATES.

#include <filesystem>
#include <vector>

#include "config/config.hpp"

namespace housing::data {

/// A tax schedule: band lower limits and the rate from each limit up.
struct BandsAndRates {
    std::vector<double> bands;  ///< lower limit of each band
    std::vector<double> rates;  ///< rate applying from that limit up
};

/// data.Government: income tax and national insurance schedules.
class Government {
public:
    /// Reads config.DATA_TAX_RATES and config.DATA_NATIONAL_INSURANCE_RATES.
    explicit Government(const config::Config& config);

    /// Read "band, rate" lines; lines starting with '#' are comments. Throws std::runtime_error
    /// if the file cannot be read or has an empty line (Java: StringIndexOutOfBoundsException),
    /// std::out_of_range for a line without a rate, and std::invalid_argument for a value that is
    /// not a number (Java prints the error and skips that value, which misaligns bands and rates).
    [[nodiscard]] static BandsAndRates readBandsAndRates(const std::filesystem::path& file);

    BandsAndRates tax;                ///< income tax
    BandsAndRates nationalInsurance;  ///< class 1 national insurance
};

}  // namespace housing::data
