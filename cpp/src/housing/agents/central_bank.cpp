#include "housing/agents/central_bank.hpp"

namespace housing {

void CentralBank::init() {
    const config::Config& c = *config_;
    baseRate_ = c.CENTRAL_BANK_INITIAL_BASE_RATE;
    firstTimeBuyerHardMaxLTV_ = c.CENTRAL_BANK_LTV_HARD_MAX_FTB;
    homeMoverHardMaxLTV_ = c.CENTRAL_BANK_LTV_HARD_MAX_HM;
    buyToLetHardMaxLTV_ = c.CENTRAL_BANK_LTV_HARD_MAX_BTL;
    firstTimeBuyerSoftMaxLTI_ = c.CENTRAL_BANK_LTI_SOFT_MAX_FTB;
    firstTimeBuyerMaxFracOverSoftMaxLTI_ = c.CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_FTB;
    homeMoverSoftMaxLTI_ = c.CENTRAL_BANK_LTI_SOFT_MAX_HM;
    homeMoverMaxFracOverSoftMaxLTI_ = c.CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_HM;
    monthsToCheckLTI_ = c.CENTRAL_BANK_LTI_MONTHS_TO_CHECK;
    hardMaxAffordability_ = c.CENTRAL_BANK_AFFORDABILITY_HARD_MAX;
    hardMinICR_ = c.CENTRAL_BANK_ICR_HARD_MIN;
}

}  // namespace housing
