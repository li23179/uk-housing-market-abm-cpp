package housing;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.Random;

import org.apache.commons.math3.random.MersenneTwister;

import collectors.CoreIndicators;
import collectors.CreditSupply;
import collectors.HouseholdStats;
import collectors.HousingMarketStats;
import collectors.MicroDataRecorder;
import collectors.Recorder;
import collectors.RentalMarketStats;
import collectors.StatsProbe;
import collectors.TransactionRecorder;
import utilities.PriorityQueue2D;
import reference.DataReferenceDump;
import reference.ReferenceCsv;

/**************************************************************************************************
 * Runs the Java collectors on a scripted world of households, a bank and the two markets, month by
 * month, and writes every value they report and the output files they write, so the C++
 * collectors can be checked value for value and the C++ files byte for byte.
 *
 * Usage: CollectorReferenceDump <outputFile> <outputFolder> <config.properties> <dataDir>
 *
 * The world is real Java code: households with given incomes, wealth and behaviour (as
 * AgentReferenceDump.Profile), houses built by the construction sector and sold to them, a real
 * bank lending to them, and the real markets clearing their bids and completing transactions
 * (moving households, signing mortgages and tenancies). What would be random in the model is
 * scripted here and written out, so the C++ test replays exactly the same operations:
 *
 *  - which houses are built, offered, repriced and bid for, at which prices (from java.util.Random,
 *    as multiples of the average prices that are never exactly 1, so no price ties with an
 *    average: those are compared with >=, and the C++ averages may differ in the last bits);
 *  - every number the markets' clearing draws (as MarketReferenceDump);
 *  - the rent of a house a household puts on the rental market while a transaction completes (an
 *    investor's new purchase, or a house a tenant left): the household prices it at random, so it
 *    is withdrawn and offered again at a scripted rent (op=relist).
 *
 * Tenancy lengths are also random, and differ between Java and C++, but no collector reads them
 * and no tenancy ends within the scenario.
 *
 * The model's month (Model.modelStep) is followed for the collectors: credit counters reset, sale
 * statistics before clearing, clearing, sale statistics after; the same for rentals; household
 * statistics; credit statistics; the bank's monthly step; the month's output. Months run from
 * T0 = 984 so that micro data (sampled at 996 and 1008) are written. Two runs are made, so the
 * multi-run core indicator files get two lines.
 *
 * The config's output flags are all switched on, and transactions are written from T0 + 3.
 *
 * Every operation is a case run=<r>;step=<n>;op=<op>;... in order (the C++ test is an interpreter
 * of these), with results as values to compare:
 *
 *   op=open                                      open the run's files, start a simulation
 *   op=household;<Profile.key()>                 index 0 the household's id
 *   op=month;t=                                  the month starts
 *   op=build;quality=;price=                     index 0 house id, 1 record id (new build offered)
 *   op=offer;house=;price=;btl=                  index 0 record id (offered by its owner)
 *   op=update;house=;price=                      sale offer repriced; index 0 houses on market
 *   op=bid;market=;household=;price=;btl=;dp=    index 0 record id; a sale bid is counted by
 *                                                HouseholdStats.count(Non)BTLBidsAboveExpAvSalePrice
 *   op=cashFlows;consumption=;rent=;downpayment=;principal=;interest=
 *                                                amounts added to HouseholdStats' cash flows
 *   op=creditPre / creditPost                    CreditSupply.preClearingResetCounters / postClearingRecord
 *   op=statsPre;market= / statsPost;market=      market statistics before / after clearing
 *   op=clear;market=;what=pq / what=py           before clearing: index k, id of the k-th offer in
 *                                                the price-quality / price-yield (sale) queue
 *   op=clear;market=;what=draw;kind=u|int;n=     the clearing's draws (as MarketReferenceDump)
 *   op=clear;market=;what=done                   clear the market; index 0 houses left on it
 *   op=relist;house=;price=                      index 0 the new rental record id
 *   op=householdsRecord;stock=                   HouseholdStats.record with this housing stock
 *   op=bankStep                                  Bank.step(number of households)
 *   op=write                                     Recorder.writeTimeStampResults
 *   op=stats;collector=;name=                    a reported value (index: element)
 *   op=finishRun;last=0|1 / op=finish            close the run's / all files
 *************************************************************************************************/
public final class CollectorReferenceDump {

    static final int T0 = 984;
    static final int N_MONTHS = 30;
    static final int N_HOUSEHOLDS = 80;
    static final int N_RUNS = 2;
    static final int TRANSACTIONS_FROM = T0 + 3;

    /** Model.prng: gives the numbers it is given (to create households), then a MersenneTwister's. */
    static final class FallbackPrng extends MersenneTwister {
        private static final long serialVersionUID = 1L;
        final ArrayDeque<Double> uniforms = new ArrayDeque<>();

        FallbackPrng(long seed) { super(seed); }

        @Override
        public double nextDouble() {
            Double u = uniforms.poll();
            return u != null ? u : super.nextDouble();
        }
    }

    private static FallbackPrng prng;
    private static ReferenceCsv csv;
    private static String prefix;
    private static int step;
    private static MarketReferenceDump.LoggingPrng saleDraws;
    private static MarketReferenceDump.LoggingPrng rentalDraws;

    private CollectorReferenceDump() {}

    public static void main(String[] args) throws Exception {
        if (args.length != 4) {
            System.err.println("Usage: CollectorReferenceDump <outputFile> <outputFolder> <config.properties> <dataDir>");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());
        Path folder = Paths.get(args[1]);
        Files.createDirectories(folder);
        String outputFolder = folder.toString() + "/";

        Config config = DataReferenceDump.loadConfig(args[2], args[3]);
        Model.config = config;
        switchOnOutput(config);

        // The world, created before any household (HouseholdBehaviour keeps Model's statistics and
        // generator in static fields when first used)
        prng = new FallbackPrng(1);
        Model.prng = prng;
        Model.government = new Government();
        Model.centralBank = new CentralBank();
        Model.construction = new Construction(prng);
        Model.households = new ArrayList<>();
        saleDraws = new MarketReferenceDump.LoggingPrng(11);
        rentalDraws = new MarketReferenceDump.LoggingPrng(12);
        Model.houseSaleMarket = new HouseSaleMarket(saleDraws);
        Model.houseRentalMarket = new HouseRentalMarket(rentalDraws);
        int window = config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS;
        Model.transactionRecorder = new TransactionRecorder(outputFolder);
        Model.microDataRecorder = new MicroDataRecorder(outputFolder);
        Model.creditSupply = new CreditSupply(config.TARGET_POPULATION, window);
        Model.coreIndicators = new CoreIndicators();
        Model.householdStats = new HouseholdStats();
        Model.housingMarketStats = new HousingMarketStats(Model.houseSaleMarket, window);
        Model.rentalMarketStats = new RentalMarketStats(Model.housingMarketStats, Model.houseRentalMarket, window);
        Model.bank = new Bank(Model.centralBank);
        Recorder recorder = new Recorder(outputFolder);

        try (ReferenceCsv file = new ReferenceCsv(out)) {
            csv = file;
            recorder.openMultiRunFiles(config.recordCoreIndicators);
            for (int run = 1; run <= N_RUNS; run++) runScenario(run, recorder);
            recorder.finish(config.recordCoreIndicators);
            mark("finish");
        }
        System.out.println("Collector reference dump written to " + out.toAbsolutePath() + " and " + folder);
    }

    static void switchOnOutput(Config config) {
        config.recordTransactions = true;
        config.TIME_TO_START_RECORDING_TRANSACTIONS = TRANSACTIONS_FROM;
        config.recordNBidUpFrequency = true;
        config.recordCoreIndicators = true;
        config.recordQualityBandPrice = true;
        config.recordHouseholdID = true;
        config.recordEmploymentIncome = true;
        config.recordRentalIncome = true;
        config.recordBankBalance = true;
        config.recordHousingWealth = true;
        config.recordTotalDebt = true;
        config.recordNHousesOwned = true;
        config.recordHousingStatus = true;
        config.recordAge = true;
        config.recordConsumption = true;
        config.recordSavingRate = true;
    }

    //----- Writing operations -----//

    static String b(double x) { return ReferenceCsv.bitsHex(x); }

    /** A new operation's case. */
    static String op(String text) {
        return prefix + step++ + ";op=" + text;
    }

    /** An operation with no result: written with a dummy value so the C++ test sees it. */
    static void mark(String text) throws Exception {
        csv.writeInt(op(text), 0, 0);
    }

    //----- The scenario -----//

    static void runScenario(int run, Recorder recorder) throws Exception {
        Config config = Model.config;
        int nQualities = config.derivedParams.N_QUALITIES;
        prefix = "run=" + run + ";step=";
        step = 0;
        Random random = new Random(run);

        // Model.main's per-run set-up and Model.init
        Model.nSimulation = run;
        recorder.openSingleRunFiles(run, config.recordQualityBandPrice, nQualities);
        Model.transactionRecorder.openSingleRunFiles(run, config.recordTransactions, config.recordNBidUpFrequency);
        Model.microDataRecorder.openSingleRunSingleVariableFiles(run, config.recordHouseholdID,
                config.recordEmploymentIncome, config.recordRentalIncome, config.recordBankBalance,
                config.recordHousingWealth, config.recordTotalDebt, config.recordNHousesOwned,
                config.recordHousingStatus, config.recordAge, config.recordConsumption, config.recordSavingRate);
        Model.construction.init();
        Model.houseSaleMarket.init();
        Model.houseRentalMarket.init();
        Model.centralBank.init();
        Model.bank.init();
        Model.housingMarketStats.init();
        Model.rentalMarketStats.init();
        Model.householdStats.init();
        Model.creditSupply.init();
        Model.households.clear();
        Household.resetIdPoolForNewSimulation();
        House.resetIdPoolForNewSimulation();
        HousingMarketRecord.resetIdPoolForNewSimulation();
        mark("open");

        for (int i = 0; i < N_HOUSEHOLDS; i++) {
            AgentReferenceDump.Profile p = new AgentReferenceDump.Profile();
            p.ftb = true;
            p.age = 22 + random.nextInt(50);
            p.income = 12000.0 + 4000.0 * random.nextInt(25);
            p.balance = 1000.0 + 4000.0 * random.nextInt(30);
            p.lti = 4.5;
            p.pct = 0.05 + 0.05 * random.nextInt(19);
            p.u1 = random.nextDouble();
            p.u2 = random.nextInt(5) < 2 ? AgentReferenceDump.INVESTOR : AgentReferenceDump.NOT_INVESTOR;
            p.u3 = random.nextDouble();
            Household h = makeHousehold(p);
            Model.households.add(h);
            csv.writeInt(op("household;" + p.key()), 0, h.id);
        }

        int housingStock = 0;
        for (int m = 0; m < N_MONTHS; m++) {
            int t = T0 + m;
            Model.t = t;
            mark("month;t=" + t);
            HousingMarketStats saleStats = Model.housingMarketStats;
            RentalMarketStats rentalStats = Model.rentalMarketStats;

            // New houses from the construction sector, more at the start
            int nBuild = m < 3 ? 20 : random.nextInt(6);
            for (int k = 0; k < nBuild; k++) {
                int quality = random.nextInt(nQualities);
                double price = saleStats.getExpAvSalePriceForQuality(quality) * (0.851 + 0.05 * random.nextInt(5));
                House house = new House(quality);
                house.owner = Model.construction;
                housingStock++;
                AgentReferenceDump.setField(Model.construction, "housingStock", housingStock);
                HouseOfferRecord offer = Model.houseSaleMarket.offer(house, price, false);
                String c = op("build;quality=" + quality + ";price=" + b(price));
                csv.writeInt(c, 0, house.id);
                csv.writeInt(c, 1, offer.getId());
            }

            // Households: bids for a home, investors' bids, homes and investment properties for sale
            for (Household h : Model.households) {
                double balance = h.getBankBalance();
                double dp = Math.floor(balance * (0.3 + 0.1 * random.nextInt(6)));
                if (h.getHome() == null) {
                    if (random.nextInt(3) == 0) {
                        bidForSale(h, random, true, dp);
                    } else if (random.nextBoolean()) {
                        int quality = random.nextInt(nQualities);
                        double rent = rentalStats.getExpAvSalePriceForQuality(quality) * (0.901 + 0.05 * random.nextInt(6));
                        Model.houseRentalMarket.bid(h, rent, false, 0.0);
                        writeBid("rental", h, rent, false, 0.0);
                    }
                } else if (h.isRenting()) {
                    if (random.nextInt(6) == 0) bidForSale(h, random, true, dp);
                } else if (h.behaviour.isPropertyInvestor() && random.nextBoolean()) {
                    bidForSale(h, random, false, dp);
                } else if (random.nextInt(8) == 0) {
                    offerOwnHouse(h, random);
                }
            }

            // Cash flows households report while stepping (not stepped here)
            double[] flows = new double[5];
            for (int k = 0; k < flows.length; k++) flows[k] = 1000.0 * random.nextInt(500) + 0.25 * random.nextInt(4);
            Model.householdStats.addNonHousingConsumption(flows[0]);
            Model.householdStats.addRentalCashOutflow(flows[1]);
            Model.householdStats.addDownpaymentCashOutflow(flows[2]);
            Model.householdStats.addMortgagePrincipalPayment(flows[3]);
            Model.householdStats.addMortgageInterestPayment(flows[4]);
            mark("cashFlows;consumption=" + b(flows[0]) + ";rent=" + b(flows[1]) + ";downpayment=" + b(flows[2])
                    + ";principal=" + b(flows[3]) + ";interest=" + b(flows[4]));

            // Some sale offers repriced
            List<HouseOfferRecord> saleOffers = new ArrayList<>();
            for (HousingMarketRecord record : Model.houseSaleMarket.getOffersPQ()) saleOffers.add((HouseOfferRecord) record);
            for (int k = 0; k < 3 && !saleOffers.isEmpty(); k++) {
                HouseOfferRecord offer = saleOffers.remove(random.nextInt(saleOffers.size()));
                double price = offer.getPrice() * (random.nextBoolean() ? 0.97 : 1.02);
                Model.houseSaleMarket.updateOffer(offer, price);
                csv.writeInt(op("update;house=" + offer.getHouse().id + ";price=" + b(price)), 0,
                        Model.houseSaleMarket.getnHousesOnMarket());
            }

            // The model's month, from the credit counters on
            Model.creditSupply.preClearingResetCounters(t);
            mark("creditPre");
            saleStats.preClearingRecord(t);
            mark("statsPre;market=sale");
            clear(Model.houseSaleMarket, saleDraws, "sale");
            saleStats.postClearingRecord();
            mark("statsPost;market=sale");
            relistNewRentalOffers(t, random);
            rentalStats.preClearingRecord(t);
            mark("statsPre;market=rental");
            clear(Model.houseRentalMarket, rentalDraws, "rental");
            rentalStats.postClearingRecord();
            mark("statsPost;market=rental");
            Model.householdStats.record();
            mark("householdsRecord;stock=" + housingStock);
            Model.creditSupply.postClearingRecord();
            mark("creditPost");
            Model.bank.step(Model.households.size());
            mark("bankStep");
            recorder.writeTimeStampResults(config.recordCoreIndicators, t, config.recordQualityBandPrice);
            mark("write");

            double[] salePrices = {50000.0, saleStats.getExpAvSalePriceForQuality(nQualities / 2), 1e9};
            double[] rents = {100.0, rentalStats.getExpAvSalePriceForQuality(nQualities / 2), 1e6};
            String s = prefix + step++ + ";op=stats;collector=";
            StatsProbe.market(csv, s + "sale;name=", saleStats, salePrices);
            StatsProbe.market(csv, s + "rental;name=", rentalStats, rents);
            StatsProbe.households(csv, s + "households;name=", Model.householdStats);
            StatsProbe.credit(csv, s + "credit;name=", Model.creditSupply);
            StatsProbe.core(csv, s + "core;name=", Model.coreIndicators);
        }

        recorder.finishRun(config.recordCoreIndicators, config.recordQualityBandPrice, run == N_RUNS);
        Model.transactionRecorder.finishRun(config.recordTransactions, config.recordNBidUpFrequency);
        Model.microDataRecorder.finishRun(config.recordHouseholdID, config.recordEmploymentIncome,
                config.recordRentalIncome, config.recordBankBalance, config.recordHousingWealth,
                config.recordTotalDebt, config.recordNHousesOwned, config.recordHousingStatus,
                config.recordAge, config.recordConsumption, config.recordSavingRate);
        mark("finishRun;last=" + (run == N_RUNS ? 1 : 0));
    }

    /** A household as the profile describes it (as AgentReferenceDump.makeHousehold). */
    static Household makeHousehold(AgentReferenceDump.Profile p) throws ReflectiveOperationException {
        // The constructor draws an income percentile and a behaviour, both replaced below
        prng.uniforms.clear();
        for (int i = 0; i < 4; i++) prng.uniforms.add(0.5);
        Household h = new Household(prng, p.age);
        prng.uniforms.clear();
        h.incomePercentile = p.pct;
        prng.uniforms.add(p.u1);
        prng.uniforms.add(p.u2);
        prng.uniforms.add(p.u3);
        h.behaviour = new HouseholdBehaviour(p.pct);
        prng.uniforms.clear();
        AgentReferenceDump.setField(h, "annualGrossEmploymentIncome", p.income);
        AgentReferenceDump.setField(h, "monthlyGrossEmploymentIncome", p.income / Model.config.constants.MONTHS_IN_YEAR);
        AgentReferenceDump.setField(h, "bankBalance", p.balance);
        AgentReferenceDump.setField(h, "isFirstTimeBuyer", p.ftb);
        AgentReferenceDump.setField(h, "persistentLTILimit", p.lti);
        return h;
    }

    /** A bid for a home (isHome) or an investment, no higher than the bank would lend for. */
    static void bidForSale(Household h, Random random, boolean isHome, double dp) throws Exception {
        int nQualities = Model.config.derivedParams.N_QUALITIES;
        int quality = random.nextInt(nQualities);
        double desired = Model.housingMarketStats.getExpAvSalePriceForQuality(quality) * (0.951 + 0.05 * random.nextInt(5));
        double price = Math.min(desired, Model.bank.getMaxMortgagePrice(h, isHome));
        // Counted as households count their bids
        if (isHome) {
            Model.householdStats.countNonBTLBidsAboveExpAvSalePrice(price);
        } else {
            Model.householdStats.countBTLBidsAboveExpAvSalePrice(price);
        }
        Model.houseSaleMarket.bid(h, price, !isHome, dp);
        writeBid("sale", h, price, !isHome, dp);
    }

    static void writeBid(String market, Household h, double price, boolean btl, double dp) throws Exception {
        List<HouseBidderRecord> bids = (market.equals("sale") ? Model.houseSaleMarket : Model.houseRentalMarket).getBids();
        csv.writeInt(op("bid;market=" + market + ";household=" + h.id + ";price=" + b(price) + ";btl=" + (btl ? 1 : 0)
                + ";dp=" + b(dp)), 0, bids.get(bids.size() - 1).getId());
    }

    /** An owner-occupier sells its home, or an investor one of its investment properties. */
    static void offerOwnHouse(Household h, Random random) throws Exception {
        House house = null;
        for (Map.Entry<House, PaymentAgreement> entry : h.getHousePayments().entrySet()) {
            House candidate = entry.getKey();
            if (candidate.owner == h && !candidate.isOnMarket() && entry.getValue() instanceof MortgageAgreement
                    && (candidate != h.getHome() || random.nextBoolean())) {
                house = candidate;
                break;
            }
        }
        if (house == null) return;
        boolean btl = house != h.getHome();
        double price = Model.housingMarketStats.getExpAvSalePriceForQuality(house.getQuality())
                * (0.951 + 0.05 * random.nextInt(4));
        HouseOfferRecord offer = Model.houseSaleMarket.offer(house, price, btl);
        csv.writeInt(op("offer;house=" + house.id + ";price=" + b(price) + ";btl=" + (btl ? 1 : 0)), 0, offer.getId());
    }

    static void clear(HousingMarket market, MarketReferenceDump.LoggingPrng draws, String name) throws Exception {
        String c = op("clear;market=" + name + ";what=");
        // The queues before clearing (ids in order), so a difference shows before it matters
        int k = 0;
        for (HousingMarketRecord record : market.getOffersPQ()) csv.writeInt(c + "pq", k++, record.getId());
        if (market instanceof HouseSaleMarket) {
            @SuppressWarnings("unchecked")
            PriorityQueue2D<HousingMarketRecord> py = (PriorityQueue2D<HousingMarketRecord>)
                    MarketReferenceDump.field(HouseSaleMarket.class, market, "offersPY");
            k = 0;
            for (HousingMarketRecord record : py) csv.writeInt(c + "py", k++, record.getId());
        }
        draws.draws.clear();
        market.clearMarket();
        for (int i = 0; i < draws.draws.size(); i++) {
            String[] d = draws.draws.get(i);
            if (d[0].equals("u")) {
                csv.writeRaw(c + "draw;kind=u", i, "double", d[1],
                        Double.toString(Double.longBitsToDouble(Long.parseUnsignedLong(d[1], 16))));
            } else {
                csv.writeInt(c + "draw;kind=int;n=" + d[1], i, Integer.parseInt(d[2]));
            }
        }
        csv.writeInt(c + "done", 0, market.getnHousesOnMarket());
    }

    /**
     * Rental offers made this month while the sale market's transactions completed were priced
     * at random by their landlords: offer them again at a scripted rent.
     */
    static void relistNewRentalOffers(int t, Random random) throws Exception {
        List<HouseOfferRecord> fresh = new ArrayList<>();
        for (HousingMarketRecord record : Model.houseRentalMarket.getOffersPQ()) {
            HouseOfferRecord offer = (HouseOfferRecord) record;
            if (offer.gettInitialListing() == t) fresh.add(offer);
        }
        for (HouseOfferRecord offer : fresh) {
            House house = offer.getHouse();
            double rent = Model.rentalMarketStats.getExpAvSalePriceForQuality(house.getQuality())
                    * (0.901 + 0.05 * random.nextInt(5));
            Model.houseRentalMarket.removeOffer(offer);
            HouseOfferRecord again = Model.houseRentalMarket.offer(house, rent, false);
            csv.writeInt(op("relist;house=" + house.id + ";price=" + b(rent)), 0, again.getId());
        }
    }
}
