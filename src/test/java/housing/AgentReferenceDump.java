package housing;

import java.lang.reflect.Field;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeSet;
import java.util.function.BooleanSupplier;

import org.apache.commons.math3.random.MersenneTwister;

import collectors.CreditSupply;
import collectors.HousingMarketStats;
import collectors.RentalMarketStats;
import reference.DataReferenceDump;
import reference.ReferenceCsv;

/**************************************************************************************************
 * Runs the Java agents' deterministic calculations (taxes, the bank's mortgage maths and limits,
 * and every household decision given its random draws) and writes the results, so the C++ agents
 * can be checked value for value.
 *
 * Usage: AgentReferenceDump <outputFile> <config.properties> <dataDir>
 *
 * It lives in package housing to call the agents' package-private methods. The agents read static
 * fields of Model, so it sets up a minimal Model: the config, a central bank, a fresh bank, a
 * credit supply collector, and two stubs for the market statistics (fixed values below, which the
 * C++ test repeats). Model.prng is a scripted generator: every random number a decision draws is
 * given by this program, so a decision is a deterministic function of its inputs and draws.
 *
 * A yes/no decision is "u < p" for one uniform draw u. Instead of a few yes/no answers the dump
 * records p itself, found by bisecting on u: the smallest u for which the answer is no.
 *
 * As the data classes, the agents read Model.config in static initialisers, so each JVM loads one
 * config: run this program once per version.
 *
 * Same CSV columns as ReferenceCsv (case,index,type,bits,value). Cases (inputs are in the case,
 * as raw double bits, so the C++ test replays exactly the same arguments):
 *
 *   fn=tax / fn=ni                   Government.incomeTaxDue / class1NICsDue on a grid of incomes
 *   fn=bank.maxPrice                 Bank.getMaxMortgagePrice on a grid of borrowers
 *   fn=bank.approval;...;field=      Bank.requestApproval, every field of the agreement
 *   fn=bank.scenario                 six months of LTI limits, loans and interest rates
 *   fn=behaviour.*                   HouseholdBehaviour, every method the model calls
 *************************************************************************************************/
public final class AgentReferenceDump {

    // Market statistics seen by the agents (the C++ test uses the same values)
    static final double STUB_SALE_PRICE_FACTOR = 1.1;   // expected sale price = factor * reference price
    static final double STUB_HPI = 1.05;
    static final double STUB_LONG_TERM_HPA = 0.02;
    static final double STUB_RENT_FACTOR = 0.95;        // expected rent = factor * reference rent
    static final double STUB_EXP_AV_FLOW_YIELD = 0.045;
    static final double STUB_AV_OCCUPANCY = 0.93;
    static final double STUB_AV_FLOW_YIELD = 0.05;

    /** u2 that makes a household an investor whenever its buy-to-let probability is positive. */
    static final double INVESTOR = 0.0;
    /** u2 that makes a household a non-investor unless its buy-to-let probability is 1. */
    static final double NOT_INVESTOR = Math.nextDown(1.0);

    private static ScriptedPrng prng;
    private static Config config;

    private AgentReferenceDump() {}

    //----- Set-up -----//

    /** A generator that returns the numbers it is given, and fails if a decision draws more. */
    static final class ScriptedPrng extends MersenneTwister {
        private static final long serialVersionUID = 1L;
        final ArrayDeque<Double> uniforms = new ArrayDeque<>();
        final ArrayDeque<Double> gaussians = new ArrayDeque<>();

        @Override
        public double nextDouble() {
            Double u = uniforms.poll();
            if (u == null) throw new IllegalStateException("no scripted uniform left");
            return u;
        }

        @Override
        public double nextGaussian() {
            Double z = gaussians.poll();
            if (z == null) throw new IllegalStateException("no scripted gaussian left");
            return z;
        }

        @Override
        public int nextInt(int n) {
            throw new IllegalStateException("nextInt is not scripted");
        }

        void forget() {
            uniforms.clear();
            gaussians.clear();
        }
    }

    static final class StubHousingStats extends HousingMarketStats {
        StubHousingStats() { super(null, Model.config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS); }

        @Override
        public double getExpAvSalePriceForQuality(int quality) {
            return STUB_SALE_PRICE_FACTOR * getReferencePriceForQuality(quality);
        }

        @Override
        public double getHPI() { return STUB_HPI; }

        @Override
        public double getLongTermHPA() { return STUB_LONG_TERM_HPA; }
    }

    static final class StubRentalStats extends RentalMarketStats {
        StubRentalStats(HousingMarketStats housingStats) {
            super(housingStats, null, Model.config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS);
        }

        @Override
        public double getExpAvSalePriceForQuality(int quality) {
            return STUB_RENT_FACTOR * getReferencePriceForQuality(quality);
        }

        @Override
        public double getExpAvFlowYield() { return STUB_EXP_AV_FLOW_YIELD; }

        @Override
        public double getAvOccupancyForQuality(int quality) { return STUB_AV_OCCUPANCY; }

        @Override
        public double getAvFlowYieldForQuality(int quality) { return STUB_AV_FLOW_YIELD; }
    }

    static Bank freshBank() {
        Bank bank = new Bank(Model.centralBank);
        bank.init();
        Model.bank = bank;
        return bank;
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: AgentReferenceDump <outputFile> <config.properties> <dataDir>");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());
        Model.config = DataReferenceDump.loadConfig(args[1], args[2]);
        config = Model.config;
        // Everything HouseholdBehaviour copies into static fields must exist before it is first used
        prng = new ScriptedPrng();
        Model.prng = prng;
        Model.government = new Government();
        Model.centralBank = new CentralBank();
        Model.centralBank.init();
        Model.housingMarketStats = new StubHousingStats();
        Model.rentalMarketStats = new StubRentalStats(Model.housingMarketStats);
        Model.creditSupply = new CreditSupply(config.TARGET_POPULATION, config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS);

        try (ReferenceCsv csv = new ReferenceCsv(out)) {
            dumpGovernment(csv);
            dumpBank(csv);
            dumpBankScenario(csv);
            dumpBehaviour(csv);
        }
        System.out.println("Agent reference dump written to " + out.toAbsolutePath());
    }

    //----- Helpers -----//

    static String b(double x) { return ReferenceCsv.bitsHex(x); }

    static void setField(Object target, String name, Object value) throws ReflectiveOperationException {
        Field field = target.getClass().getDeclaredField(name);
        field.setAccessible(true);
        field.set(target, value);
    }

    @SuppressWarnings("unchecked")
    static Map<House, PaymentAgreement> housePayments(Household h) throws ReflectiveOperationException {
        Field field = Household.class.getDeclaredField("housePayments");
        field.setAccessible(true);
        return (Map<House, PaymentAgreement>) field.get(h);
    }

    /** A household and its behaviour, with every field the agents read given explicitly. */
    static final class Profile {
        boolean ftb;
        double age = 40.0;
        double income = 40000.0;
        double balance = 20000.0;
        double lti = 4.5;
        double pct = 0.5;
        double u1 = 0.37;
        double u2 = NOT_INVESTOR;
        double u3 = 0.5;

        String key() {
            return "ftb=" + (ftb ? 1 : 0) + ";age=" + b(age) + ";income=" + b(income) + ";balance=" + b(balance)
                    + ";lti=" + b(lti) + ";pct=" + b(pct) + ";u1=" + b(u1) + ";u2=" + b(u2) + ";u3=" + b(u3);
        }
    }

    static HouseholdBehaviour makeBehaviour(double pct, double u1, double u2, double u3) {
        prng.forget();
        prng.uniforms.add(u1);
        prng.uniforms.add(u2);
        prng.uniforms.add(u3);
        HouseholdBehaviour behaviour = new HouseholdBehaviour(pct);
        prng.forget();
        return behaviour;
    }

    static Household makeHousehold(Profile p) throws ReflectiveOperationException {
        // The constructor draws an income percentile and a behaviour, both replaced below
        prng.forget();
        for (int i = 0; i < 4; i++) prng.uniforms.add(0.5);
        Household h = new Household(prng, p.age);
        prng.forget();
        h.incomePercentile = p.pct;
        h.behaviour = makeBehaviour(p.pct, p.u1, p.u2, p.u3);
        setField(h, "annualGrossEmploymentIncome", p.income);
        setField(h, "monthlyGrossEmploymentIncome", p.income / config.constants.MONTHS_IN_YEAR);
        setField(h, "bankBalance", p.balance);
        setField(h, "isFirstTimeBuyer", p.ftb);
        setField(h, "persistentLTILimit", p.lti);
        return h;
    }

    /** p for a decision that is "u < p" on its only uniform draw: the smallest u answering no. */
    static double threshold(BooleanSupplier decision) {
        if (!decide(decision, 0.0)) return 0.0;
        double lo = 0.0;
        double hi = Math.nextDown(1.0);
        if (decide(decision, hi)) return 1.0;
        while (true) {
            double mid = lo + (hi - lo) / 2.0;
            if (mid == lo || mid == hi) break;
            if (decide(decision, mid)) lo = mid; else hi = mid;
        }
        return hi;
    }

    static boolean decide(BooleanSupplier decision, double u) {
        prng.forget();
        prng.uniforms.add(u);
        boolean result = decision.getAsBoolean();
        prng.forget();
        return result;
    }

    //----- Government -----//

    static void dumpGovernment(ReferenceCsv csv) throws Exception {
        TreeSet<Double> incomes = new TreeSet<>();
        for (int k = 0; k <= 120; k++) incomes.add(2500.0 * k);
        double allowance = config.GOVERNMENT_GENERAL_PERSONAL_ALLOWANCE;
        double limit = config.GOVERNMENT_INCOME_LIMIT_FOR_PERSONAL_ALLOWANCE;
        for (double edge : new double[] {allowance, limit, limit + 2.0 * allowance}) {
            incomes.add(edge - 0.01);
            incomes.add(edge);
            incomes.add(edge + 0.01);
        }
        for (Double band : data.Government.tax.bands) {
            for (double edge : new double[] {band, band + allowance}) {
                incomes.add(edge - 0.01);
                incomes.add(edge + 0.01);
            }
        }
        for (Double band : data.Government.nationalInsurance.bands) {
            incomes.add(band - 0.01);
            incomes.add(band + 0.01);
        }
        for (double income : incomes) {
            csv.writeDouble("fn=tax;income=" + b(income), 0, Model.government.incomeTaxDue(income));
            csv.writeDouble("fn=ni;income=" + b(income), 0, Model.government.class1NICsDue(income));
        }
    }

    //----- Bank -----//

    static double[] bankAges() {
        double limit = config.BANK_AGE_LIMIT;
        double duration = config.MORTGAGE_DURATION_YEARS;
        return new double[] {25.0, limit - duration - 0.5, limit - duration, limit - duration + 0.25, limit - 1.3,
                limit, limit + 0.5};
    }

    static void writeApproval(ReferenceCsv csv, String key, MortgageAgreement a) throws Exception {
        csv.writeDouble(key + ";field=principal", 0, a.principal);
        csv.writeDouble(key + ";field=downPayment", 0, a.downPayment);
        csv.writeDouble(key + ";field=monthlyPayment", 0, a.monthlyPayment);
        csv.writeInt(key + ";field=nPayments", 0, a.nPayments);
        csv.writeDouble(key + ";field=monthlyInterestRate", 0, a.monthlyInterestRate);
        csv.writeDouble(key + ";field=purchasePrice", 0, a.purchasePrice);
    }

    static void dumpBank(ReferenceCsv csv) throws Exception {
        Bank bank = freshBank();
        for (boolean ftb : new boolean[] {true, false}) {
            for (double age : bankAges()) {
                for (double income : new double[] {15000.0, 40000.0, 120000.0}) {
                    for (double balance : new double[] {5000.0, 50000.0, 400000.0}) {
                        for (double lti : new double[] {3.5, 4.5}) {
                            Profile p = new Profile();
                            p.ftb = ftb;
                            p.age = age;
                            p.income = income;
                            p.balance = balance;
                            p.lti = lti;
                            Household h = makeHousehold(p);
                            for (boolean home : new boolean[] {true, false}) {
                                String key = p.key() + ";home=" + (home ? 1 : 0);
                                double max = bank.getMaxMortgagePrice(h, home);
                                csv.writeDouble("fn=bank.maxPrice;" + key, 0, max);
                                // Prices the household can afford, so requestApproval never exits
                                double cap = Double.isInfinite(max) ? 2.0e6 : max;
                                for (double fraction : new double[] {0.25, 0.6, 1.0}) {
                                    double price = fraction * cap;
                                    for (double dd : new double[] {0.0, 10000.0, 1.0e9}) {
                                        writeApproval(csv, "fn=bank.approval;" + key + ";price=" + b(price) + ";dd="
                                                + b(dd), bank.requestApproval(h, price, dd, home));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    /** Six months of approvals in principle, loans and interest rate updates. */
    static void dumpBankScenario(ReferenceCsv csv) throws Exception {
        Bank bank = freshBank();
        int row = 0;
        for (int month = 0; month < 6; month++) {
            for (int j = 0; j < 8; j++) {
                Profile p = new Profile();
                p.ftb = j % 2 == 0;
                p.age = 28.0 + 3.0 * j;
                p.income = 20000.0 + 7000.0 * j + 3000.0 * month;
                p.balance = 15000.0 + 9000.0 * j;
                Household h = makeHousehold(p);
                String key = "fn=bank.scenario;month=" + month + ";j=" + j;
                double lti = bank.getLoanToIncomeLimit(p.ftb);
                csv.writeDouble(key + ";what=lti", row++, lti);
                setField(h, "persistentLTILimit", lti);
                double max = bank.getMaxMortgagePrice(h, true);
                csv.writeDouble(key + ";what=maxPrice", row++, max);
                double price = 0.9 * max;
                bank.acceptApprovalInPrincipleLetter(p.balance, price, p.income, p.ftb);
                if (j % 3 != 2) {
                    csv.writeDouble(key + ";what=homeLoan", row++,
                            bank.requestLoan(h, price, 0.5 * p.balance, true).principal);
                }
                if (j == 7) {
                    double maxBTL = bank.getMaxMortgagePrice(h, false);
                    csv.writeDouble(key + ";what=maxPriceBTL", row++, maxBTL);
                    csv.writeDouble(key + ";what=btlLoan", row++,
                            bank.requestLoan(h, 0.8 * Math.min(maxBTL, 2.0e6), 0.0, false).principal);
                }
            }
            bank.step(1000);
            String key = "fn=bank.scenario;month=" + month;
            csv.writeDouble(key + ";what=rate", row++, bank.getMortgageInterestRate());
            csv.writeDouble(key + ";what=spread", row++, bank.getInterestSpread());
            csv.writeInt(key + ";what=nMortgages", row++, bank.mortgages.size());
        }
        // A month without lending in a small population: the rate falls to the base rate floor
        bank.step(10);
        csv.writeDouble("fn=bank.scenario;month=6;what=rate", row++, bank.getMortgageInterestRate());
        csv.writeDouble("fn=bank.scenario;month=6;what=spread", row++, bank.getInterestSpread());
    }

    //----- HouseholdBehaviour -----//

    static void dumpBehaviour(ReferenceCsv csv) throws Exception {
        freshBank();
        int n = config.derivedParams.N_QUALITIES;
        int[] qualities = {0, n / 2, n - 1};

        // Constructor
        for (double pct : new double[] {0.05, 0.3, 0.6, 0.9, 0.99}) {
            for (double u2 : new double[] {0.0, 0.001, 0.05, 0.2, 0.9}) {
                for (double u3 : new double[] {0.05, 0.5, 0.95}) {
                    HouseholdBehaviour behaviour = makeBehaviour(pct, 0.37, u2, u3);
                    String key = "fn=behaviour.new;pct=" + b(pct) + ";u1=" + b(0.37) + ";u2=" + b(u2) + ";u3=" + b(u3);
                    csv.writeDouble(key + ";what=propensity", 0, behaviour.getPropensityToSave());
                    csv.writeInt(key + ";what=investor", 0, behaviour.isPropertyInvestor() ? 1 : 0);
                    csv.writeDouble(key + ";what=capGain", 0, behaviour.getBTLCapGainCoefficient());
                }
            }
        }

        HouseholdBehaviour b0 = makeBehaviour(0.5, 0.37, NOT_INVESTOR, 0.5);
        double[] gaussians = {-2.5, -0.5, 0.0, 0.7, 2.5};
        double[] uniforms = {0.0, 0.1, 0.5, 0.9, 0.999};

        for (double balance : new double[] {0.0, 5000.0, 50000.0, 500000.0}) {
            for (double income : new double[] {10000.0, 40000.0, 150000.0}) {
                for (double disposable : new double[] {-500.0, 0.0, 800.0, 4000.0}) {
                    csv.writeDouble("fn=behaviour.consumption;balance=" + b(balance) + ";income=" + b(income)
                            + ";disposable=" + b(disposable), 0, b0.getDesiredConsumption(balance, income, disposable));
                }
            }
        }
        for (double income : new double[] {5000.0, 20000.0, 45000.0, 150000.0, 1.0e6}) {
            for (double z : gaussians) {
                prng.forget();
                prng.gaussians.add(z);
                csv.writeDouble("fn=behaviour.purchasePrice;income=" + b(income) + ";z=" + b(z), 0,
                        b0.updateDesiredPurchasePrice(income));
                for (double net : new double[] {300.0, 1500.0, 6000.0}) {
                    prng.forget();
                    prng.gaussians.add(z);
                    csv.writeDouble("fn=behaviour.rentPrice;income=" + b(income) + ";net=" + b(net) + ";z=" + b(z), 0,
                            b0.getDesiredRentPrice(income, net));
                }
            }
        }
        for (int q : qualities) {
            for (double u : uniforms) {
                for (double principal : new double[] {0.0, 1.0e5, 1.0e7}) {
                    prng.forget();
                    prng.uniforms.add(u);
                    csv.writeDouble("fn=behaviour.salePrice;q=" + q + ";principal=" + b(principal) + ";u=" + b(u), 0,
                            b0.getInitialSalePrice(q, principal));
                }
                prng.forget();
                prng.uniforms.add(u);
                csv.writeDouble("fn=behaviour.rentListing;q=" + q + ";u=" + b(u), 0, b0.getInitialRentPrice(q));
            }
        }
        prng.forget();

        // Down payments
        for (boolean ftb : new boolean[] {true, false}) {
            for (double balance : new double[] {2000.0, 40000.0, 900000.0}) {
                for (double pct : new double[] {0.1, 0.5, 0.95}) {
                    for (double u2 : new double[] {NOT_INVESTOR, INVESTOR}) {
                        Profile p = new Profile();
                        p.ftb = ftb;
                        p.balance = balance;
                        p.pct = pct;
                        p.u2 = u2;
                        Household h = makeHousehold(p);
                        for (double price : new double[] {80000.0, 300000.0}) {
                            for (boolean home : new boolean[] {true, false}) {
                                for (double z : new double[] {-1.0, 0.4}) {
                                    prng.forget();
                                    prng.gaussians.add(z);
                                    double dd = h.behaviour.decideDownPayment(h, price, home);
                                    prng.forget();
                                    csv.writeDouble("fn=behaviour.downpayment;" + p.key() + ";price=" + b(price)
                                            + ";home=" + (home ? 1 : 0) + ";z=" + b(z), 0, dd);
                                }
                            }
                        }
                    }
                }
            }
        }

        // Rent or buy, with the price and down payment a household in social housing would bid
        for (boolean ftb : new boolean[] {true, false}) {
            for (double balance : new double[] {3000.0, 30000.0, 300000.0}) {
                for (double income : new double[] {18000.0, 45000.0, 150000.0}) {
                    for (double age : new double[] {30.0, 58.0}) {
                        for (double u2 : new double[] {NOT_INVESTOR, INVESTOR}) {
                            Profile p = new Profile();
                            p.ftb = ftb;
                            p.balance = balance;
                            p.income = income;
                            p.age = age;
                            p.u2 = u2;
                            Household h = makeHousehold(p);
                            for (double desired : new double[] {50000.0, 150000.0, 400000.0, 1.2e6, 5.0e6}) {
                                String key = "fn=behaviour.buy;" + p.key() + ";desired=" + b(desired);
                                double price = Math.min(desired, Model.bank.getMaxMortgagePrice(h, true));
                                prng.forget();
                                prng.gaussians.add(0.0);
                                double dd = h.behaviour.decideDownPayment(h, price, true);
                                prng.forget();
                                csv.writeDouble(key + ";what=price", 0, price);
                                csv.writeDouble(key + ";what=downpayment", 0, dd);
                                csv.writeDouble(key + ";what=p", 0,
                                        threshold(() -> h.behaviour.decideRentOrPurchase(h, price, dd, desired)));
                            }
                        }
                    }
                }
            }
        }

        // Selling an investment property: a home and nExtra investment properties, the first of
        // which is the one considered
        for (int nExtra = 1; nExtra <= 3; nExtra++) {
            for (int q : new int[] {0, n / 2}) {
                double marketPrice = Model.housingMarketStats.getExpAvSalePriceForQuality(q);
                for (double principalFraction : new double[] {0.0, 0.5, 0.95, 2.0}) {
                    for (int nPayments : new int[] {12, 200}) {
                        for (double balance : new double[] {1000.0, 1.5e5, 1.0e6}) {
                            for (boolean let : new boolean[] {true, false}) {
                                for (double rentFraction : new double[] {0.004, 0.006}) {
                                    for (double u3 : new double[] {0.05, 0.5, 0.95}) {
                                        Profile p = new Profile();
                                        p.age = 45.0;
                                        p.income = 60000.0;
                                        p.balance = balance;
                                        p.pct = 0.95;
                                        p.u2 = INVESTOR;
                                        p.u3 = u3;
                                        Household h = makeHousehold(p);
                                        List<House> extras = ownHouses(h, nExtra, q, principalFraction * marketPrice,
                                                nPayments);
                                        House target = extras.get(0);
                                        if (let) {
                                            target.putForRent(new HouseOfferRecord(target, rentFraction * marketPrice,
                                                    false));
                                        }
                                        String key = "fn=behaviour.sell;" + p.key() + ";nExtra=" + nExtra + ";q=" + q
                                                + ";principal=" + b(principalFraction * marketPrice) + ";nPayments="
                                                + nPayments + ";let=" + (let ? 1 : 0) + ";rent="
                                                + b(rentFraction * marketPrice);
                                        csv.writeDouble(key, 0,
                                                threshold(() -> h.behaviour.decideToSellInvestmentProperty(target, h)));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Buying an investment property, owning a home and nExtra - 1 debt-free investments
        for (int nOwned = 1; nOwned <= 3; nOwned++) {
            for (double balance : new double[] {1000.0, 50000.0, 500000.0}) {
                for (double income : new double[] {30000.0, 90000.0}) {
                    for (double age : new double[] {40.0, 70.0}) {
                        for (double u3 : new double[] {0.05, 0.5, 0.95}) {
                            Profile p = new Profile();
                            p.age = age;
                            p.income = income;
                            p.balance = balance;
                            p.pct = 0.95;
                            p.u2 = INVESTOR;
                            p.u3 = u3;
                            Household h = makeHousehold(p);
                            ownHouses(h, nOwned - 1, n / 2, 0.0, 0);
                            csv.writeDouble("fn=behaviour.invest;" + p.key() + ";nOwned=" + nOwned, 0,
                                    threshold(() -> h.behaviour.decideToBuyInvestmentProperty(h)));
                        }
                    }
                }
            }
        }

        // Price cuts
        House house = new House(n / 2);
        for (double u : new double[] {0.0, 0.05, 0.5, 0.95}) {
            for (double z : new double[] {-1.5, 0.0, 2.0, 4.0}) {  // 4: a cut past the floor of half the price
                HouseOfferRecord sale = new HouseOfferRecord(house, 250000.0, false);
                prng.forget();
                prng.uniforms.add(u);
                prng.gaussians.add(z);
                csv.writeDouble("fn=behaviour.rethinkSale;price=" + b(250000.0) + ";u=" + b(u) + ";z=" + b(z), 0,
                        b0.rethinkHouseSalePrice(sale));
                HouseOfferRecord rent = new HouseOfferRecord(house, 1200.0, false);
                prng.forget();
                prng.uniforms.add(u);
                prng.gaussians.add(z);
                csv.writeDouble("fn=behaviour.rethinkRent;price=" + b(1200.0) + ";u=" + b(u) + ";z=" + b(z), 0,
                        b0.rethinkHouseRentPrice(rent));
                prng.forget();
            }
        }
    }

    /**
     * Give h a home (quality 10, no debt) and nExtra investment properties of quality q, each with
     * an interest-only buy-to-let mortgage of this principal and number of payments left.
     */
    static List<House> ownHouses(Household h, int nExtra, int q, double principal, int nPayments)
            throws ReflectiveOperationException {
        Map<House, PaymentAgreement> payments = housePayments(h);
        House home = new House(10);
        MortgageAgreement homeMortgage = new MortgageAgreement(h, false);
        payments.put(home, homeMortgage);
        home.owner = h;
        home.resident = h;
        setField(h, "home", home);
        List<House> extras = new ArrayList<>();
        for (int i = 0; i < nExtra; i++) {
            House house = new House(q);
            MortgageAgreement mortgage = new MortgageAgreement(h, true);
            mortgage.principal = principal;
            mortgage.nPayments = nPayments;
            mortgage.monthlyInterestRate = 0.04 / config.constants.MONTHS_IN_YEAR;
            mortgage.monthlyPayment = principal * mortgage.monthlyInterestRate;
            payments.put(house, mortgage);
            house.owner = h;
            extras.add(house);
        }
        return extras;
    }
}
