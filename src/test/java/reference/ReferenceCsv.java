package reference;

import java.io.BufferedWriter;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Locale;

/**************************************************************************************************
 * CSV writer shared by the reference dumps that the C++ tests compare against. Columns:
 *
 *   case,index,type,bits,value
 *
 * case identifies the inputs ("key=value;key=value"), type is int, long, double, boolean, string
 * or throws, bits is the exact result (hex two's complement for integers, raw IEEE 754 bits for
 * doubles) and value is Java's toString of the result, for people reading the file.
 *************************************************************************************************/
public final class ReferenceCsv implements AutoCloseable {

    static final String HEADER = "case,index,type,bits,value";

    private final BufferedWriter writer;

    public ReferenceCsv(Path file) throws IOException {
        writer = Files.newBufferedWriter(file, StandardCharsets.UTF_8);
        writer.write(HEADER + "\n");
    }

    public static String bitsHex(double d) {
        return String.format(Locale.ROOT, "%016x", Double.doubleToRawLongBits(d));
    }

    public void writeDouble(String c, int i, double v) throws IOException {
        writer.write(c + "," + i + ",double," + bitsHex(v) + "," + v + "\n");
    }

    public void writeInt(String c, int i, int v) throws IOException {
        writer.write(c + "," + i + ",int," + String.format(Locale.ROOT, "%08x", v) + "," + v + "\n");
    }

    public void writeRaw(String c, int i, String type, String bits, String value) throws IOException {
        writer.write(c + "," + i + "," + type + "," + bits + "," + value + "\n");
    }

    @Override
    public void close() throws IOException {
        writer.close();
    }
}
