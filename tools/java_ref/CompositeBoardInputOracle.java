import app.freerouting.Freerouting;
import app.freerouting.core.RoutingJob;
import app.freerouting.core.scoring.BoardStatistics;
import app.freerouting.management.CompositeBoardInput;
import app.freerouting.settings.GlobalSettings;
import app.freerouting.settings.SettingsMerger;
import app.freerouting.settings.sources.DefaultSettings;
import app.freerouting.util.gson.GsonProvider;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * T710 oracle: CompositeBoardInput.assembleBoard on a new RoutingJob, the settings prototype being DefaultSettings
 * only. Prints the job name and input format, the merged router settings (Gson) and the board statistics (Gson).
 *
 * <p>Usage: java CompositeBoardInputOracle &lt;out.txt&gt; &lt;design&gt; [rules|-] [session]
 */
public class CompositeBoardInputOracle {

  public static void main(String[] args) throws Exception {
    Freerouting.globalSettings = new GlobalSettings();
    Freerouting.globalSettings.settingsMergerProtype = new SettingsMerger(new DefaultSettings());
    CompositeBoardInput input = new CompositeBoardInput().setDesign(new File(args[1]));
    if (args.length > 2 && !args[2].equals("-")) {
      input.setRules(new File(args[2]));
    }
    if (args.length > 3) {
      input.setSession(new File(args[3]));
    }
    RoutingJob job = new RoutingJob();
    input.assembleBoard(job);
    StringBuilder sb = new StringBuilder();
    sb.append("name=").append(job.name).append(" format=").append(job.input.format).append('\n');
    sb.append(GsonProvider.GSON.toJson(job.routerSettings)).append('\n');
    sb.append(GsonProvider.GSON.toJson(new BoardStatistics(job.board))).append('\n');
    Files.writeString(Path.of(args[0]), sb.toString(), StandardCharsets.UTF_8);
  }
}
