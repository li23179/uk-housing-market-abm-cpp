#pragma once

/// @file
/// housing.Household: a household that earns, pays taxes, consumes and saves, and can buy, sell,
/// let and inherit houses. Its behavioural rules are in HouseholdBehaviour.
///
/// Java numbers households from a static counter (++id_pool, so the first is 1) reset at the
/// start of each simulation; here the id is passed in by whoever creates the households of a run.
///
/// Houses are owned by the construction sector; payment agreements are shared: a mortgage by the
/// household and (while unpaid) the bank's list, a tenancy by the tenant and the landlord.

#include <cstdint>
#include <map>
#include <memory>

#include "housing/bank.hpp"
#include "housing/house.hpp"
#include "housing/house_owner.hpp"
#include "housing/household_behaviour.hpp"
#include "housing/payment_agreement.hpp"

namespace housing {

struct Environment;
class HouseOfferRecord;

/// One household agent: its income, bank balance, home, owned houses and their payment agreements.
class Household : public IHouseOwner {
public:
    /// Houses owned or rented, with their payment agreements, in house id order (Java's TreeMap).
    using HousePayments = std::map<House*, std::shared_ptr<PaymentAgreement>, HouseIdLess>;

    /// A household of this age, born into social housing with its target bank balance. Draws its
    /// income percentile and behaviour from the run's generator.
    Household(Environment& env, std::int32_t id, double age);

    /// Not copyable: houses, markets and tenancies point at the household.
    Household(const Household&) = delete;
    Household& operator=(const Household&) = delete;

    /// One month: income, payments, consumption, managing owned houses, then the housing decision
    /// for its situation (bid for a home if in social housing or at the end of a tenancy; bid for
    /// an investment property if a buy-to-let investor with a home).
    void step();

    //----- Income -----//

    /// Monthly gross income less income tax (with relief on buy-to-let finance costs) and national
    /// insurance.
    [[nodiscard]] double getMonthlyNetTotalIncome() const;
    /// Monthly gross employment income less its income tax and national insurance (no rental income).
    [[nodiscard]] double getMonthlyNetEmploymentIncome() const;
    /// Annual gross income: employment plus rental income, times 12.
    [[nodiscard]] double getAnnualGrossTotalIncome() const;
    /// Monthly gross income: employment plus rental income.
    [[nodiscard]] double getMonthlyGrossTotalIncome() const;
    /// This month's rent from all houses let.
    [[nodiscard]] double getMonthlyGrossRentalIncome() const;

    //----- Market callbacks -----//

    /// Bought a house: leave any tenancy, take the mortgage, pay the down payment, and move in (or,
    /// for an investment, put it on the rental market).
    void completeHousePurchase(HouseOfferRecord& sale, double desiredDownPayment);
    /// IHouseOwner: sold a house: receive the price, repay its mortgage, withdraw it from the rental
    /// market, and leave it (or evict the tenant).
    void completeHouseSale(HouseOfferRecord& sale) override;
    /// IHouseOwner: a tenant left: put the house back on the rental market.
    void endOfLettingAgreement(House& house, PaymentAgreement& contract) override;
    /// IHouseOwner: let a house: keep the rental agreement.
    void completeHouseLet(HouseOfferRecord& sale, const std::shared_ptr<RentalAgreement>& rentalAgreement) override;
    /// Rented a house: sign a tenancy of random length and move in. The landlord gets the result.
    std::shared_ptr<RentalAgreement> completeHouseRental(HouseOfferRecord& sale);

    //----- Inheritance -----//

    /// On death: take all houses off the markets, evict tenants, end own tenancy, pay off what the
    /// balance allows, and leave the houses and the rest of the balance to the beneficiary.
    void transferAllWealthTo(Household& beneficiary);
    /// Inherit a house (with no debt): move in if not a homeowner; otherwise investors may sell it
    /// and let it, owner-occupiers sell it and let it meanwhile.
    void inheritHouse(House& house, double oldPurchasePrice);

    //----- State -----//

    /// Id, unique within a run (the first household is 1).
    [[nodiscard]] std::int32_t getId() const noexcept { return id_; }
    /// Age of the household representative person, in years.
    [[nodiscard]] double getAge() const noexcept { return age_; }
    /// Add one month to the age.
    void ageOneMonth();
    /// Lives in a house it owns.
    [[nodiscard]] bool isHomeowner() const noexcept;
    /// Lives in a house someone else owns.
    [[nodiscard]] bool isRenting() const noexcept;
    /// Has no home (the model's "social housing": new households start here).
    [[nodiscard]] bool isInSocialHousing() const noexcept { return home_ == nullptr; }
    /// Has never owned a home.
    [[nodiscard]] bool isFirstTimeBuyer() const noexcept { return isFirstTimeBuyer_; }
    /// Ran out of money this month (and was given a balance of 1).
    [[nodiscard]] bool isBankrupt() const noexcept { return isBankrupt_; }
    /// Liquid wealth.
    [[nodiscard]] double getBankBalance() const noexcept { return bankBalance_; }
    /// The house lived in, owned or rented, or null.
    [[nodiscard]] House* getHome() const noexcept { return home_; }
    /// Every house with a payment agreement: owned (mortgage), rented (tenancy), or sold with debt left.
    [[nodiscard]] const HousePayments& getHousePayments() const noexcept { return housePayments_; }
    /// Annual gross employment income, from the income percentile and age.
    [[nodiscard]] double getAnnualGrossEmploymentIncome() const noexcept { return annualGrossEmploymentIncome_; }
    /// Monthly gross employment income.
    [[nodiscard]] double getMonthlyGrossEmploymentIncome() const noexcept { return monthlyGrossEmploymentIncome_; }
    /// Position in the income distribution of its age, fixed for life.
    [[nodiscard]] double getIncomePercentile() const noexcept { return incomePercentile_; }
    /// The household's behavioural rules and fixed traits (investor type, propensity to save).
    [[nodiscard]] const HouseholdBehaviour& behaviour() const noexcept { return behaviour_; }
    /// Houses owned (a homeowner's home included; renters and the homeless own none).
    [[nodiscard]] std::int32_t getNProperties() const;
    /// Home value at the average price of its quality, less its mortgage (0 if not a homeowner).
    [[nodiscard]] double getHomeEquity() const;
    /// The mortgage on a house, or null.
    [[nodiscard]] MortgageAgreement* mortgageFor(const House& house) const;
    /// The mortgage on a house this household owns (an inherited house has a zero one); throws
    /// std::logic_error if there is none, which would be a bug.
    [[nodiscard]] MortgageAgreement& mortgageOn(const House& house) const;
    /// This month's saving rate: (disposable income - consumption) / gross total income.
    [[nodiscard]] double getSavingRate() const noexcept { return savingRate_; }
    /// This month's non-essential consumption.
    [[nodiscard]] double getDesiredConsumption() const noexcept { return desiredConsumption_; }
    /// Non-essential plus essential consumption, as the micro-data files record it.
    [[nodiscard]] double getRecordedNonHousingConsumption() const;
    /// The price it would like to pay for a home, from its income (updated each month).
    [[nodiscard]] double getDesiredPurchasePrice() const noexcept { return desiredPurchasePrice_; }
    /// The loan-to-income limit the bank gave its last approval in principle (-1 before any).
    [[nodiscard]] double getPersistentLTILimit() const noexcept { return persistentLTILimit_; }
    /// What the bank sees when this household applies for a mortgage.
    [[nodiscard]] Borrower borrower() const;

    /// The landlord's rental income changed (a tenancy ended).
    void invalidateMonthlyGrossRentalIncome() noexcept { monthlyGrossRentalIncomeDirty_ = true; }

private:
    /// Lets tests set up a household's state directly (defined only in the tests).
    friend struct HouseholdTestAccess;

    /// Report this month's rent, mortgage interest and principal to the household statistics,
    /// before the payments are made.
    void recordHousingCashFlows() const;
    /// Net income less essential consumption and this month's housing payments, which it makes.
    double getMonthlyDisposableIncome();
    /// The fixed essential consumption: a fraction of the government's income support.
    [[nodiscard]] double getMonthlyEssentialConsumption() const;
    /// Annual mortgage payments on let houses whose tenant pays rent (deductible from income tax).
    [[nodiscard]] double getAnnualFinanceCosts() const;
    /// Each month, for an owned house: cut its sale price or withdraw it, or decide to sell it;
    /// and rethink its rent if it is on the rental market.
    void manageHouse(House& house);
    /// Offer a house at its initial sale price (at least the mortgage still owed on it).
    void putHouseForSale(House& house);
    /// Leave a rented home and tell the landlord.
    void endTenancy();
    /// The landlord sold the rented home: leave it.
    void getEvicted();
    /// Bid on the sale market (and count the approval in principle), or on the rental market,
    /// as decideRentOrPurchase says.
    void bidForAHome();
    /// Whether to sell an owned house this month (different rules for the home and investments).
    [[nodiscard]] bool decideToSellHouse(const House& house) const;
    /// As landlord, keep a tenancy and become its landlord.
    void putRentalContract(House& house, const std::shared_ptr<RentalAgreement>& rentalAgreement);
    /// As landlord, forget a tenancy (the tenant left or was evicted).
    void removeRentalContract(House& house);
    /// Sum the rents of all tenancies, when one has changed since the last sum.
    void recalculateMonthlyGrossRentalIncome() const;

    Environment* env_;
    std::int32_t id_;
    double incomePercentile_;  ///< fixed for life
    HouseholdBehaviour behaviour_;
    double annualGrossEmploymentIncome_ = 0.0;
    double monthlyGrossEmploymentIncome_ = 0.0;
    double desiredPurchasePrice_ = 0.0;

    House* home_ = nullptr;
    HousePayments housePayments_;
    /// Houses let by this landlord and their tenancies.
    std::map<House*, std::shared_ptr<RentalAgreement>, HouseIdLess> rentalContracts_;
    mutable double monthlyGrossRentalIncome_ = 0.0;
    mutable bool monthlyGrossRentalIncomeDirty_ = false;
    double age_;  ///< age of the household representative person
    double bankBalance_ = 0.0;
    double desiredConsumption_ = 0.0;
    double savingRate_ = 0.0;  ///< (disposable income - non-essential consumption) / gross total income
    bool isFirstTimeBuyer_ = true;
    bool isBankrupt_ = false;
    double persistentLTILimit_ = -1.0;  ///< dummy value until the bank offers one
};

}  // namespace housing
