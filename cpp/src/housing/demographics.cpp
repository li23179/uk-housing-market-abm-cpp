#include "housing/demographics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <utility>

#include "housing/household.hpp"
#include "utilities/uniform.hpp"

namespace housing {

Demographics::Demographics(Environment& env, const data::Demographics& data, Population& households)
    : env_(&env),
      data_(&data),
      households_(&households),
      firstBinMin_(data.getMonthlyAgeDistributionMinimum()),
      binWidth_(data.getMonthlyAgeDistributionBinWidth()) {
    // One band per monthly age bin, plus one for households older than the last bin
    const auto bands = static_cast<std::size_t>(data.getMonthlyAgeDistributionSize()) + 1;
    householdsPerAgeBand_.assign(bands, 0);
    birthsAndDeaths_.assign(bands, 0);
    deathProbabilities_.assign(bands, 0.0);
}

void Demographics::step() {
    updateHouseholdsPerAgeBand();
    updateBirthsAndDeaths();
    implementBirths();
    updateDeathProbabilities();
    implementDeaths();
}

std::size_t Demographics::ageBand(double age) const {
    const auto band = static_cast<std::size_t>((age - firstBinMin_) / binWidth_);
    if (band >= householdsPerAgeBand_.size()) throw std::out_of_range("Demographics: household older than any age band");
    return band;
}

void Demographics::updateHouseholdsPerAgeBand() {
    // Age everyone a month and count households per band (those past the last bin land in the
    // extra band, where they die for sure)
    std::fill(householdsPerAgeBand_.begin(), householdsPerAgeBand_.end(), 0);
    for (const auto& household : *households_) {
        household->ageOneMonth();
        ++householdsPerAgeBand_[ageBand(household->getAge())];
    }
}

void Demographics::updateBirthsAndDeaths() {
    for (std::size_t i = 0; i < householdsPerAgeBand_.size(); ++i) {
        birthsAndDeaths_[i] = data_->getExpectedHouseholdsForAgeBand(static_cast<std::int32_t>(i)) - householdsPerAgeBand_[i];
    }
}

void Demographics::implementBirths() {
    // New households with a uniform random age inside their band
    for (std::size_t i = 0; i < birthsAndDeaths_.size(); ++i) {
        const double upperEdge = firstBinMin_ + static_cast<double>(i + 1) * binWidth_;
        for (; birthsAndDeaths_[i] > 0; --birthsAndDeaths_[i]) {
            double age = (utilities::uniform01(env_->rng) + static_cast<double>(i)) * binWidth_ + firstBinMin_;
            if (age >= upperEdge) age = std::nextafter(upperEdge, -std::numeric_limits<double>::infinity());  // rounding could reach the next band
            households_->push_back(std::make_unique<Household>(*env_, ++lastHouseholdId_, age));
        }
    }
}

void Demographics::updateDeathProbabilities() {
    // The probability that removes the surplus of each band on average; 1 past the last bin
    for (std::size_t i = 0; i + 1 < deathProbabilities_.size(); ++i) {
        if (birthsAndDeaths_[i] < 0 && householdsPerAgeBand_[i] > 0) {
            deathProbabilities_[i] = -static_cast<double>(birthsAndDeaths_[i]) / householdsPerAgeBand_[i];
        } else {
            deathProbabilities_[i] = 0.0;
        }
    }
    deathProbabilities_.back() = 1.0;
}

void Demographics::implementDeaths() {
    for (std::size_t index = 0; index < households_->size();) {
        const std::size_t i = ageBand((*households_)[index]->getAge());
        if (utilities::uniform01(env_->rng) >= deathProbabilities_[i]) {
            ++index;
            continue;
        }
        // Dies: leaves the population, and a random survivor inherits everything
        std::unique_ptr<Household> deceased = std::move((*households_)[index]);
        households_->erase(households_->begin() + static_cast<std::ptrdiff_t>(index));
        if (households_->empty()) throw std::logic_error("Demographics: the last household died with no heir");
        const auto heir = std::uniform_int_distribution<std::size_t>(0, households_->size() - 1)(env_->rng);
        deceased->transferAllWealthTo(*(*households_)[heir]);
        // One death fewer to go in this band, so it does not lose more than its surplus (which tends to
        // leave a slight overpopulation)
        ++birthsAndDeaths_[i];
        --householdsPerAgeBand_[i];
        deathProbabilities_[i] = -static_cast<double>(birthsAndDeaths_[i]) / householdsPerAgeBand_[i];
    }
}

}  // namespace housing
