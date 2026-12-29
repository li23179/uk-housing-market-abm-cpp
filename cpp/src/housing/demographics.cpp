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
    // One pass that moves each survivor down over the dead, rather than erasing each death from
    // the middle of the vector, which made the deaths quadratic in the population. While the pass
    // runs, the population is the survivors so far, [0, kept), then the households not visited
    // yet, (read, end): Java's list after iterator.remove(). An heir is drawn by its index in that
    // sequence, so the same draws pick the same heirs as erasing would.
    std::vector<std::unique_ptr<Household>>& households = *households_;
    const std::size_t n = households.size();
    std::size_t kept = 0;
    for (std::size_t read = 0; read < n; ++read) {
        const std::size_t i = ageBand(households[read]->getAge());
        if (utilities::uniform01(env_->rng) >= deathProbabilities_[i]) {
            if (kept != read) households[kept] = std::move(households[read]);
            ++kept;
            continue;
        }
        // Dies: leaves the population, and a random survivor inherits everything
        const std::unique_ptr<Household> deceased = std::move(households[read]);
        const std::size_t alive = kept + (n - read - 1);
        if (alive == 0) throw std::logic_error("Demographics: the last household died with no heir");
        const auto heir = std::uniform_int_distribution<std::size_t>(0, alive - 1)(env_->rng);
        deceased->transferAllWealthTo(heir < kept ? *households[heir] : *households[read + 1 + (heir - kept)]);
        // One death fewer to go in this band, so it does not lose more than its surplus (which tends to
        // leave a slight overpopulation)
        ++birthsAndDeaths_[i];
        --householdsPerAgeBand_[i];
        deathProbabilities_[i] = -static_cast<double>(birthsAndDeaths_[i]) / householdsPerAgeBand_[i];
    }
    households.resize(kept);
}

}  // namespace housing
