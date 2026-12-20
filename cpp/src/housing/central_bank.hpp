#pragma once

/// @file
/// housing.CentralBank: the mortgage regulator. Holds the policy limits (read from the config at
/// init) so that a policy could change them over time; the Java policy step is empty.

#include <cstdint>

#include "config/config.hpp"

namespace housing::collectors {
class CoreIndicators;
}

namespace housing {

class CentralBank {
public:
    explicit CentralBank(const config::Config& config) : config_(&config) { init(); }

    /// Set the initial policy from the config (a new object starts there; call init() only to restart a simulation on the same object).
    void init();

    /// The central bank's policy, run monthly after the markets clear: the place to change the
    /// limits in response to the core indicators (e.g. tighten the first-time buyer LTV limit when
    /// house price growth is high). Empty, as in Java, so the limits stay at their config values.
    void step(const collectors::CoreIndicators& /*coreIndicators*/) {}

    [[nodiscard]] double getFirstTimeBuyerHardMaxLTV() const noexcept { return firstTimeBuyerHardMaxLTV_; }
    [[nodiscard]] double getHomeMoverHardMaxLTV() const noexcept { return homeMoverHardMaxLTV_; }
    [[nodiscard]] double getBuyToLetHardMaxLTV() const noexcept { return buyToLetHardMaxLTV_; }
    [[nodiscard]] double getFirstTimeBuyerSoftMaxLTI() const noexcept { return firstTimeBuyerSoftMaxLTI_; }
    [[nodiscard]] double getHomeMoverSoftMaxLTI() const noexcept { return homeMoverSoftMaxLTI_; }
    /// The largest fraction of first-time buyer mortgages allowed over their soft LTI limit.
    [[nodiscard]] double getFirstTimeBuyerMaxFracOverSoftMaxLTI() const noexcept {
        return firstTimeBuyerMaxFracOverSoftMaxLTI_;
    }
    /// The largest fraction of home mover mortgages allowed over their soft LTI limit.
    [[nodiscard]] double getHomeMoverMaxFracOverSoftMaxLTI() const noexcept { return homeMoverMaxFracOverSoftMaxLTI_; }
    [[nodiscard]] std::int32_t getMonthsToCheckLTI() const noexcept { return monthsToCheckLTI_; }
    [[nodiscard]] double getHardMaxAffordability() const noexcept { return hardMaxAffordability_; }
    [[nodiscard]] double getHardMinICR() const noexcept { return hardMinICR_; }
    [[nodiscard]] double getBaseRate() const noexcept { return baseRate_; }

private:
    const config::Config* config_;
    double baseRate_ = 0.0;
    double firstTimeBuyerHardMaxLTV_ = 0.0;
    double homeMoverHardMaxLTV_ = 0.0;
    double buyToLetHardMaxLTV_ = 0.0;
    double firstTimeBuyerSoftMaxLTI_ = 0.0;
    double firstTimeBuyerMaxFracOverSoftMaxLTI_ = 0.0;
    double homeMoverSoftMaxLTI_ = 0.0;
    double homeMoverMaxFracOverSoftMaxLTI_ = 0.0;
    std::int32_t monthsToCheckLTI_ = 0;
    double hardMaxAffordability_ = 0.0;
    double hardMinICR_ = 0.0;
};

}  // namespace housing
