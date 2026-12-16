import app.freerouting.settings.RouterSettings;
import app.freerouting.settings.SettingsMerger;
import app.freerouting.settings.SettingsSource;
import app.freerouting.settings.sources.CliSettings;
import app.freerouting.settings.sources.DefaultSettings;
import app.freerouting.settings.sources.DsnFileSettings;
import app.freerouting.settings.sources.EnvironmentVariablesSource;
import app.freerouting.settings.sources.JsonFileSettings;
import app.freerouting.settings.sources.RulesFileSettings;
import app.freerouting.util.gson.GsonProvider;
import com.google.gson.JsonObject;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * T306 oracle: runs the real Java SettingsMerger over the same source ladder the C++ test builds
 * (Default 0 &lt; freerouting.json 10 &lt; DSN 20 &lt; environment 55 &lt; CLI 60) and writes the
 * effective values of a curated set of integer / boolean / string router settings as JSON in the
 * nested RouterSettings layout (so the C++ test can replay them through {@code settings_apply_json}).
 *
 * <p>The field values are printed directly (not serialised through Gson's RouterSettings adapter)
 * so Java's two-decimal float adapter can never round a value the C++ side reads back differently.
 * The C++ test ({@code SettingsMergeOracle_test.cpp}) rebuilds the same ladder, merges it, and
 * compares these exact fields.
 *
 * <p>Usage: {@code java SettingsMergeOracle <out.json> <dsn> <freerouting.json> [--env KEY=VALUE]
 * ... [--arg ARG] ... [--rules RULES]}. All inputs are positional so the C++ test can replay them byte for byte.
 */
public class SettingsMergeOracle {

  public static void main(String[] args) throws Exception {
    if (args.length < 3) {
      System.err.println(
          "Usage: java SettingsMergeOracle <out.json> <dsn> <freerouting.json> [--env K=V]... [--arg A]...");
      System.exit(2);
    }
    String out = args[0];
    String dsn = args[1];
    String json = args[2];

    Map<String, String> env = new LinkedHashMap<>();
    List<String> cliArgs = new ArrayList<>();
    String rulesFile = null;
    for (int i = 3; i < args.length; i++) {
      if (args[i].equals("--env")) {
        String kv = args[++i];
        int eq = kv.indexOf('=');
        if (eq < 0) {
          throw new IllegalArgumentException("--env expects KEY=VALUE, got: " + kv);
        }
        env.put(kv.substring(0, eq), kv.substring(eq + 1));
      } else if (args[i].equals("--arg")) {
        cliArgs.add(args[++i]);
      } else if (args[i].equals("--rules")) {
        rulesFile = args[++i];
      } else {
        throw new IllegalArgumentException(args[i]);
      }
    }

    List<SettingsSource> sources = new ArrayList<>();
    sources.add(new DefaultSettings());
    sources.add(new JsonFileSettings(Path.of(json)));
    try (FileInputStream in = new FileInputStream(dsn)) {
      sources.add(new DsnFileSettings(in, Path.of(dsn).getFileName().toString()));
    }
    if (rulesFile != null) {
      // T306a: the RULES file source (priority 40) between the DSN and the environment.
      try (FileInputStream in = new FileInputStream(rulesFile)) {
        sources.add(new RulesFileSettings(in, Path.of(rulesFile).getFileName().toString()));
      }
    }
    SettingsMerger merger = new SettingsMerger(sources);
    merger.addOrReplaceSources(new EnvironmentVariablesSource(env));
    merger.addOrReplaceSources(new CliSettings(cliArgs.toArray(new String[0])));

    RouterSettings merged = merger.merge();

    // Nested RouterSettings layout (only the curated fields) so the C++ test can feed it straight
    // into settings_apply_json and then compare the resolved values field by field.
    JsonObject autorouter = new JsonObject();
    autorouter.addProperty("enabled", merged.autorouter.enabled);
    autorouter.addProperty("max_passes", merged.autorouter.maxPasses);
    autorouter.addProperty("max_threads", merged.autorouter.maxThreads);

    JsonObject optimizer = new JsonObject();
    optimizer.addProperty("enabled", merged.optimizer.enabled);
    optimizer.addProperty("max_passes", merged.optimizer.maxPasses);
    optimizer.addProperty("max_threads", merged.optimizer.maxThreads);

    JsonObject fanout = new JsonObject();
    fanout.addProperty("enabled", merged.fanout.enabled);
    fanout.addProperty("max_passes", merged.fanout.maxPasses);

    JsonObject scoring = new JsonObject();
    scoring.addProperty("via_costs", merged.scoring.viaCosts);
    scoring.addProperty("plane_via_costs", merged.scoring.planeViaCosts);
    scoring.addProperty("start_ripup_costs", merged.scoring.startRipupCosts);

    JsonObject effective = new JsonObject();
    effective.add("autorouter", autorouter);
    effective.add("optimizer", optimizer);
    effective.add("fanout", fanout);
    effective.add("scoring", scoring);
    effective.addProperty("max_threads", merged.maxThreads);
    effective.addProperty("strict_drc", merged.strictDrc);
    effective.addProperty("allowed_via_types", merged.viasAllowed);
    effective.addProperty("job_timeout", merged.jobTimeoutString);

    try (OutputStreamWriter w =
        new OutputStreamWriter(new FileOutputStream(out), StandardCharsets.UTF_8)) {
      w.write(GsonProvider.GSON.toJson(effective));
      w.write('\n');
    }
    System.out.println("wrote " + out);
  }
}
