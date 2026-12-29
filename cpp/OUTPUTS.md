# What the C++ model writes, and how each indicator is computed

This is a reference to the model's output files: which files a launch writes, what every column
means, and how each statistic and core indicator is computed. The C++ writes the same files as the
Java model, byte for byte in format, so everything here applies to Java output too.
[ARCHITECTURE.md](ARCHITECTURE.md) explains how a run works; the code for everything below is in
`src/collectors/`.

Settings and default values quoted are from `input-data-versions/v4.26/config.properties`.

---

## 1. Files at a glance

A launch writes into its output folder (`-outputFolder`, or `Results/<UTC date and time>/` by
default). Run *n* of a launch (n = 1 … `N_SIMS`) uses seed `SEED + n − 1`. The config file is
copied into the folder too.

| File | Written when | One row per | Section |
|---|---|---|---|
| `Output-run<n>.csv` | always | month (0 … `N_STEPS`) | [2](#2-the-main-output-output-runncsv) |
| `coreIndicator-<name>.csv` (15 files) | `recordCoreIndicators` | run | [3](#3-core-indicators-coreindicator-namecsv) |
| `QualityBandPrice-run<n>.csv` | `recordQualityBandPrice` | month | [4](#4-prices-by-quality-band-qualitybandprice-runncsv) |
| `SaleTransactions-run<n>.csv`, `RentalTransactions-run<n>.csv` | `recordTransactions` | sale or letting, from month `TIME_TO_START_RECORDING_TRANSACTIONS` (1000) | [5](#5-transactions) |
| `NBidUpFrequency-run<n>.csv` | `recordNBidUpFrequency` | month and market (two rows a month) | [6](#6-bid-ups-nbidupfrequency-runncsv) |
| `<Variable>-run<n>.csv` (up to 11 files) | the variable's `record…` flag | sampled month (996, 1008, 1020, …) | [7](#7-household-micro-data) |

**Format, all files.** Fields are separated by `"; "` (semicolon and space). There is one header
line, except in the core indicator files, which have none. Numbers use Java's format: a fixed
number of decimals, rounded half-up. The two annual price growth columns use scientific notation.

---

## 2. The main output (`Output-run<n>.csv`)

There are 62 columns: `Model time` and 61 statistics. A row is written after every month's
markets have cleared. Values are this month's unless marked "smoothed".

### Households (13 columns)

Every household is either a buy-to-let (BTL) investor or not, fixed at birth. Each month the
statistics put it in exactly one group:

| Group | Who |
|---|---|
| active BTL | an investor owning more than one house |
| BTL owner-occupier | an investor owning exactly one house (its home) |
| BTL homeless | an investor owning nothing (in social housing) |
| non-BTL owner-occupier | not an investor, owns its home |
| renting | not an investor, rents its home |
| non-BTL homeless | not an investor, in social housing |

"Homeless" in the column names means "in social housing", the model's starting state for new
households.

| Column | Meaning |
|---|---|
| `nNonBTLHomeless`, `nBTLHomeless` | households in social housing, non-investors and investors |
| `nHomeless` | the two above together |
| `nRenting` | renting households (always non-investors) |
| `nNonOwner` | `nRenting + nHomeless` |
| `nNonBTLOwnerOccupier`, `nBTLOwnerOccupier` | owner-occupiers who are not investors, and inactive investors who own only their home |
| `nOwnerOccupier` | the two above together (active investors are not included) |
| `nActiveBTL` | active investors (more than one house) |
| `nBTL` | all investors, in any group |
| `nNonBTLBankrupt`, `nBTLBankrupt` | households whose bank balance went negative this month (each is reset to 1, the model's bankruptcy) |
| `TotalPopulation` | number of households |

### Houses (3 columns)

| Column | Meaning |
|---|---|
| `HousingStock` | houses built so far, held by the construction sector's list |
| `nEmptyHouses` | `HousingStock + nHomeless − TotalPopulation`: houses nobody lives in |
| `BTLStockFraction` | `(nEmptyHouses − unsold new-build houses + nRenting) / HousingStock`: the share of the stock that is let or held empty by investors |

### Sale market (17 columns)

Prices are in pounds. "Before clearing" means the bids and offers on the market this month, when
the market opens.

| Column | Meaning |
|---|---|
| `Sale HPI` | house price index: Σ sale prices / Σ reference prices of the sold houses' quality bands, over this month's sales. Kept from last month if nothing sold. Starts at 1 |
| `Sale AnnualHPA` | annual house price appreciation: HPI summed over the last 3 months ÷ the same sum a year earlier, − 1 (a fraction) |
| `Sale AvBidPrice`, `Sale AvOfferPrice` | mean bid price and mean offer price, before clearing (0 if none) |
| `Sale AvSalePrice` | mean price of this month's sales (0 if none) |
| `Sale AvMonthsOnMarket` | mean months on the market of the houses sold this month |
| `Sale nBuyers` | number of bids before clearing |
| `Sale nBTLBuyers` | bids from investors who already own a home (investment bids) |
| `Sale nSellers` | offers on the market before clearing |
| `Sale nNewSellers` | offers listed for the first time this month |
| `Sale nBTLSellers` | offers whose owner is an investor |
| `Sale nSales` | completed sales |
| `Sale nNonBTLBidsAboveExpAvSalePrice`, `Sale nBTLBidsAboveExpAvSalePrice` | bids (home bids and investment bids) at or above the smoothed price of the *lowest* quality band, i.e. bids that can afford some house |
| `Sale nSalesToBTL` | sales financed with a buy-to-let mortgage |
| `Sale nSalesToFTB` | sales financed with a first-time buyer mortgage |

### Rental market (10 columns)

The same definitions as the sale market, with monthly rents in place of prices.

| Column | Meaning |
|---|---|
| `Rental HPI` | rent index: Σ agreed rents / Σ reference rents of the let houses' quality bands |
| `Rental AnnualHPA` | annual growth of the rent index, as `Sale AnnualHPA` |
| `Rental AvBidPrice`, `Rental AvOfferPrice`, `Rental AvSalePrice` | mean rent bid, asked and agreed |
| `Rental AvMonthsOnMarket` | mean months on the market of the houses let this month |
| `Rental nBuyers`, `Rental nSellers`, `Rental nSales` | rent bids, houses offered for rent, lettings |
| `Rental ExpAvFlowYield` | smoothed gross rental yield of this month's lettings (see below); what investors expect to earn |

**Gross rental yield.** For each quality band q: occupancy(q) = average tenancy ÷ (average
tenancy + smoothed months on the rental market for q), and
yield(q) = smoothed rent(q) × 12 × occupancy(q) ÷ smoothed sale price(q). This month's yield is
the mean of yield(q) over the lettings, and `ExpAvFlowYield` smooths it (it starts at
`RENT_GROSS_YIELD`, 5.8%).

### Credit (11 columns)

| Column | Meaning |
|---|---|
| `nStockMortgages` | unpaid mortgages the bank holds |
| `nNewFTBMortgages`, `nNewHMMortgages`, `nNewBTLMortgages` | new mortgages this month: first-time buyers, home movers, buy-to-let |
| `nNewFTBMortgagesToBTL` | first-time buyer mortgages taken by investors (buying their first home) |
| `newFTBCredit`, `newHMCredit`, `newBTLCredit`, `newTotalCredit` | principal lent this month, by type and in total |
| `creditStock` | principal outstanding on all mortgages |
| `interestRate` | the bank's mortgage rate (annual, as a fraction) |

### Household cash flows and wealth (8 columns)

Sums over all households for the month, in pounds.

| Column | Meaning |
|---|---|
| `nonHousingConsumption` | consumption: chosen consumption plus essential consumption |
| `rentalCashOutflow` | rent paid by tenants |
| `downpaymentCashOutflow` | down payments on this month's purchases |
| `mortgagePrincipalPayment`, `mortgageInterestPayment` | mortgage payments split into principal and interest (houses the household owns) |
| `totalFinancialWealth` | Σ bank balances |
| `totalHousingGrossWealth` | Σ value of the houses households own |
| `totalHousingNetWealth` | the same less the mortgage principal on them |

Houses are valued at the smoothed sale price of their quality band.

### Smoothed prices and the reference prices

Agents value houses with an exponential moving average of the sale price in each quality band.
Each month with sales in band q: avg(q) ← α × (mean price of q's sales) + (1 − α) × avg(q), where
α = 1 − `CUMULATIVE_WEIGHT_BEYOND_YEAR`^(1/12) = 1 − 0.25^(1/12) ≈ 0.109. So sales more than a year
old carry 25% of the weight. Every month, each band is then pulled halfway
(`MARKET_AVERAGE_PRICE_DECAY` = 0.5) towards HPI × its reference price. Reference prices come
from the input data (`DATA_INITIAL_SALE_PRICE_DISTRIBUTION`). The smoothed months on the market,
the overall smoothed price and `ExpAvFlowYield` use the same α. The column averages in the tables
above (`AvSalePrice`, …) are this month's plain means, not smoothed.

---

## 3. Core indicators (`coreIndicator-<name>.csv`)

These are the Bank of England Financial Policy Committee's core indicators for housing tools
(*The Financial Policy Committee's power over housing tools*, February 2015, Table A), computed
from the model.

**Layout.** One file per indicator. Each file has **one line per run** (run 1 first), and each
line has one value per month, separated by `"; "`, from month 0. There is no header and no time
column: column *k* is month *k − 1*. The lines are in run order at any thread count.

**Windows.** Flows (new loans, sales) are pooled over a rolling window of the last
`ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS` months (6). Stocks (debt, prices) are this month's. In
the first 5 months the window still holds empty months, so the flow indicators start low.

| File | Indicator | How it is computed | Unit |
|---|---|---|---|
| `ooLTV` | 1.a Owner-occupier loan-to-value | the mean of the upper half of all owner-occupier LTVs (principal ÷ (principal + down payment)) on new mortgages in the window | % |
| `ooLTI` | 1.b Owner-occupier loan-to-income | the same for principal ÷ annual gross employment income | ratio |
| `btlLTV` | 1.c Buy-to-let loan-to-value | the mean LTV of new buy-to-let mortgages in the window | % |
| `creditGrowth` | 2 Household credit growth | (credit stock now − credit stock 12 months ago) ÷ credit stock 12 months ago; 0 in the first year | % |
| `debtToIncome` | 3.a Mortgage debt to income | all outstanding mortgage principal ÷ the annualised net income (monthly net income × 12) of all households | % |
| `ooDebtToIncome` | 3.b Owner-occupier debt to income | owner-occupier principal ÷ the same income | % |
| `mortgageApprovals` | 4 Mortgage approvals | new mortgages per month in the window, scaled to the UK | mortgages per month |
| `housingTransactions` | 5.a Housing transactions | sales per month in the window, scaled to the UK | sales per month |
| `advancesToFTB` | 5.b Advances to first-time buyers | new first-time buyer mortgages per month, scaled to the UK | per month |
| `advancesToBTL` | 5.c Advances to buy-to-let | new buy-to-let mortgages per month, scaled to the UK | per month |
| `advancesToHM` | 5.d Advances to home movers | `mortgageApprovals − advancesToFTB − advancesToBTL` | per month |
| `housePriceGrowth` | 6 House price growth | quarter on quarter: (HPI summed over the last 3 months − the same sum 3 months earlier) ÷ the earlier sum | % |
| `priceToIncome` | 7 House price to income | HPI × the mean reference house price (`HOUSE_PRICES_MEAN`) × `TotalPopulation` ÷ the annualised net income of all households, i.e. the typical house price over the average household's net income | ratio |
| `rentalYield` | 8 Rental yield | the mean over renting households of annual rent ÷ the smoothed sale price of the house's quality band | % |
| `interestRateSpread` | 9 Mortgage spread | the bank's mortgage rate − the central bank's base rate | percentage points |

**Scaled to the UK** means: (mean monthly count over the window) × `UK_HOUSEHOLDS` (28,609,000) ÷
`TotalPopulation`. Two details are inherited from Java and kept for identical output. The mean is
an integer division, so its fractional part is dropped *before* scaling (with 10,000 households,
each dropped unit is about 2,861 UK mortgages). The result is then truncated to a whole number.

The ratio indicators are written with 4 decimals, the counts as whole numbers. An indicator with
nothing to average (no loans in the window) is written as `NaN`.

---

## 4. Prices by quality band (`QualityBandPrice-run<n>.csv`)

Columns `Time; Q0; Q1; …; Q<N−1>`, one per quality band (`N_QUALITIES`, derived from the input
price distribution). Each value is the mean price of the band's sales this month, 0 if none sold.
These are plain means, not the smoothed prices agents use.

---

## 5. Transactions

One row per completed sale or letting, for months from `TIME_TO_START_RECORDING_TRANSACTIONS`
(1000) on. The buyer's values are taken just after the purchase.

**`SaleTransactions-run<n>.csv`** (30 columns):

| Columns | Meaning |
|---|---|
| `modelTime` | month |
| `houseId`, `houseQuality` | the house and its quality band |
| `initialListedPrice`, `timeFirstOffered`, `transactionPrice` | first asking price and its month, and the price paid (after any bid-up) |
| `buyerId`, `buyerAge`, `buyerHasBTLGene` | the buyer, its age and whether it is an investor |
| `buyerMonthlyGrossTotalIncome`, `buyerMonthlyGrossEmploymentIncome`, `buyerMonthlyNetEmploymentIncome` | the buyer's incomes |
| `desiredPurchasePrice`, `buyerPostPurchaseBankBalance`, `buyerCapGainCoeff` | what the buyer wanted to pay, its balance after buying, its weight on expected capital gains |
| `mortgageDownpayment`, `mortgagePrincipal`, `mortgageMonthlyPayment`, `annualInterestRate`, `maturity` | the mortgage terms |
| `ICR` | interest cover ratio, buy-to-let loans only: `ExpAvFlowYield` × price ÷ (principal × annual rate); `NaN` otherwise |
| `firstTimeBuyerMortgage`, `buyToLetMortgage` | the mortgage type |
| `sellerId`, `sellerAge`, `sellerHasBTLGene`, `sellerMonthlyGrossTotalIncome`, `sellerMonthlyGrossEmploymentIncome`, `sellerPostPurchaseBankBalance`, `sellerCapGainCoeff` | the seller; for a new-build house (sold by the construction sector) they are `-1; -1; false; -1; -1; -1; -1` |

**`RentalTransactions-run<n>.csv`** (17 columns): the same house and price columns, the tenant's
id, age, incomes and balance, and the landlord's id, age, investor flag, incomes and balance.
Prices are monthly rents.

---

## 6. Bid-ups (`NBidUpFrequency-run<n>.csv`)

Columns `Model time; F(nBidUps=0); …; F(nBidUps=20)`. When an offer gets several bids, the price
is bid up by a random number of steps (`BIDUP` each) before a winner is drawn. Each column counts
the month's transactions with that number of bid-ups; the last column counts 20 or more.

Each month has **two rows with the same month number**: the sale market's first, then the rental
market's. The counts start again from zero at each market's clearing. Despite the `F(…)` names
these are **counts**, not fractions.

---

## 7. Household micro data

One file per variable, written for months 996, 1008, 1020, … (every 12 months from 996; fixed in
the code, as in Java). Each row is `month; value; value; …`, one value per household, in the
order of the population that month.

The population changes between samples (births and deaths), so **the columns do not follow the
same household from row to row**. Enable `HouseholdID` and use its file to match values to
households.

| File | Flag | Value |
|---|---|---|
| `HouseholdID-run<n>.csv` | `recordHouseholdID` | household id |
| `MonthlyGrossEmploymentIncome-run<n>.csv` | `recordEmploymentIncome` | monthly gross employment income |
| `MonthlyGrossRentalIncome-run<n>.csv` | `recordRentalIncome` | monthly gross rental income (landlords) |
| `BankBalance-run<n>.csv` | `recordBankBalance` | bank balance |
| `HousingWealth-run<n>.csv` | `recordHousingWealth` | value of houses owned less their mortgage principal |
| `TotalDebt-run<n>.csv` | `recordTotalDebt` | mortgage principal on houses owned |
| `NHousesOwned-run<n>.csv` | `recordNHousesOwned` | houses owned |
| `HousingStatus-run<n>.csv` | `recordHousingStatus` | 0 social housing, 1 renting, 2 owner |
| `Age-run<n>.csv` | `recordAge` | age of the household's representative person |
| `NonHousingConsumption-run<n>.csv` | `recordConsumption` | consumption this month (chosen plus essential) |
| `SavingRate-run<n>.csv` | `recordSavingRate` | (disposable income − consumption) ÷ gross total income |

---

## 8. Using the outputs

- **Burn-in.** The model starts far from its steady state. The verification (Level 3) discards
  months 0–199 and summarises each run by the time mean and standard deviation of every main
  output column over months 200–2000. The dashboard's KPIs use their own windows.
- **Several runs.** A single run is one random history. Compare models or policies over many
  seeds. `scripts/python/cpp_port/run_seeds.py` runs N seeds in parallel; `stat_equivalence.py`
  and `relational_alignment.py` compare them.
- **Cost.** The main output is small (about 1 MB per 2,000-month run). Transactions and micro data are
  large (about 140 MB per 2,000-month run with everything on) and slow the run down; turn on only
  what an analysis needs.
- **Scale.** Counts in the main output are for the model's population (`TARGET_POPULATION`, 10,000
  households). Only the core indicators' flow counts are scaled to the UK.
