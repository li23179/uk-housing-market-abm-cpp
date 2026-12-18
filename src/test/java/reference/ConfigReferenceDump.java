package reference;

import housing.Config;

import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**************************************************************************************************
 * Loads config files with housing.Config exactly as the model does and writes every field, the
 * derived parameters and the constants, so the C++ Config can be checked value for value.
 *
 * Usage: ConfigReferenceDump <outputFile> <config.properties> [more config files ...]
 *
 * Same CSV columns as ReferenceCsv (case,index,type,bits,value). case is
 * "config=<path>;field=<name>" (derived parameters as "derived.<name>", constants as
 * "constants.<name>"). type is int, double, boolean or string; a string's bits column holds its
 * UTF-8 bytes in hex so paths with any characters survive the CSV format.
 *************************************************************************************************/
public final class ConfigReferenceDump {

    private ConfigReferenceDump() {}

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: ConfigReferenceDump <outputFile> <config.properties> ...");
            System.exit(2);
        }
        Path out = Paths.get(args[0]);
        if (out.getParent() != null) Files.createDirectories(out.getParent());
        List<String> configs = new ArrayList<>();
        for (int i = 1; i < args.length; i++) configs.add(args[i]);
        try (ReferenceCsv csv = new ReferenceCsv(out)) {
            for (String path : configs) {
                Config config = new Config(path);
                write(csv, "config=" + path + ";field=", config);
                write(csv, "config=" + path + ";field=derived.", config.derivedParams);
                write(csv, "config=" + path + ";field=constants.", config.constants);
            }
        }
        System.out.println("Config reference dump written to " + out.toAbsolutePath());
    }

    private static void write(ReferenceCsv csv, String prefix, Object object) throws IOException,
            IllegalAccessException {
        int index = 0;
        for (Field field : object.getClass().getDeclaredFields()) {
            if (Modifier.isStatic(field.getModifiers()) || field.isSynthetic()) continue;
            field.setAccessible(true);
            Class<?> type = field.getType();
            String c = prefix + field.getName();
            if (type == int.class) {
                csv.writeInt(c, index++, field.getInt(object));
            } else if (type == double.class) {
                csv.writeDouble(c, index++, field.getDouble(object));
            } else if (type == boolean.class) {
                csv.writeRaw(c, index++, "boolean", field.getBoolean(object) ? "1" : "0",
                        Boolean.toString(field.getBoolean(object)));
            } else if (type == String.class) {
                String value = (String) field.get(object);
                csv.writeRaw(c, index++, "string", value == null ? "null" : hex(value), "-");
            }
            // derivedParams and constants are written separately; nothing else exists in Config
        }
    }

    private static String hex(String value) {
        StringBuilder sb = new StringBuilder();
        for (byte b : value.getBytes(StandardCharsets.UTF_8)) sb.append(String.format(Locale.ROOT, "%02x", b));
        return sb.toString();
    }
}
