#include "housing/household.hpp"

#include <algorithm>
#include <iostream>
#include <random>
#include <stdexcept>

#include "housing/environment.hpp"
#include "housing/government.hpp"
#include "housing/housing_market_record.hpp"
#include "utilities/uniform.hpp"

namespace housing {

void RentalAgreement::invalidateLandlordRentalIncome() const {
    if (landlord != nullptr) landlord->invalidateMonthlyGrossRentalIncome();
}

Household::Household(Environment& env, std::int32_t id, double age)
    : env_(&env),
      id_(id),
      incomePercentile_(utilities::uniform01(env.rng)),
      behaviour_(env, incomePercentile_),
      age_(age) {
    annualGrossEmploymentIncome_ = env.data.employmentIncome.getAnnualGrossEmploymentIncome(age_, incomePercentile_);
    monthlyGrossEmploymentIncome_ = annualGrossEmploymentIncome_ / env.config.constants.MONTHS_IN_YEAR;
    // Start with the target bank balance
    bankBalance_ = env.data.wealth.getDesiredBankBalance(getAnnualGrossTotalIncome(), behaviour_.getPropensityToSave());
}

//----- General methods -----//

void Household::step() {
    const config::Config& c = env_->config;
    isBankrupt_ = false;  // forget last month's bankruptcy
    annualGrossEmploymentIncome_ = env_->data.employmentIncome.getAnnualGrossEmploymentIncome(age_, incomePercentile_);
    monthlyGrossEmploymentIncome_ = annualGrossEmploymentIncome_ / c.constants.MONTHS_IN_YEAR;
    desiredPurchasePrice_ = behaviour_.updateDesiredPurchasePrice(annualGrossEmploymentIncome_);
    // Record this month's housing payments before they are made
    recordHousingCashFlows();
    // Receive disposable income (net income less essential consumption and housing payments)
    const double monthlyDisposableIncome = getMonthlyDisposableIncome();
    bankBalance_ += monthlyDisposableIncome;
    // Consume, capped by a maximum fraction of gross annual income
    desiredConsumption_ =
        behaviour_.getDesiredConsumption(bankBalance_, getAnnualGrossTotalIncome(), monthlyDisposableIncome);
    desiredConsumption_ = std::min(desiredConsumption_, getAnnualGrossTotalIncome() * c.MAXIMUM_CONSUMPTION_FRACTION);
    bankBalance_ -= desiredConsumption_;
    env_->householdStats.addNonHousingConsumption(desiredConsumption_ + getMonthlyEssentialConsumption());
    savingRate_ = (monthlyDisposableIncome - desiredConsumption_) / getMonthlyGrossTotalIncome();
    // Bankruptcy is a simple cash injection (Java TODO: terminate contracts)
    if (bankBalance_ < 0.0) {
        bankBalance_ = 1.0;
        isBankrupt_ = true;
    }
    // Manage owned houses and repay debts left on houses sold
    for (auto it = housePayments_.begin(); it != housePayments_.end();) {
        House& house = *it->first;
        if (house.owner == this) {
            manageHouse(house);
        } else if (house.resident != this) {
            // Neither owner nor resident: debt left after selling a house for less than its mortgage
            std::cout << "Unpaid debt for house not currently owned at t=" << env_->time << " by BTL "
                      << (behaviour_.isPropertyInvestor() ? "true" : "false") << '\n';
            auto* mortgage = dynamic_cast<MortgageAgreement*>(it->second.get());
            if (mortgage == nullptr) throw std::logic_error("Household::step: a tenancy for a house it does not live in");
            bankBalance_ -= mortgage->payoff(bankBalance_);
            if (mortgage->nPayments == 0 && mortgage->principal == 0.0) {
                it = housePayments_.erase(it);
                continue;
            }
        }
        ++it;
    }
    // The housing decision for the household's situation
    if (isInSocialHousing()) {
        bidForAHome();  // new households, buy-to-let ones too, start here until they buy a home
    } else if (isRenting()) {
        if (housePayments_.at(home_)->nPayments == 0) {  // end of the tenancy
            endTenancy();
            bidForAHome();
        }
    } else if (behaviour_.isPropertyInvestor()) {  // investors who own a home
        // Investors bid the price of their maximum mortgage
        const double price = env_->bank.getMaxMortgagePrice(borrower(), false);
        env_->householdStats.countBTLBidsAboveExpAvSalePrice(price);
        if (behaviour_.decideToBuyInvestmentProperty(*this)) {
            const double desiredDownPayment = behaviour_.decideDownPayment(*this, price, false);
            env_->saleMarket.bid(*this, price, true, desiredDownPayment);
        }
    } else if (!isHomeowner()) {
        std::cout << "Strange: this household is not a type I recognize\n";
    }
}

void Household::recordHousingCashFlows() const {
    for (const auto& [house, payment] : housePayments_) {
        if (dynamic_cast<const RentalAgreement*>(payment.get()) != nullptr) {
            env_->householdStats.addRentalCashOutflow(payment->nextPayment());
        } else if (const auto* mortgage = dynamic_cast<const MortgageAgreement*>(payment.get());
                   mortgage != nullptr && house->owner == this && payment->nextPayment() > 0.0) {
            const double interestPayment = mortgage->principal * mortgage->monthlyInterestRate;
            const double principalPayment = mortgage->nPayments == 1
                                                ? mortgage->principal
                                                : std::max(0.0, payment->nextPayment() - interestPayment);
            env_->householdStats.addMortgageInterestPayment(interestPayment);
            env_->householdStats.addMortgagePrincipalPayment(principalPayment);
        }
    }
}

double Household::getMonthlyDisposableIncome() {
    double monthlyDisposableIncome = getMonthlyNetTotalIncome();
    monthlyDisposableIncome -= getMonthlyEssentialConsumption();
    // Housing payments; a tenancy's final payment changes its landlord's rental income
    for (const auto& [house, payment] : housePayments_) {
        const auto* rental = dynamic_cast<const RentalAgreement*>(payment.get());
        const bool finalRentalPayment = rental != nullptr && payment->nPayments == 1;
        monthlyDisposableIncome -= payment->makeMonthlyPayment();
        if (finalRentalPayment) rental->invalidateLandlordRentalIncome();
    }
    return monthlyDisposableIncome;
}

double Household::getMonthlyEssentialConsumption() const {
    return env_->config.ESSENTIAL_CONSUMPTION_FRACTION * env_->config.GOVERNMENT_MONTHLY_INCOME_SUPPORT;
}

double Household::getMonthlyNetTotalIncome() const {
    const Government& government = env_->government;
    return getMonthlyGrossTotalIncome() -
           (government.incomeTaxDue(getAnnualGrossTotalIncome() - getAnnualFinanceCosts()) +
            government.class1NICsDue(annualGrossEmploymentIncome_)) /
               env_->config.constants.MONTHS_IN_YEAR;
}

double Household::getMonthlyNetEmploymentIncome() const {
    const Government& government = env_->government;
    return getMonthlyGrossEmploymentIncome() -
           (government.incomeTaxDue(annualGrossEmploymentIncome_) + government.class1NICsDue(annualGrossEmploymentIncome_)) /
               env_->config.constants.MONTHS_IN_YEAR;
}

double Household::getAnnualFinanceCosts() const {
    // Mortgage payments on houses let to a paying tenant (tax relief assumes buy-to-let mortgages
    // are interest-only and inherited houses carry no debt)
    double financeCosts = 0.0;
    for (const auto& [house, payment] : housePayments_) {
        if (dynamic_cast<const MortgageAgreement*>(payment.get()) != nullptr && house->owner == this &&
            payment->nextPayment() != 0.0 && house->resident != nullptr &&
            house->resident->getHousePayments().at(house)->nextPayment() != 0.0) {
            financeCosts += payment->nextPayment();
        }
    }
    return financeCosts * env_->config.constants.MONTHS_IN_YEAR;
}

double Household::getAnnualGrossTotalIncome() const {
    return getMonthlyGrossTotalIncome() * env_->config.constants.MONTHS_IN_YEAR;
}

double Household::getMonthlyGrossTotalIncome() const {
    return monthlyGrossEmploymentIncome_ + getMonthlyGrossRentalIncome();
}

double Household::getMonthlyGrossRentalIncome() const {
    if (monthlyGrossRentalIncomeDirty_) recalculateMonthlyGrossRentalIncome();
    return monthlyGrossRentalIncome_;
}

void Household::recalculateMonthlyGrossRentalIncome() const {
    monthlyGrossRentalIncome_ = 0.0;
    for (const auto& [house, agreement] : rentalContracts_) monthlyGrossRentalIncome_ += agreement->nextPayment();
    monthlyGrossRentalIncomeDirty_ = false;
}

//----- Methods for house owners -----//

void Household::manageHouse(House& house) {
    // For sale (and not just listed): cut the price if still above the debt, otherwise withdraw
    // it (investment properties stay on the rental market)
    if (HouseOfferRecord* forSale = house.getSaleRecord(); forSale != nullptr) {
        if (env_->time > forSale->gettInitialListing()) {
            const double newPrice = behaviour_.rethinkHouseSalePrice(*forSale);
            if (newPrice > mortgageOn(house).principal) {
                env_->saleMarket.updateOffer(*forSale, newPrice);
            } else {
                env_->saleMarket.removeOffer(*forSale);
            }
        }
    } else if (decideToSellHouse(house)) {
        putHouseForSale(house);
    }
    // For rent (and not just listed): rethink the rent
    if (HouseOfferRecord* forRent = house.getRentalRecord();
        forRent != nullptr && env_->time > forRent->gettInitialListing()) {
        env_->rentalMarket.updateOffer(*forRent, behaviour_.rethinkHouseRentPrice(*forRent));
    }
}

void Household::putHouseForSale(House& house) {
    const MortgageAgreement* mortgage = mortgageFor(house);
    const double principal = mortgage != nullptr ? mortgage->principal : 0.0;
    env_->saleMarket.offer(house, behaviour_.getInitialSalePrice(house.getQuality(), principal), &house != home_);
}

//----- IHouseOwner and market callbacks -----//

void Household::completeHousePurchase(HouseOfferRecord& sale, double desiredDownPayment) {
    House& house = sale.getHouse();
    if (isRenting()) {  // give notice and move out
        if (house.resident != nullptr) std::cout << "Strange: my new house has someone in it!\n";
        if (home_ == &house) {
            std::cout << "Strange: I've just bought a house I'm renting out\n";
        } else {
            endTenancy();
        }
    }
    std::shared_ptr<MortgageAgreement> mortgage =
        env_->bank.requestLoan(borrower(), sale.getPrice(), desiredDownPayment, home_ == nullptr);
    bankBalance_ -= mortgage->downPayment;
    env_->householdStats.addDownpaymentCashOutflow(mortgage->downPayment);
    housePayments_[&house] = mortgage;
    if (home_ == nullptr) {  // move in
        home_ = &house;
        house.resident = this;
    } else if (house.resident == nullptr) {  // let the empty investment property
        env_->rentalMarket.offer(house, behaviour_.getInitialRentPrice(sale.getQuality()), false);
    } else {
        std::cout << "Strange: Bought a home with a resident\n";
    }
    isFirstTimeBuyer_ = false;
}

void Household::completeHouseSale(HouseOfferRecord& sale) {
    House& house = sale.getHouse();
    // Receive the price and repay as much of the mortgage as possible
    bankBalance_ += sale.getPrice();
    MortgageAgreement& mortgage = mortgageOn(house);
    bankBalance_ -= mortgage.payoff(bankBalance_);
    // No debt left: forget the house (otherwise the debt stays, see step)
    if (mortgage.nPayments == 0) housePayments_.erase(&house);
    // Withdraw it from the rental market
    if (house.isOnRentalMarket()) env_->rentalMarket.removeOffer(*house.getRentalRecord());
    // Leave it if it was the home (temporarily homeless), or evict the tenant
    if (&house == home_) {
        home_->resident = nullptr;
        home_ = nullptr;
    } else if (house.resident != nullptr) {
        removeRentalContract(house);
        house.resident->getEvicted();
    }
}

void Household::endOfLettingAgreement(House& house, PaymentAgreement& /*contract*/) {
    if (housePayments_.find(&house) == housePayments_.end()) {
        std::cout << "Strange: I don't own this house in endOfLettingAgreement\n";
    }
    if (house.isOnRentalMarket()) std::cout << "Strange: got endOfLettingAgreement on house on rental market\n";
    removeRentalContract(house);
    env_->rentalMarket.offer(house, behaviour_.getInitialRentPrice(house.getQuality()), false);
}

void Household::endTenancy() {
    // Move out, tell the landlord, and drop the tenancy
    House* house = home_;
    house->resident = nullptr;
    house->owner->endOfLettingAgreement(*house, *housePayments_.at(house));
    housePayments_.erase(house);
    home_ = nullptr;
}

void Household::getEvicted() {
    // The landlord ends the tenancy: leave without telling it
    if (home_ == nullptr) {
        std::cout << "Strange: got evicted but I'm homeless\n";
        return;
    }
    if (home_->owner == this) std::cout << "Strange: got evicted from a home I own\n";
    housePayments_.erase(home_);
    home_->resident = nullptr;
    home_ = nullptr;
}

std::shared_ptr<RentalAgreement> Household::completeHouseRental(HouseOfferRecord& sale) {
    House& house = sale.getHouse();
    if (house.owner == this) std::cout << "Strange: I'm trying to rent a house I own!\n";
    if (home_ != nullptr) std::cout << "Strange: I'm renting a house but not homeless\n";
    if (house.resident != nullptr) std::cout << "Strange: tenant moving into an occupied house\n";
    // A tenancy at the agreed rent, of random length between the minimum and maximum
    auto rent = std::make_shared<RentalAgreement>();
    rent->monthlyPayment = sale.getPrice();
    rent->nPayments = std::uniform_int_distribution<std::int32_t>(env_->config.TENANCY_LENGTH_MIN,
                                                                  env_->config.TENANCY_LENGTH_MAX)(env_->rng);
    housePayments_[&house] = rent;
    home_ = &house;
    house.resident = this;
    return rent;
}

void Household::bidForAHome() {
    // The LTI limit for this approval in principle, before any maximum price is computed
    persistentLTILimit_ = env_->bank.getLoanToIncomeLimit(isFirstTimeBuyer());
    // Desired price, capped by the maximum mortgage
    const double price = std::min(getDesiredPurchasePrice(), env_->bank.getMaxMortgagePrice(borrower(), true));
    env_->householdStats.countNonBTLBidsAboveExpAvSalePrice(price);
    // Buy or rent?
    const double desiredDownPayment = behaviour_.decideDownPayment(*this, price, true);
    if (behaviour_.decideRentOrPurchase(*this, price, desiredDownPayment, getDesiredPurchasePrice())) {
        env_->saleMarket.bid(*this, price, false, desiredDownPayment);
        // Count the accepted approval in principle towards the soft LTI quota
        env_->bank.acceptApprovalInPrincipleLetter(getBankBalance(), price, getAnnualGrossEmploymentIncome(),
                                                   isFirstTimeBuyer());
    } else {
        env_->rentalMarket.bid(*this, behaviour_.getDesiredRentPrice(annualGrossEmploymentIncome_, getMonthlyNetTotalIncome()),
                               false, 0.0);
    }
}

bool Household::decideToSellHouse(const House& house) const {
    if (&house == home_) return behaviour_.decideToSellHome();
    return behaviour_.decideToSellInvestmentProperty(house, *this);
}

void Household::completeHouseLet(HouseOfferRecord& sale, const std::shared_ptr<RentalAgreement>& rentalAgreement) {
    putRentalContract(sale.getHouse(), rentalAgreement);
}

void Household::putRentalContract(House& house, const std::shared_ptr<RentalAgreement>& rentalAgreement) {
    std::shared_ptr<RentalAgreement>& slot = rentalContracts_[&house];
    if (slot != nullptr) slot->landlord = nullptr;
    slot = rentalAgreement;
    rentalAgreement->landlord = this;
    monthlyGrossRentalIncomeDirty_ = true;
}

void Household::removeRentalContract(House& house) {
    const auto it = rentalContracts_.find(&house);
    if (it == rentalContracts_.end()) return;
    it->second->landlord = nullptr;
    rentalContracts_.erase(it);
    monthlyGrossRentalIncomeDirty_ = true;
}

//----- Inheritance -----//

void Household::transferAllWealthTo(Household& beneficiary) {
    if (&beneficiary == this) throw std::logic_error("Strange: I'm transferring all my wealth to myself");
    for (auto it = housePayments_.begin(); it != housePayments_.end(); it = housePayments_.erase(it)) {
        House& house = *it->first;
        PaymentAgreement& payment = *it->second;
        if (house.owner == this) {
            // An owned house: off the markets, tenant evicted (or the deceased removed), then inherited
            if (house.isOnRentalMarket()) env_->rentalMarket.removeOffer(*house.getRentalRecord());
            if (house.isOnMarket()) env_->saleMarket.removeOffer(*house.getSaleRecord());
            if (house.resident != nullptr) {
                if (house.resident != this) {
                    house.resident->getEvicted();
                } else {
                    house.resident = nullptr;
                }
            }
            beneficiary.inheritHouse(house, dynamic_cast<MortgageAgreement&>(payment).purchasePrice);
        } else if (&house == home_) {
            // A rented home: end the tenancy
            house.resident = nullptr;
            home_ = nullptr;
            house.owner->endOfLettingAgreement(house, payment);
        }
        // Pay off what the balance allows; the rest of the debt is written off
        if (auto* mortgage = dynamic_cast<MortgageAgreement*>(&payment); mortgage != nullptr) {
            bankBalance_ -= mortgage->payoff();
        }
    }
    beneficiary.bankBalance_ += std::max(0.0, bankBalance_);
}

void Household::inheritHouse(House& house, double oldPurchasePrice) {
    // Own the house with a zero-payment mortgage (no debt)
    auto nullMortgage = std::make_shared<MortgageAgreement>(env_->bank, false, isFirstTimeBuyer_);
    nullMortgage->nPayments = 0;
    nullMortgage->downPayment = 0.0;
    nullMortgage->monthlyInterestRate = 0.0;
    nullMortgage->monthlyPayment = 0.0;
    // If the principal were not 0, manageHouse would need to retry selling, or non-investors could
    // keep investment properties for ever
    nullMortgage->principal = 0.0;
    nullMortgage->purchasePrice = oldPurchasePrice;
    housePayments_[&house] = nullMortgage;
    house.owner = this;
    if (house.resident != nullptr) throw std::logic_error("Strange: inheriting a house with a resident");
    if (!isHomeowner()) {
        // Renting or homeless: move in (and stop being a first-time buyer)
        if (isRenting()) endTenancy();
        home_ = &house;
        house.resident = this;
        isFirstTimeBuyer_ = false;
    } else if (behaviour_.isPropertyInvestor()) {
        // An investor with a home: maybe sell it, and let it meanwhile or for good
        if (decideToSellHouse(house)) putHouseForSale(house);
        env_->rentalMarket.offer(house, behaviour_.getInitialRentPrice(house.getQuality()), false);
    } else {
        // An owner-occupier: sell it, and let it meanwhile
        putHouseForSale(house);
        env_->rentalMarket.offer(house, behaviour_.getInitialRentPrice(house.getQuality()), false);
    }
}

//----- Helpers -----//

void Household::ageOneMonth() { age_ += 1.0 / env_->config.constants.MONTHS_IN_YEAR; }

bool Household::isHomeowner() const noexcept { return home_ != nullptr && home_->owner == this; }

bool Household::isRenting() const noexcept { return home_ != nullptr && home_->owner != this; }

std::int32_t Household::nPropertiesForSale() const {
    return static_cast<std::int32_t>(std::count_if(housePayments_.begin(), housePayments_.end(),
                                                   [](const auto& entry) { return entry.first->isOnMarket(); }));
}

std::int32_t Household::getNProperties() const {
    return static_cast<std::int32_t>(
        std::count_if(housePayments_.begin(), housePayments_.end(), [this](const auto& entry) {
            return dynamic_cast<const MortgageAgreement*>(entry.second.get()) != nullptr && entry.first->owner == this;
        }));
}

double Household::getHomeEquity() const {
    if (!isHomeowner()) return 0.0;
    return env_->housingMarketStats.getExpAvSalePriceForQuality(home_->getQuality()) - mortgageOn(*home_).principal;
}

MortgageAgreement* Household::mortgageFor(const House& house) const {
    const auto it = housePayments_.find(const_cast<House*>(&house));
    if (it == housePayments_.end()) return nullptr;
    return dynamic_cast<MortgageAgreement*>(it->second.get());
}

MortgageAgreement& Household::mortgageOn(const House& house) const {
    MortgageAgreement* mortgage = mortgageFor(house);
    if (mortgage == nullptr) throw std::logic_error("Household: an owned house without a mortgage agreement");
    return *mortgage;
}

double Household::monthlyPaymentOn(const House& house) const {
    const auto it = housePayments_.find(const_cast<House*>(&house));
    return it == housePayments_.end() ? 0.0 : it->second->monthlyPayment;
}

double Household::getRecordedNonHousingConsumption() const {
    return desiredConsumption_ + getMonthlyEssentialConsumption();
}

Borrower Household::borrower() const {
    return Borrower{isFirstTimeBuyer_,
                    age_,
                    monthlyGrossEmploymentIncome_,
                    annualGrossEmploymentIncome_,
                    persistentLTILimit_,
                    bankBalance_,
                    behaviour_.isPropertyInvestor()};
}

}  // namespace housing
