package reference;

import org.apache.commons.math3.distribution.GeometricDistribution;
import org.apache.commons.math3.distribution.LogNormalDistribution;
import org.apache.commons.math3.random.MersenneTwister;
import org.apache.commons.math3.util.FastMath;

import java.io.BufferedWriter;
import java.io.IOException;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Properties;
import java.util.Set;
import java.util.function.DoubleBinaryOperator;
import java.util.function.DoubleUnaryOperator;

/**************************************************************************************************
 * Writes reference sequences from the exact random-number and math code the model uses
 * (commons-math3 MersenneTwister, its distributions, FastMath and java.lang.Math), so that a
 * re-implementation (the C++ port) can be checked against them bit for bit.
 *
 * Usage: RngReferenceDump <outputDir> [--count N] [--config path/to/config.properties ...]
 *
 * Every file has the same columns: case,index,type,bits,value
 *   case   parameters of the stream, e.g. "seed=3;n=7"
 *   index  position in the stream (0-based)
 *   type   "double", "int" or "long"
 *   bits   exact value: 16 hex digits of Double.doubleToRawLongBits for doubles, 8 hex digits
 *          (two's complement) for ints, 16 hex digits for longs. Compare on this column.
 *   value  human-readable value (Double.toString / Integer.toString), for debugging only
 *
 * Distribution parameters are read from the given config files (DOWNPAYMENT_*, HOUSE_PRICES_*,
 * RENTAL_PRICES_*), so the dump covers the exact values the model samples with.
 *************************************************************************************************/
public final class RngReferenceDump {

    /** Canonical validation seeds 1..8 plus edge cases (0, negatives, extremes, MT19937 reference seed 5489). */
    static final int[] SEEDS = {1, 2, 3, 4, 5, 6, 7, 8, 0, -1, 42, 5489, Integer.MAX_VALUE, Integer.MIN_VALUE};
    static final int[] BOUNDS = {1, 2, 3, 7, 10, 16, 100, 1000, 1 << 30, (1 << 30) + 1, Integer.MAX_VALUE};
    static final double[] GEOMETRIC_P = {0.01, 0.05, 0.1, 0.25, 0.5, 0.75, 0.9, 0.99, 1.0};
    static final int MATH_SEED = 20240101;

    private RngReferenceDump() {}

    public static void main(String[] args) throws IOException {
        if (args.length < 1) {
            System.err.println("Usage: RngReferenceDump <outputDir> [--count N] [--config file ...]");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        int count = 10_000;
        List<Path> configs = new ArrayList<>();
        for (int i = 1; i < args.length; i++) {
            switch (args[i]) {
                case "--count": count = Integer.parseInt(args[++i]); break;
                case "--config": configs.add(Paths.get(args[++i])); break;
                default: throw new IllegalArgumentException("Unknown argument: " + args[i]);
            }
        }
        Files.createDirectories(out);
        dumpAll(out, count, readLogNormalParams(configs));
        System.out.println("RNG reference dump written to " + out.toAbsolutePath() + " (count=" + count + ")");
    }

    static void dumpAll(Path out, int count, Set<String> logNormalParams) throws IOException {
        dumpRawInts(out.resolve("mt_next_int.csv"), count);
        dumpDoubles(out.resolve("mt_next_double.csv"), count);
        dumpGaussians(out.resolve("mt_next_gaussian.csv"), count);
        dumpBoundedInts(out.resolve("mt_next_int_bounded.csv"), count);
        dumpMixed(out.resolve("mt_mixed_sequence.csv"), count);
        dumpReseed(out.resolve("mt_reseed.csv"));
        dumpLogNormal(out.resolve("lognormal_sample.csv"), out.resolve("lognormal_inverse_cdf.csv"),
                count, logNormalParams);
        dumpGeometric(out.resolve("geometric_sample.csv"), count);
        dumpMath(out.resolve("math_functions.csv"), count);
    }

    //----- MersenneTwister streams -----//

    static void dumpRawInts(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                MersenneTwister rng = new MersenneTwister(seed);
                for (int i = 0; i < count; i++) csv.writeInt("seed=" + seed, i, rng.nextInt());
            }
        }
    }

    static void dumpDoubles(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                MersenneTwister rng = new MersenneTwister(seed);
                for (int i = 0; i < count; i++) csv.writeDouble("seed=" + seed, i, rng.nextDouble());
            }
        }
    }

    /** Odd count on purpose: ends with a cached second Box-Muller value still pending. */
    static void dumpGaussians(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                MersenneTwister rng = new MersenneTwister(seed);
                for (int i = 0; i < (count | 1); i++) csv.writeDouble("seed=" + seed, i, rng.nextGaussian());
            }
        }
    }

    static void dumpBoundedInts(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                for (int n : BOUNDS) {
                    MersenneTwister rng = new MersenneTwister(seed);
                    for (int i = 0; i < count; i++) csv.writeInt("seed=" + seed + ";n=" + n, i, rng.nextInt(n));
                }
            }
        }
    }

    /**
     * Interleaves calls the way the model does, so the Box-Muller cache is exercised across
     * nextDouble/nextInt calls. Op cycle (index % 7): G D I(7) G G I(16) D. The case records the op.
     */
    static void dumpMixed(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                MersenneTwister rng = new MersenneTwister(seed);
                for (int i = 0; i < count; i++) {
                    String c = "seed=" + seed + ";op=";
                    switch (i % 7) {
                        case 0: case 3: case 4: csv.writeDouble(c + "gaussian", i, rng.nextGaussian()); break;
                        case 1: case 6: csv.writeDouble(c + "double", i, rng.nextDouble()); break;
                        case 2: csv.writeInt(c + "int7", i, rng.nextInt(7)); break;
                        default: csv.writeInt(c + "int16", i, rng.nextInt(16)); break;
                    }
                }
            }
        }
    }

    /**
     * Model.main re-seeds one generator per simulation with setSeed(int). This checks that setSeed
     * clears the pending Gaussian: one Gaussian is drawn (leaving its pair cached), then the
     * generator is re-seeded and the next values must equal a fresh generator's.
     */
    static void dumpReseed(Path file) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : SEEDS) {
                MersenneTwister rng = new MersenneTwister(12345);
                rng.nextGaussian();
                rng.setSeed(seed);
                for (int i = 0; i < 16; i++) csv.writeDouble("prior=12345;reseed=" + seed, i, rng.nextGaussian());
            }
        }
    }

    //----- Distributions -----//

    static void dumpLogNormal(Path sampleFile, Path icdfFile, int count, Set<String> params) throws IOException {
        try (Csv samples = new Csv(sampleFile); Csv icdf = new Csv(icdfFile)) {
            for (String p : params) {
                String[] parts = p.split(",");
                double scale = Double.parseDouble(parts[0]);
                double shape = Double.parseDouble(parts[1]);
                String c = "scale=" + parts[0] + ";shape=" + parts[1];
                for (int seed : new int[]{1, 2, 3}) {
                    LogNormalDistribution dist = new LogNormalDistribution(new MersenneTwister(seed), scale, shape);
                    for (int i = 0; i < count; i++) samples.writeDouble(c + ";seed=" + seed, i, dist.sample());
                }
                // Inverse CDF is what data.HouseSaleMarket uses for reference prices per quality band:
                // p = (q + 0.5) / N. Grid of N = 1000 covers that form; random p covers the rest.
                LogNormalDistribution dist = new LogNormalDistribution(new MersenneTwister(1), scale, shape);
                for (int q = 0; q < 1000; q++) icdf.writeDouble(c + ";p=grid1000", q, dist.inverseCumulativeProbability((q + 0.5) / 1000));
                MersenneTwister pRng = new MersenneTwister(MATH_SEED);
                for (int i = 0; i < 1000; i++) {
                    double prob = pRng.nextDouble();
                    icdf.writeDouble(c + ";p=random;pbits=" + bitsHex(prob), i, dist.inverseCumulativeProbability(prob));
                }
            }
        }
    }

    static void dumpGeometric(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            for (int seed : new int[]{1, 2, 3}) {
                for (double p : GEOMETRIC_P) {
                    GeometricDistribution dist = new GeometricDistribution(new MersenneTwister(seed), p);
                    for (int i = 0; i < count; i++) csv.writeInt("seed=" + seed + ";p=" + p, i, dist.sample());
                }
            }
        }
    }

    //----- Math functions -----//

    /** Inputs are recorded exactly in the case column (xbits/ybits) so the C++ side feeds identical arguments. */
    static void dumpMath(Path file, int count) throws IOException {
        try (Csv csv = new Csv(file)) {
            MersenneTwister in = new MersenneTwister(MATH_SEED);
            int n = Math.min(count, 5_000);

            List<Double> expIn = edges(0.0, -0.0, 1.0, -1.0, 1e-300, -1e-300, 709.78, -745.13, 0.5, -0.5);
            List<Double> logIn = edges(1.0, 2.0, 0.5, 1e-300, 1e300, Double.MIN_VALUE, 10.0, 0.1);
            List<Double> trigIn = edges(0.0, Math.PI, 2 * Math.PI, Math.PI / 2, 1e-10, 100.0);
            List<Double> log1pIn = edges(0.0, -0.5, 1e-15, -1e-15, 1.0, -0.999999);
            List<Double> roundIn = edges(0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 0.49999999999999994, -0.49999999999999994,
                    4503599627370497.0, -4503599627370497.0, 1e19, -1e19);
            for (int i = 0; i < n; i++) {
                expIn.add(-50 + 100 * in.nextDouble());
                logIn.add(Math.pow(10, -300 + 600 * in.nextDouble()));
                trigIn.add(2 * Math.PI * in.nextDouble());
                log1pIn.add(-1 + 2 * in.nextDouble() + 1e-12);
                roundIn.add(-1e6 + 2e6 * in.nextDouble());
            }

            unary(csv, "Math.exp", expIn, Math::exp);
            unary(csv, "FastMath.exp", expIn, FastMath::exp);
            unary(csv, "Math.log", logIn, Math::log);
            unary(csv, "FastMath.log", logIn, FastMath::log);
            unary(csv, "Math.log10", logIn, Math::log10);
            unary(csv, "Math.sqrt", logIn, Math::sqrt);
            unary(csv, "FastMath.sqrt", logIn, FastMath::sqrt);
            unary(csv, "FastMath.sin", trigIn, FastMath::sin);
            unary(csv, "FastMath.cos", trigIn, FastMath::cos);
            unary(csv, "FastMath.log1p", log1pIn, FastMath::log1p);
            for (int i = 0; i < roundIn.size(); i++) {
                double x = roundIn.get(i);
                csv.writeLong("fn=Math.round;xbits=" + bitsHex(x), i, Math.round(x));
            }

            List<double[]> powIn = new ArrayList<>();
            for (double[] e : new double[][]{{2, 10}, {10, -3}, {0.5, 0.5}, {1.0000001, 1e7}, {0.95, 12}, {0, 0}, {1e-3, 1.5}}) {
                powIn.add(e);
            }
            for (int i = 0; i < n; i++) {
                double base = 1e6 * in.nextDouble();
                double exponent = (i % 3 == 0) ? (double) (in.nextInt(41) - 20) : -10 + 20 * in.nextDouble();
                powIn.add(new double[]{base, exponent});
            }
            binary(csv, "Math.pow", powIn, Math::pow);
            binary(csv, "FastMath.pow", powIn, FastMath::pow);
        }
    }

    private static List<Double> edges(double... values) {
        List<Double> list = new ArrayList<>();
        for (double v : values) list.add(v);
        return list;
    }

    private static void unary(Csv csv, String fn, List<Double> inputs, DoubleUnaryOperator f) throws IOException {
        for (int i = 0; i < inputs.size(); i++) {
            double x = inputs.get(i);
            csv.writeDouble("fn=" + fn + ";xbits=" + bitsHex(x), i, f.applyAsDouble(x));
        }
    }

    private static void binary(Csv csv, String fn, List<double[]> inputs, DoubleBinaryOperator f) throws IOException {
        for (int i = 0; i < inputs.size(); i++) {
            double x = inputs.get(i)[0];
            double y = inputs.get(i)[1];
            csv.writeDouble("fn=" + fn + ";xbits=" + bitsHex(x) + ";ybits=" + bitsHex(y), i, f.applyAsDouble(x, y));
        }
    }

    //----- Config parameters -----//

    static Set<String> readLogNormalParams(List<Path> configs) throws IOException {
        Set<String> params = new LinkedHashSet<>();
        params.add("0.0,1.0"); // standard log-normal, always included
        String[][] keys = {
                {"DOWNPAYMENT_FTB_SCALE", "DOWNPAYMENT_FTB_SHAPE"},
                {"DOWNPAYMENT_OO_SCALE", "DOWNPAYMENT_OO_SHAPE"},
                {"DOWNPAYMENT_BTL_SCALE", "DOWNPAYMENT_BTL_SHAPE"},
                {"HOUSE_PRICES_SCALE", "HOUSE_PRICES_SHAPE"},
                {"RENTAL_PRICES_SCALE", "RENTAL_PRICES_SHAPE"},
        };
        for (Path config : configs) {
            Properties prop = new Properties();
            try (Reader reader = Files.newBufferedReader(config, StandardCharsets.UTF_8)) {
                prop.load(reader);
            }
            for (String[] pair : keys) {
                String scale = prop.getProperty(pair[0]);
                String shape = prop.getProperty(pair[1]);
                if (scale != null && shape != null) params.add(scale.trim() + "," + shape.trim());
            }
        }
        return params;
    }

    //----- Output -----//

    static String bitsHex(double d) {
        return String.format(Locale.ROOT, "%016x", Double.doubleToRawLongBits(d));
    }

    static final class Csv implements AutoCloseable {
        private final BufferedWriter writer;

        Csv(Path file) throws IOException {
            writer = Files.newBufferedWriter(file, StandardCharsets.UTF_8);
            writer.write("case,index,type,bits,value\n");
        }

        void writeDouble(String c, int i, double v) throws IOException {
            writer.write(c + "," + i + ",double," + bitsHex(v) + "," + v + "\n");
        }

        void writeInt(String c, int i, int v) throws IOException {
            writer.write(c + "," + i + ",int," + String.format(Locale.ROOT, "%08x", v) + "," + v + "\n");
        }

        void writeLong(String c, int i, long v) throws IOException {
            writer.write(c + "," + i + ",long," + String.format(Locale.ROOT, "%016x", v) + "," + v + "\n");
        }

        @Override
        public void close() throws IOException {
            writer.close();
        }
    }
}
