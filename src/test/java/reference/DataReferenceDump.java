package reference;

import housing.Config;
import housing.Model;

import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;

import utilities.BinnedDataDouble;

/**************************************************************************************************
 * Loads the input data of one config version through the Java model's data package and writes
 * what it computes, so the C++ data loaders can be checked value for value.
 *
 * Usage: DataReferenceDump <outputFile> <config.properties> <dataDir>
 *
 * The config's "src/main/resources/..." file paths are pointed at <dataDir>, as run-java.sh does.
 * The data classes read Model.config in static initialisers, so each JVM can load only one
 * config: run this program once per version.
 *
 * Same CSV columns as ReferenceCsv (case,index,type,bits,value). Cases:
 *
 *   fn=demographics.*      monthly age distribution (minimum, width, every bin) and the expected
 *                          number of households per monthly age band
 *   fn=income;age=;p=      EmploymentIncome.getAnnualGrossEmploymentIncome on a grid of ages
 *                          (below, inside and above the data) and income percentiles
 *   fn=wealth;income=;p=   Wealth.getDesiredBankBalance on a grid of incomes and propensities
 *   fn=tax.* / fn=ni.*     Government bands and rates
 *   fn=referencePrice      HouseSaleMarket reference sale and rental price per quality band
 *
 * The bits of every input are in the case, so the C++ test replays exactly the same arguments.
 *************************************************************************************************/
public final class DataReferenceDump {

    /** Income percentiles / propensities to save probed for every age or income. */
    static final double[] PERCENTILES = {0.0, 1e-6, 0.001, 0.01, 0.025, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6,
            0.7, 0.8, 0.9, 0.95, 0.975, 0.99, 0.999, 0.999999};

    private DataReferenceDump() {}

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: DataReferenceDump <outputFile> <config.properties> <dataDir>");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());
        Model.config = loadConfig(args[1], args[2]);

        try (ReferenceCsv csv = new ReferenceCsv(out)) {
            dumpDemographics(csv);
            dumpIncome(csv);
            dumpWealth(csv);
            dumpGovernment(csv);
            dumpReferencePrices(csv);
        }
        System.out.println("Data reference dump written to " + out.toAbsolutePath());
    }

    /** Config with every "src/main/resources/" path pointed at dataDir. */
    public static Config loadConfig(String configFile, String dataDir) throws IllegalAccessException {
        Config config = new Config(configFile);
        for (Field field : Config.class.getDeclaredFields()) {
            if (field.getType() != String.class || Modifier.isStatic(field.getModifiers())) continue;
            field.setAccessible(true);
            String value = (String) field.get(config);
            if (value != null && value.startsWith("src/main/resources/")) {
                field.set(config, dataDir + "/" + value.substring("src/main/resources/".length()));
            }
        }
        return config;
    }

    static Object staticField(Class<?> type, String name) throws ReflectiveOperationException {
        Field field = type.getDeclaredField(name);
        field.setAccessible(true);
        return field.get(null);
    }

    static String bits(double x) { return ReferenceCsv.bitsHex(x); }

    //----- data.Demographics -----//

    static void dumpDemographics(ReferenceCsv csv) throws Exception {
        BinnedDataDouble monthly = (BinnedDataDouble) staticField(data.Demographics.class, "monthlyAgeDistribution");
        csv.writeDouble("fn=demographics.minimum", 0, data.Demographics.getMonthlyAgeDistributionMinimum());
        csv.writeDouble("fn=demographics.binWidth", 0, data.Demographics.getMonthlyAgeDistributionBinWidth());
        csv.writeInt("fn=demographics.size", 0, data.Demographics.getMonthlyAgeDistributionSize());
        for (int i = 0; i < monthly.size(); i++) {
            csv.writeDouble("fn=demographics.monthlyDensity", i, monthly.get(i));
        }
        // One more than the number of bins: the last band is zero by definition
        for (int i = 0; i <= monthly.size(); i++) {
            csv.writeInt("fn=demographics.expectedHouseholds", i, data.Demographics.getExpectedHouseholdsForAgeBand(i));
        }
    }

    //----- data.EmploymentIncome -----//

    static void dumpIncome(ReferenceCsv csv) throws Exception {
        int row = 0;
        // Ages 10 to 110 in quarter years: every integer age bin edge, and below/above the data
        for (int k = 40; k <= 440; k++) {
            double age = k / 4.0;
            for (double p : PERCENTILES) {
                csv.writeDouble("fn=income;age=" + bits(age) + ";p=" + bits(p), row++,
                        data.EmploymentIncome.getAnnualGrossEmploymentIncome(age, p));
            }
        }
    }

    //----- data.Wealth -----//

    static void dumpWealth(ReferenceCsv csv) throws Exception {
        int row = 0;
        // Log incomes 6 to 14 in steps of 0.01: below, through and above the data
        for (int k = 600; k <= 1400; k++) {
            double income = Math.exp(k / 100.0);
            for (double p : PERCENTILES) {
                String c = "fn=wealth;income=" + bits(income) + ";p=" + bits(p);
                try {
                    csv.writeDouble(c, row++, data.Wealth.getDesiredBankBalance(income, p));
                } catch (IndexOutOfBoundsException e) {
                    // BinnedData.getBinAt: a log income exactly at the upper bound indexes one past the end
                    csv.writeRaw(c, row - 1, "throws", "IndexOutOfBoundsException", "-");
                }
            }
        }
    }

    //----- data.Government -----//

    static void dumpGovernment(ReferenceCsv csv) throws Exception {
        write(csv, "fn=tax.band", data.Government.tax.bands);
        write(csv, "fn=tax.rate", data.Government.tax.rates);
        write(csv, "fn=ni.band", data.Government.nationalInsurance.bands);
        write(csv, "fn=ni.rate", data.Government.nationalInsurance.rates);
    }

    static void write(ReferenceCsv csv, String c, Double[] values) throws Exception {
        csv.writeInt(c + ".size", 0, values.length);
        for (int i = 0; i < values.length; i++) csv.writeDouble(c, i, values[i]);
    }

    //----- data.HouseSaleMarket -----//

    static void dumpReferencePrices(ReferenceCsv csv) throws Exception {
        double[] sale = data.HouseSaleMarket.getReferencePricePerQuality();
        double[] rent = data.HouseSaleMarket.getReferenceRentalPricePerQuality();
        csv.writeInt("fn=referencePrice.size", 0, sale.length);
        for (int q = 0; q < sale.length; q++) csv.writeDouble("fn=referencePrice.sale", q, sale[q]);
        for (int q = 0; q < rent.length; q++) csv.writeDouble("fn=referencePrice.rent", q, rent[q]);
    }
}
