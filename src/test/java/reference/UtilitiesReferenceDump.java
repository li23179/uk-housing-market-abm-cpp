package reference;

import org.apache.commons.math3.random.MersenneTwister;
import utilities.BinnedDataDouble;
import utilities.Pdf;
import utilities.PriorityQueue2D;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;

/**************************************************************************************************
 * Writes reference values from the utilities package (BinnedDataDouble, Pdf, PriorityQueue2D) so
 * the C++ port can be checked against them. Same CSV columns as ReferenceCsv:
 * case,index,type,bits,value.
 *
 * Usage: UtilitiesReferenceDump <outputDir> [--steps N] [--binned path/to/file.csv ...]
 *
 *   binned_data.csv       for every --binned file: support, widths, explicit edges, getBinAt on
 *                         probes, and Pdf (built from the same data) density and inverse CDF
 *   priority_queue_2d.csv a random sequence of add / sortPriorities / peek / remove /
 *                         iterate-and-remove operations; each row's case holds the operation's
 *                         inputs, so the C++ test replays it without needing Java's random numbers
 *************************************************************************************************/
public final class UtilitiesReferenceDump {

    static final int[] QUEUE_SEEDS = {1, 2, 3, 4, 5};
    static final int PROBE_SEED = 777;
    static final int N_PROBES = 500;
    static final int ICDF_GRID = 1_024;

    private UtilitiesReferenceDump() {}

    public static void main(String[] args) throws IOException {
        if (args.length < 1) {
            System.err.println("Usage: UtilitiesReferenceDump <outputDir> [--steps N] [--binned file ...]");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        int steps = 20_000;
        List<String> binned = new ArrayList<>();
        for (int i = 1; i < args.length; i++) {
            switch (args[i]) {
                case "--steps": steps = Integer.parseInt(args[++i]); break;
                case "--binned": binned.add(args[++i]); break;
                default: throw new IllegalArgumentException("Unknown argument: " + args[i]);
            }
        }
        Files.createDirectories(out);
        dumpBinned(out.resolve("binned_data.csv"), binned);
        dumpPriorityQueue(out.resolve("priority_queue_2d.csv"), steps);
        System.out.println("Utilities reference dump written to " + out.toAbsolutePath());
    }

    //----- BinnedDataDouble and Pdf -----//

    static void dumpBinned(Path file, List<String> files) throws IOException {
        try (ReferenceCsv csv = new ReferenceCsv(file)) {
            for (String name : files) {
                BinnedDataDouble data = new BinnedDataDouble(name);
                String c = "file=" + name + ";fn=";
                csv.writeDouble(c + "lower", 0, data.getSupportLowerBound());
                csv.writeDouble(c + "upper", 0, data.getSupportUpperBound());
                csv.writeDouble(c + "width", 0, data.getBinWidth());
                csv.writeInt(c + "size", 0, data.size());
                for (int i = 0; i < data.size(); i++) {
                    csv.writeDouble(c + "value", i, data.get(i));
                    csv.writeDouble(c + "binLowerEdge", i, data.getBinLowerEdge(i));
                    csv.writeDouble(c + "binUpperEdge", i, data.getBinUpperEdge(i));
                    csv.writeDouble(c + "binCenter", i, data.getBinCenter(i));
                }

                // Probes cover below, inside and above the support, plus every edge exactly
                List<Double> probes = new ArrayList<>();
                double lo = data.getSupportLowerBound();
                double hi = data.getSupportUpperBound();
                double span = hi - lo;
                for (int i = 0; i <= data.size(); i++) probes.add(lo + i * data.getBinWidth());
                for (int i = 0; i < data.size(); i++) probes.add(data.getBinUpperEdge(i));
                MersenneTwister r = new MersenneTwister(PROBE_SEED);
                for (int i = 0; i < N_PROBES; i++) probes.add(lo - 0.1 * span + 1.2 * span * r.nextDouble());
                for (int i = 0; i < probes.size(); i++) {
                    double x = probes.get(i);
                    String probe = c + "getBinAt;xbits=" + ReferenceCsv.bitsHex(x);
                    try {
                        csv.writeDouble(probe, i, data.getBinAt(x));
                    } catch (IndexOutOfBoundsException e) {
                        // BinnedData.getBinAt tests val > upper, so val == upper indexes one past the end
                        csv.writeRaw(probe, i, "throws", "IndexOutOfBoundsException", "-");
                    }
                }

                Pdf pdf = new Pdf(data);
                String p = "file=" + name + ";pdf=";
                csv.writeDouble(p + "start", 0, pdf.getSupportLowerBound());
                csv.writeDouble(p + "end", 0, pdf.getSupportUpperBound());
                for (int i = 0; i < probes.size(); i++) {
                    double x = probes.get(i);
                    csv.writeDouble(p + "density;xbits=" + ReferenceCsv.bitsHex(x), i, pdf.density(x));
                }
                for (int i = 0; i < ICDF_GRID; i++) {
                    double q = (double) i / ICDF_GRID;
                    csv.writeDouble(p + "icdf;pbits=" + ReferenceCsv.bitsHex(q), i, pdf.inverseCumulativeProbability(q));
                }
                for (int i = 0; i < N_PROBES; i++) {
                    double q = r.nextDouble();
                    csv.writeDouble(p + "icdf;pbits=" + ReferenceCsv.bitsHex(q), ICDF_GRID + i,
                            pdf.inverseCumulativeProbability(q));
                }
            }
        }
    }

    //----- PriorityQueue2D -----//

    /** Stand-in for HousingMarketRecord with exactly the PYComparator logic (price X, yield Y, id tie-break). */
    static final class Rec {
        final int id;
        final double price;
        final double yield;

        Rec(int id, double price, double yield) {
            this.id = id;
            this.price = price;
            this.yield = yield;
        }
    }

    static final class RecComparator implements PriorityQueue2D.XYComparator<Rec> {
        @Override
        public int XYCompare(Rec arg0, Rec arg1) {
            double diff = arg0.price - arg1.price;
            if (diff == 0.0) {
                diff = arg1.yield - arg0.yield;
                if (diff == 0.0) {
                    diff = arg0.id - arg1.id;
                }
            }
            return (int) Math.signum(diff);
        }

        @Override
        public int XCompare(Rec arg0, Rec arg1) { return (int) Math.signum(arg0.price - arg1.price); }

        @Override
        public int YCompare(Rec arg0, Rec arg1) { return (int) Math.signum(arg0.yield - arg1.yield); }
    }

    /**
     * The id written for add is the new element's id (ids count up from 0 per seed); remove and
     * iterateRemove write the id of the element removed, so a replay knows which one it is.
     *
     * Operation mix per step (r.nextInt(20)): 0-7 add, 8-9 sortPriorities, 10-14 peek, 15-17 remove a
     * random live element, 18 iterate (removing each element with probability 1/4 through the
     * iterator), 19 clear when more than 200 elements are live. Prices and yields are drawn from small
     * sets so ties in X, in Y and in both are frequent.
     */
    static void dumpPriorityQueue(Path file, int steps) throws IOException {
        try (ReferenceCsv csv = new ReferenceCsv(file)) {
            for (int seed : QUEUE_SEEDS) {
                MersenneTwister r = new MersenneTwister(seed);
                PriorityQueue2D<Rec> queue = new PriorityQueue2D<>(new RecComparator());
                List<Rec> live = new ArrayList<>();
                int nextId = 0;
                int row = 0;
                String c = "seed=" + seed + ";op=";
                for (int step = 0; step < steps; step++) {
                    int op = r.nextInt(20);
                    if (op < 8) {
                        Rec e = new Rec(nextId++, 1000.0 * r.nextInt(25), r.nextInt(12) / 100.0);
                        queue.add(e);
                        live.add(e);
                        csv.writeInt(c + "add;price=" + ReferenceCsv.bitsHex(e.price) + ";yield="
                                + ReferenceCsv.bitsHex(e.yield), row++, e.id);
                    } else if (op < 10) {
                        queue.sortPriorities();
                        csv.writeInt(c + "sort", row++, queue.size());
                    } else if (op < 15) {
                        Rec boundary = new Rec(-1, 1000.0 * r.nextInt(27) - 500.0, 0.0);
                        Rec found = queue.peek(boundary);
                        csv.writeInt(c + "peek;boundary=" + ReferenceCsv.bitsHex(boundary.price), row++,
                                found == null ? -1 : found.id);
                    } else if (op < 18) {
                        if (live.isEmpty()) {
                            csv.writeInt(c + "remove", row++, -1);
                        } else {
                            Rec e = live.remove(r.nextInt(live.size()));
                            queue.remove(e);
                            csv.writeInt(c + "remove", row++, e.id);
                        }
                    } else if (op < 19) {
                        Iterator<Rec> it = queue.iterator();
                        while (it.hasNext()) {
                            Rec e = it.next();
                            boolean drop = r.nextInt(4) == 0;
                            csv.writeInt(c + (drop ? "iterateRemove" : "iterate"), row++, e.id);
                            if (drop) {
                                it.remove();
                                live.remove(e);
                            }
                        }
                        csv.writeInt(c + "iterateEnd", row++, queue.size());
                    } else if (live.size() > 200) {
                        queue.clear();
                        live.clear();
                        csv.writeInt(c + "clear", row++, 0);
                    }
                }
            }
        }
    }
}
