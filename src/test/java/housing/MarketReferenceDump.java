package housing;

import java.lang.reflect.Field;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;

import org.apache.commons.math3.random.MersenneTwister;

import collectors.CreditSupply;
import reference.DataReferenceDump;
import reference.ReferenceCsv;
import utilities.PriorityQueue2D;

/**************************************************************************************************
 * Runs the Java sale and rental markets on scripted scenarios of offers, bids, price changes,
 * withdrawals and clearings, and writes every result, so the C++ markets can be checked value for
 * value.
 *
 * Usage: MarketReferenceDump <outputFile> <config.properties> <dataDir>
 *
 * The scenarios are generated here from fixed seeds and written out operation by operation, so
 * the C++ test replays exactly the same operations without generating anything. The markets'
 * own generator records every number clearing draws: a uniform for each bid-up count (commons-math
 * samples GeometricDistribution by inverting its CDF at prng.nextDouble()) and the bound and
 * result of each prng.nextInt(n) choosing among winning bids. The C++ test gives its markets the
 * same choices.
 *
 * Transactions are recorded rather than completed (the markets' completeTransaction is replaced),
 * so only the market mechanism is compared here: which bid gets which offer, at which price, in
 * which order, and the queues left afterwards. Completing transactions is the agents' code,
 * checked in phase 4 and by the C++ market unit tests.
 *
 * Bidders and owners are real Households (the markets compare them by identity: nobody buys their
 * own house); their incomes and wealth play no part.
 *
 * Same CSV columns as ReferenceCsv (case,index,type,bits,value). Every case starts with
 * scenario=<name>;market=<sale|rental>;step=<n>, then:
 *
 *   op=offer;house=;quality=;owner=;price=;btl=   index 0 record id, 1 yield, 2 isBTLOffer
 *   op=bid;bidder=;price=;btl=;dp=                index 0 record id
 *   op=update;offer=;price=                       index 0 houses on market, 1 the offer's new yield
 *   op=remove;offer=                              index 0 houses on market
 *   op=clear;what=draw;kind=u                     index i: the i-th draw, a uniform (double)
 *   op=clear;what=draw;kind=int;n=                index i: the i-th draw, nextInt(n) (int)
 *   op=clear;what=sold;offer=;bid=                index k: the k-th transaction, at this price
 *   op=clear;what=bidups                          index b: transactions with b bid-ups
 *   op=clear;what=pq / what=py                    index k: id of the k-th offer left in the
 *                                                 price-quality / price-yield queue
 *
 * Owner -1 is no owner (as the construction sector, for the matching). Prices are raw double bits.
 *************************************************************************************************/
public final class MarketReferenceDump {

    private MarketReferenceDump() {}

    /** The markets' generator: a MersenneTwister that remembers what clearing drew from it. */
    static final class LoggingPrng extends MersenneTwister {
        private static final long serialVersionUID = 1L;
        final List<String[]> draws = new ArrayList<>();

        LoggingPrng(long seed) { super(seed); }

        @Override
        public double nextDouble() {
            double u = super.nextDouble();
            draws.add(new String[]{"u", ReferenceCsv.bitsHex(u)});
            return u;
        }

        @Override
        public int nextInt(int n) {
            int result = super.nextInt(n);
            draws.add(new String[]{"int", Integer.toString(n), Integer.toString(result)});
            return result;
        }
    }

    /** What both logged markets record instead of completing a transaction. */
    static final class Sold {
        final int offerId;
        final int bidId;
        final double price;

        Sold(HouseBidderRecord purchase, HouseOfferRecord sale) {
            offerId = sale.getId();
            bidId = purchase.getId();
            price = sale.getPrice();
        }
    }

    static final class LoggedSaleMarket extends HouseSaleMarket {
        final List<Sold> sold = new ArrayList<>();

        LoggedSaleMarket(MersenneTwister prng) { super(prng); }

        @Override
        public void completeTransaction(HouseBidderRecord purchase, HouseOfferRecord sale) {
            sold.add(new Sold(purchase, sale));
        }
    }

    static final class LoggedRentalMarket extends HouseRentalMarket {
        final List<Sold> sold = new ArrayList<>();

        LoggedRentalMarket(MersenneTwister prng) { super(prng); }

        @Override
        public void completeTransaction(HouseBidderRecord purchase, HouseOfferRecord sale) {
            sold.add(new Sold(purchase, sale));
        }
    }

    /** One month's plan for a scenario. */
    static final class Month {
        int nOffers;
        int nBids;
        int nUpdates;
        int nRemoves;
        /**
         * If set, one dominant offer (cheapest, best quality) and other offers that every bid can
         * afford (from the dominant price to 1.29 times it), so most bids pile onto one offer per round.
         */
        boolean crowded;
        /** If set with crowded, every offer and every bid is at the dominant offer's price. */
        boolean equalBids;
        /** Number of distinct price levels (few levels give many ties); 0 for the default grid. */
        int priceLevels;

        Month(int nOffers, int nBids, int nUpdates, int nRemoves) {
            this.nOffers = nOffers;
            this.nBids = nBids;
            this.nUpdates = nUpdates;
            this.nRemoves = nRemoves;
        }

        Month crowded(boolean equal) {
            crowded = true;
            equalBids = equal;
            return this;
        }

        Month levels(int n) {
            priceLevels = n;
            return this;
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: MarketReferenceDump <outputFile> <config.properties> <dataDir>");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());
        Model.config = DataReferenceDump.loadConfig(args[1], args[2]);
        // What creating Households and HouseOfferRecords reads from Model (as AgentReferenceDump)
        Model.prng = new MersenneTwister(1);
        Model.government = new Government();
        Model.centralBank = new CentralBank();
        Model.centralBank.init();
        Model.housingMarketStats = new AgentReferenceDump.StubHousingStats();
        Model.rentalMarketStats = new AgentReferenceDump.StubRentalStats(Model.housingMarketStats);
        Model.creditSupply = new CreditSupply(Model.config.TARGET_POPULATION,
                Model.config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS);
        AgentReferenceDump.freshBank();

        try (ReferenceCsv csv = new ReferenceCsv(out)) {
            for (boolean sale : new boolean[]{true, false}) {
                // Ordinary months: many owners and bidders, some bidding for their own houses
                run(csv, "basic", sale, 1, 30, new Month(60, 120, 10, 8), new Month(40, 150, 10, 5),
                        new Month(20, 60, 5, 5));
                // Few price levels and households: ties everywhere, broken by quality, yield and id
                run(csv, "ties", sale, 2, 8, new Month(50, 80, 6, 4).levels(3), new Month(30, 80, 6, 4).levels(2));
                // Over 100 and over 1,000 bids on one offer: bid-ups with a success probability below 1
                run(csv, "crowded", sale, 3, 200, new Month(30, 1200, 0, 0).crowded(false),
                        new Month(10, 150, 3, 2).crowded(false));
                // Every bid at the list price: after a bid-up, the highest bid wins at its own price
                run(csv, "equal", sale, 4, 200, new Month(30, 1200, 0, 0).crowded(true));
            }
        }
        System.out.println("Market reference dump written to " + out.toAbsolutePath());
    }

    static String b(double x) { return ReferenceCsv.bitsHex(x); }

    static void run(ReferenceCsv csv, String name, boolean sale, long seed, int nHouseholds, Month... months)
            throws Exception {
        Config config = Model.config;
        int nQualities = config.derivedParams.N_QUALITIES;
        double base = sale ? 200000.0 : 800.0;
        String prefix = "scenario=" + name + ";market=" + (sale ? "sale" : "rental") + ";step=";

        House.resetIdPoolForNewSimulation();
        HousingMarketRecord.resetIdPoolForNewSimulation();
        Random random = new Random(seed);
        List<Household> households = new ArrayList<>();
        for (int i = 0; i < nHouseholds; i++) households.add(new Household(Model.prng, 40.0));
        LoggingPrng prng = new LoggingPrng(1000 + seed);
        HousingMarket market = sale ? new LoggedSaleMarket(prng) : new LoggedRentalMarket(prng);
        List<Sold> sold = sale ? ((LoggedSaleMarket) market).sold : ((LoggedRentalMarket) market).sold;
        List<HouseOfferRecord> live = new ArrayList<>();
        int step = 0;

        for (int m = 0; m < months.length; m++) {
            Month month = months[m];
            Model.t = m;
            double starPrice = base * 0.5;
            for (int k = 0; k < month.nOffers; k++) {
                int quality;
                double price;
                if (month.crowded && k == 0) {
                    quality = nQualities - 1;
                    price = starPrice;
                } else if (month.crowded) {
                    // Every bid can afford the other offers too, so the crowd moves on round by round
                    quality = random.nextInt(nQualities);
                    price = month.equalBids ? starPrice : starPrice * (1.0 + 0.01 * random.nextInt(30));
                } else {
                    quality = random.nextInt(nQualities);
                    price = base * (1.0 + 0.05 * quality) * factor(random, month.priceLevels, 0.8, 9);
                }
                int owner = random.nextInt(nHouseholds + 1) - 1;
                boolean btl = random.nextBoolean();
                House house = new House(quality);
                if (owner >= 0) house.owner = households.get(owner);
                HouseOfferRecord offer = market.offer(house, price, btl);
                live.add(offer);
                String c = prefix + step++ + ";op=offer;house=" + house.id + ";quality=" + quality + ";owner=" + owner
                        + ";price=" + b(price) + ";btl=" + (btl ? 1 : 0);
                csv.writeInt(c, 0, offer.getId());
                csv.writeDouble(c, 1, offer.getYield());
                csv.writeInt(c, 2, offer.isBTLOffer() ? 1 : 0);
            }
            for (int k = 0; k < month.nBids; k++) {
                int bidder = random.nextInt(nHouseholds);
                double price;
                if (month.crowded) {
                    price = month.equalBids ? starPrice : starPrice * Math.pow(config.BIDUP, random.nextInt(6));
                } else {
                    price = base * (1.0 + 0.05 * random.nextInt(nQualities)) * factor(random, month.priceLevels, 0.7, 15);
                }
                boolean btl = sale && random.nextInt(3) == 0;
                double dp = Math.floor(random.nextDouble() * 50000.0);
                market.bid(households.get(bidder), price, btl, dp);
                List<HouseBidderRecord> bids = market.getBids();
                String c = prefix + step++ + ";op=bid;bidder=" + bidder + ";price=" + b(price) + ";btl=" + (btl ? 1 : 0)
                        + ";dp=" + b(dp);
                csv.writeInt(c, 0, bids.get(bids.size() - 1).getId());
            }
            for (int k = 0; k < month.nUpdates && !live.isEmpty(); k++) {
                HouseOfferRecord offer = live.get(random.nextInt(live.size()));
                double price = offer.getPrice() * (random.nextBoolean() ? 0.9 : 1.05);
                market.updateOffer(offer, price);
                String c = prefix + step++ + ";op=update;offer=" + offer.getId() + ";price=" + b(price);
                csv.writeInt(c, 0, market.getnHousesOnMarket());
                csv.writeDouble(c, 1, offer.getYield());
            }
            for (int k = 0; k < month.nRemoves && !live.isEmpty(); k++) {
                HouseOfferRecord offer = live.remove(random.nextInt(live.size()));
                market.removeOffer(offer);
                csv.writeInt(prefix + step++ + ";op=remove;offer=" + offer.getId(), 0, market.getnHousesOnMarket());
            }

            prng.draws.clear();
            sold.clear();
            market.clearMarket();
            String c = prefix + step++ + ";op=clear;what=";
            for (int i = 0; i < prng.draws.size(); i++) {
                String[] d = prng.draws.get(i);
                if (d[0].equals("u")) {
                    csv.writeRaw(c + "draw;kind=u", i, "double", d[1], Double.toString(
                            Double.longBitsToDouble(Long.parseUnsignedLong(d[1], 16))));
                } else {
                    csv.writeInt(c + "draw;kind=int;n=" + d[1], i, Integer.parseInt(d[2]));
                }
            }
            for (int k = 0; k < sold.size(); k++) {
                Sold s = sold.get(k);
                csv.writeDouble(c + "sold;offer=" + s.offerId + ";bid=" + s.bidId, k, s.price);
            }
            int[] bidUps = (int[]) field(HousingMarket.class, market, "nBidUpFrequency");
            for (int i = 0; i < bidUps.length; i++) csv.writeInt(c + "bidups", i, bidUps[i]);
            live.clear();
            int k = 0;
            for (HousingMarketRecord record : market.getOffersPQ()) {
                live.add((HouseOfferRecord) record);
                csv.writeInt(c + "pq", k++, record.getId());
            }
            if (sale) {
                @SuppressWarnings("unchecked")
                PriorityQueue2D<HousingMarketRecord> py =
                        (PriorityQueue2D<HousingMarketRecord>) field(HouseSaleMarket.class, market, "offersPY");
                k = 0;
                for (HousingMarketRecord record : py) csv.writeInt(c + "py", k++, record.getId());
            }
        }
    }

    /** A price factor: from lo in steps of 0.05 (n steps), or one of `levels` levels if levels > 0. */
    static double factor(Random random, int levels, double lo, int n) {
        if (levels > 0) return 0.8 + 0.2 * random.nextInt(levels);
        return lo + 0.05 * random.nextInt(n);
    }

    static Object field(Class<?> type, Object target, String name) throws ReflectiveOperationException {
        Field field = type.getDeclaredField(name);
        field.setAccessible(true);
        return field.get(target);
    }
}
