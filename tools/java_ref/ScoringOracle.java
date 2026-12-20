import app.freerouting.core.scoring.BoardScoreBreakdown;
import app.freerouting.core.scoring.BoardStatistics;
import app.freerouting.core.scoring.ScoringWeightComparison;
import app.freerouting.settings.RoutingCostSettings;
import app.freerouting.settings.sources.DefaultSettings;
import app.freerouting.util.gson.GsonProvider;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * T703 oracle: reads a board_statistics JSON object (Gson, like BenchmarkScoreCalculator), prints
 * BoardScoreBreakdown.toSummaryString for the default scoring weights and ScoringWeightComparison.toReportString
 * against weights B (bend penalty 25, via costs 80, trace cost 1.5).
 *
 * <p>Usage: java ScoringOracle &lt;board_statistics.json&gt; &lt;out.txt&gt;
 */
public class ScoringOracle {

  public static void main(String[] args) throws Exception {
    BoardStatistics stats =
        GsonProvider.GSON.fromJson(
            Files.readString(Path.of(args[0]), StandardCharsets.UTF_8), BoardStatistics.class);
    RoutingCostSettings a = new DefaultSettings().getSettings().scoring;
    RoutingCostSettings b = a.clone();
    b.bendPenalty = 25f;
    b.viaCosts = 80;
    b.defaultPreferredDirectionTraceCost = 1.5;
    StringBuilder sb = new StringBuilder();
    sb.append(BoardScoreBreakdown.of(stats, a).toSummaryString()).append('\n');
    sb.append(ScoringWeightComparison.compare(stats, a, b).toReportString()).append('\n');
    sb.append(ScoringWeightComparison.compare(stats, a, a).toReportString()).append('\n');
    sb.append(ScoringWeightComparison.compare(stats, b, a).toReportString()).append('\n');
    Files.writeString(Path.of(args[1]), sb.toString(), StandardCharsets.UTF_8);
  }
}
