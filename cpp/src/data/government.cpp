#include "data/government.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "utilities/parse_number.hpp"

namespace housing::data {

Government::Government(const config::Config& config)
    : tax(readBandsAndRates(config.DATA_TAX_RATES)),
      nationalInsurance(readBandsAndRates(config.DATA_NATIONAL_INSURANCE_RATES)) {}

BandsAndRates Government::readBandsAndRates(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("Could not read bands and rates file " + file.string());
    BandsAndRates result;
    std::string line;
    for (std::size_t lineNumber = 1; std::getline(in, line); ++lineNumber) {
        if (!line.empty() && line.back() == '\r') line.pop_back();  // Windows line ending
        if (line.empty()) {
            throw std::runtime_error("Empty line " + std::to_string(lineNumber) + " in " + file.string());
        }
        if (line.front() == '#') continue;
        std::istringstream fields(line);
        std::string band;
        std::string rate;
        std::getline(fields, band, ',');
        if (!std::getline(fields, rate, ',')) {
            throw std::out_of_range("Line " + std::to_string(lineNumber) + " of " + file.string() +
                                    " has no rate: " + line);
        }
        result.bands.push_back(utilities::parseDouble(band));
        result.rates.push_back(utilities::parseDouble(rate));
    }
    return result;
}

}  // namespace housing::data
