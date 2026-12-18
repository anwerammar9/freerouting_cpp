import app.freerouting.autoroute.pipeline.BatchFanout;
import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.core.RoutingJob;
import app.freerouting.management.HeadlessBoardManager;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;

/**
 * BatchFanout oracle: loads a DSN through HeadlessBoardManager with DefaultSettings (the per-pin
 * time limit raised so the result does not depend on machine speed), runs
 * BatchFanout.fanoutBoard and prints the summary and the board's via/trace counts as JSON.
 *
 * <p>Usage: java FanoutOracle &lt;dsn&gt; &lt;out.json&gt; [max_passes]
 */
public class FanoutOracle {

  public static void main(String[] args) throws Exception {
    RoutingJob job = new RoutingJob();
    job.routerSettings = new DefaultSettings().getSettings();
    job.routerSettings.fanout.maxMillisecondsPerPin = 100_000_000L;
    if (args.length > 2) {
      job.routerSettings.fanout.maxPasses = Integer.parseInt(args[2]);
    }
    HeadlessBoardManager manager = new HeadlessBoardManager(job);
    try (FileInputStream is = new FileInputStream(args[0])) {
      manager.loadFromSpecctraDsn(is, null, null);
    }
    RoutingBoard board = manager.getRoutingBoard();
    int smdPins = board.getSmdPins().size();
    int viasBefore = board.getVias().size();
    int tracesBefore = board.getTraces().size();
    BatchFanout.FanoutRunSummary summary =
        BatchFanout.fanoutBoard(board, job.routerSettings, null);
    StringBuilder sb = new StringBuilder("{\n");
    sb.append("  \"file\": \"").append(Path.of(args[0]).getFileName()).append("\",\n");
    sb.append("  \"smd_pins\": ").append(smdPins).append(",\n");
    sb.append("  \"vias_before\": ").append(viasBefore).append(",\n");
    sb.append("  \"traces_before\": ").append(tracesBefore).append(",\n");
    sb.append("  \"completed_passes\": ").append(summary.completedPassCount()).append(",\n");
    sb.append("  \"total_smd_pins\": ").append(summary.escapeStatistics().totalSmdPins()).append(",\n");
    sb.append("  \"escaped\": ").append(summary.escapeStatistics().escapedCount()).append(",\n");
    sb.append("  \"vias_after\": ").append(board.getVias().size()).append(",\n");
    sb.append("  \"traces_after\": ").append(board.getTraces().size()).append("\n}\n");
    try (OutputStreamWriter w =
        new OutputStreamWriter(new FileOutputStream(args[1]), StandardCharsets.UTF_8)) {
      w.write(sb.toString());
    }
  }
}
