package reference;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Random;

/**************************************************************************************************
 * Writes java.util.Formatter's output (Locale.ROOT, as the collectors write their files) for the
 * floating-point conversions the output files use, on a spread of numbers, so the C++ formatter
 * can be checked string for string.
 *
 * Usage: FormatReferenceDump <outputFile>
 *
 * The numbers: special values (zeros, infinities, NaN, extremes, subnormals); decimals that are
 * exactly half-way at the printed precision (1.005, 2.675, ..., where the double is just below or
 * above the half); numbers that round up to a new digit (9.995, 99.9995, ...); and pseudo-random
 * numbers over many magnitudes and with few decimals.
 *
 * Same CSV columns as ReferenceCsv; each row is case spec=<conversion>;x=<bits of the number>,
 * type string, with Java's output in both the bits and the value column.
 *************************************************************************************************/
public final class FormatReferenceDump {

    static final String[] SPECS = {"%.2f", "%.4f", "%.6f", "%.4e"};

    private FormatReferenceDump() {}

    public static void main(String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("Usage: FormatReferenceDump <outputFile>");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());

        List<Double> numbers = new ArrayList<>();
        double[] special = {0.0, -0.0, Double.NaN, Double.POSITIVE_INFINITY, Double.NEGATIVE_INFINITY,
                Double.MAX_VALUE, -Double.MAX_VALUE, Double.MIN_VALUE, Double.MIN_NORMAL, 1e-310, 1e-300,
                1e15, 1e16, 1e17, 1.2345678901234567e17, 9.999999999999999e22, 1e23, 1e300, 0.5, -0.5, 1.5, 2.5,
                0.05, 0.005, 0.0005, 0.00005, 0.000005, 0.0000005, 4.35, 0.045, 1.45, 0.3, 2.5e-7, -0.001,
                -0.004, -0.005, -0.006, 123456.785, 2147483647.0, -2147483648.0};
        for (double x : special) numbers.add(x);
        // Decimals half-way at 2, 4 and 6 decimals, and in the 5th significant digit (for %.4e)
        String[] halves = {"1.005", "2.675", "1.115", "0.125", "0.375", "9.995", "99.995", "999999.995", "0.015",
                "1.00005", "2.00015", "0.12345", "9.99995", "99.99995", "1.0000005", "0.1234565", "9.9999995",
                "1.23455", "1.23465", "9.99995e5", "1.00005e-5", "3.14155e10", "2.71825e-10", "9.99995e99"};
        for (String h : halves) {
            numbers.add(Double.parseDouble(h));
            numbers.add(-Double.parseDouble(h));
        }
        Random random = new Random(20261219L);
        for (int i = 0; i < 5000; i++) {
            // Any magnitude from 1e-8 to 1e12, either sign
            double x = Math.pow(10.0, -8.0 + 20.0 * random.nextDouble()) * (random.nextBoolean() ? 1 : -1);
            numbers.add(x);
        }
        for (int i = 0; i < 1250; i++) {
            // Few decimals: many are half-way at the printed precision
            numbers.add(random.nextInt(10_000_000) / 1000.0);
            numbers.add(random.nextInt(10_000_000) / 100000.0);
            numbers.add(random.nextInt(10_000_000) / 10000000.0);
            numbers.add((random.nextInt(2_000_000) - 1_000_000) * 5 / 1000.0);
        }

        try (ReferenceCsv csv = new ReferenceCsv(out)) {
            for (String spec : SPECS) {
                for (double x : numbers) {
                    String text = String.format(Locale.ROOT, spec, x);
                    csv.writeRaw("spec=" + spec + ";x=" + ReferenceCsv.bitsHex(x), 0, "string", text, text);
                }
            }
        }
        System.out.println("Format reference dump written to " + out.toAbsolutePath());
    }
}
