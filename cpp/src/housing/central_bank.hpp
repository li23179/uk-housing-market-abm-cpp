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

/// The central bank: base rate and macroprudential limits.
class CentralBank {
public:
    /// Policy limits from the config's CENTRAL_BANK_* settings.
    explicit CentralBank(const config::Config& config) : config_(&config) { init(); }

    /// Set the initial policy from the config (a new object starts there; call init() only to
    /// restart a simulation on the same object).
    void init();

    /// The central bank's policy, run monthly after the markets clear: the place to change the
    /// limits in response to the core indicators (e.g. tighten the first-time buyer LTV limit when
    /// house price growth is high). Empty, as in Java, so the limits stay at their config values.
    void step(const collectors::CoreIndicators& /*coreIndicators*/) {}

    /// Loan-to-value limit for first-time buyers.
    [[nodiscard]] double getFirstTimeBuyerHardMaxLTV() const noexcept { return firstTimeBuyerHardMaxLTV_; }
    /// Loan-to-value limit for home movers.
    [[nodiscard]] double getHomeMoverHardMaxLTV() const noexcept { return homeMoverHardMaxLTV_; }
    /// Loan-to-value limit for buy-to-let.
    [[nodiscard]] double getBuyToLetHardMaxLTV() const noexcept { return buyToLetHardMaxLTV_; }
    /// Soft loan-to-income limit for first-time buyers (only a fraction of mortgages may exceed it).
    [[nodiscard]] double getFirstTimeBuyerSoftMaxLTI() const noexcept { return firstTimeBuyerSoftMaxLTI_; }
    /// Soft loan-to-income limit for home movers.
    [[nodiscard]] double getHomeMoverSoftMaxLTI() const noexcept { return homeMoverSoftMaxLTI_; }
    /// The largest fraction of first-time buyer mortgages allowed over their soft LTI limit.
    [[nodiscard]] double getFirstTimeBuyerMaxFracOverSoftMaxLTI() const noexcept {
        return firstTimeBuyerMaxFracOverSoftMaxLTI_;
    }
    /// The largest fraction of home mover mortgages allowed over their soft LTI limit.
    [[nodiscard]] double getHomeMoverMaxFracOverSoftMaxLTI() const noexcept { return homeMoverMaxFracOverSoftMaxLTI_; }
    /// Months over which the fraction over the soft LTI limit is measured.
    [[nodiscard]] std::int32_t getMonthsToCheckLTI() const noexcept { return monthsToCheckLTI_; }
    /// Affordability limit: the largest monthly mortgage payment as a fraction of gross income.
    [[nodiscard]] double getHardMaxAffordability() const noexcept { return hardMaxAffordability_; }
    /// Interest cover limit: the smallest expected rent over the buy-to-let mortgage payment.
    [[nodiscard]] double getHardMinICR() const noexcept { return hardMinICR_; }
    /// Annual base interest rate.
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
