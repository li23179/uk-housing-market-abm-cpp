package reference;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

/** Checks that the reference dump tools used by the C++ tests run and write well-formed files. */
class ReferenceDumpTest {

    private static final String CONFIG = "input-data-versions/v4.26/config.properties";
    private static final String BINNED = "input-data-versions/v4.26/InitialSaleMarkUpDist.csv";

    @TempDir
    Path tempDir;

    @Test
    void utilitiesDumpWritesBothFiles() throws Exception {
        UtilitiesReferenceDump.main(new String[]{tempDir.toString(), "--steps", "200", "--binned", BINNED});
        for (String name : List.of("binned_data.csv", "priority_queue_2d.csv")) {
            List<String> lines = Files.readAllLines(tempDir.resolve(name));
            assertEquals(ReferenceCsv.HEADER, lines.get(0), name);
            assertTrue(lines.size() > 10, name + " has rows");
        }
    }

    @Test
    void configDumpWritesEveryField() throws Exception {
        Path out = tempDir.resolve("config_values.csv");
        ConfigReferenceDump.main(new String[]{out.toString(), CONFIG});
        List<String> lines = Files.readAllLines(out);
        assertEquals(ReferenceCsv.HEADER, lines.get(0));
        assertTrue(lines.stream().anyMatch(l -> l.startsWith("config=" + CONFIG + ";field=derived.N_QUALITIES,")));
    }

    @Test
    void dataDumpWritesEverySection() throws Exception {
        Path out = tempDir.resolve("v4.26.csv");
        DataReferenceDump.main(new String[]{out.toString(), CONFIG, "input-data-versions/v4.26"});
        List<String> lines = Files.readAllLines(out);
        assertEquals(ReferenceCsv.HEADER, lines.get(0));
        for (String section : List.of("fn=demographics.monthlyDensity,", "fn=income;", "fn=wealth;", "fn=tax.band,",
                "fn=ni.rate,", "fn=referencePrice.rent,")) {
            assertTrue(lines.stream().anyMatch(l -> l.startsWith(section)), section);
        }
    }

    @Test
    void agentDumpWritesEverySection() throws Exception {
        // HouseholdBehaviour copies Model's objects into static fields when the class is first
        // used, and other tests in this JVM may have used it already: run the dump in its own JVM
        Path out = tempDir.resolve("agents-v4.26.csv");
        Path java = Paths.get(System.getProperty("java.home"), "bin", "java");
        Process process = new ProcessBuilder(java.toString(), "-cp", System.getProperty("java.class.path"),
                "housing.AgentReferenceDump", out.toString(), CONFIG, "input-data-versions/v4.26")
                .redirectErrorStream(true).start();
        String output = new String(process.getInputStream().readAllBytes());
        assertEquals(0, process.waitFor(), output);
        List<String> lines = Files.readAllLines(out);
        assertEquals(ReferenceCsv.HEADER, lines.get(0));
        for (String section : List.of("fn=tax;", "fn=ni;", "fn=bank.maxPrice;", "fn=bank.approval;", "fn=bank.scenario;",
                "fn=behaviour.new;", "fn=behaviour.buy;", "fn=behaviour.sell;", "fn=behaviour.invest;",
                "fn=behaviour.rethinkRent;")) {
            assertTrue(lines.stream().anyMatch(l -> l.startsWith(section)), section);
        }
    }
}
