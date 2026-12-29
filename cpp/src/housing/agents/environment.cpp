#include "housing/agents/environment.hpp"

namespace housing {

AgentData::AgentData(const config::Config& config)
    : employmentIncome(config),
      wealth(config),
      btlProbability(config.DATA_BTL_PROBABILITY),
      saleMarkUp(config.DATA_INITIAL_SALE_MARKUP_DIST),
      rentMarkUp(config.DATA_INITIAL_RENT_MARKUP_DIST),
      downpaymentOO(config.DOWNPAYMENT_OO_SCALE, config.DOWNPAYMENT_OO_SHAPE),
      downpaymentBTL(config.DOWNPAYMENT_BTL_SCALE, config.DOWNPAYMENT_BTL_SHAPE) {}

}  // namespace housing
