#pragma once

/// @file
/// data.Government: income tax and national insurance bands and rates, read from
/// config.DATA_TAX_RATES and config.DATA_NATIONAL_INSURANCE_RATES.

#include <filesystem>
#include <vector>

#include "config/config.hpp"

namespace housing::data {

struct BandsAndRates {
    std::vector<double> bands;
    std::vector<double> rates;
};

class Government {
public:
    explicit Government(const config::Config& config);

    /// Read "band, rate" lines; lines starting with '#' are comments. Throws std::runtime_error
    /// if the file cannot be read or has an empty line (Java: StringIndexOutOfBoundsException),
    /// std::out_of_range for a line without a rate, and std::invalid_argument for a value that is
    /// not a number (Java prints the error and skips that value, which misaligns bands and rates).
    [[nodiscard]] static BandsAndRates readBandsAndRates(const std::filesystem::path& file);

    BandsAndRates tax;
    BandsAndRates nationalInsurance;
};

}  // namespace housing::data
