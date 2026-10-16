import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.io.BoardReadResult;
import app.freerouting.io.specctra.DsnReader;
import app.freerouting.settings.LayerSettings;
import app.freerouting.settings.RouterSettings;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;

/**
 * T307 oracle: loads a DSN like the CLI, then runs the CLI's router-settings sequence on it
 * (DefaultSettings -> setLayerCount -> applyBoardSpecificOptimizations, Java
 * HeadlessBoardManager.applyRouterSettingsForLoadedBoard) and prints the per-layer result as JSON.
 * A second applyBoardSpecificOptimizations call is recorded as well: it must not re-initialise the
 * trace costs.
 *
 * <p>Usage: java RouterSettingsOracle &lt;dsn-path&gt; &lt;out.json&gt;
 */
public class RouterSettingsOracle {

  public static void main(String[] args) throws Exception {
    String dsnPath = args[0];
    BoardReadResult readResult;
    try (FileInputStream is = new FileInputStream(dsnPath)) {
      readResult = DsnReader.readBoard(is, null, null, Path.of(dsnPath).getFileName().toString());
    }
    BasicBoard basic;
    if (readResult instanceof BoardReadResult.Success s) {
      basic = s.board();
    } else if (readResult instanceof BoardReadResult.OutlineMissing o) {
      basic = o.board();
    } else {
      throw new IllegalStateException("cannot load " + dsnPath + ": " + readResult);
    }
    RoutingBoard board = (RoutingBoard) basic;

    RouterSettings settings = new DefaultSettings().getSettings();
    if (settings.getLayerCount() != board.getLayerCount()) {
      settings.setLayerCount(board.getLayerCount());
    }
    settings.applyBoardSpecificOptimizations(board);

    StringBuilder sb = new StringBuilder();
    sb.append("{\n");
    sb.append("  \"file\": \"").append(Path.of(dsnPath).getFileName()).append("\",\n");
    sb.append("  \"width\": ").append(board.boundingBox.width()).append(",\n");
    sb.append("  \"height\": ").append(board.boundingBox.height()).append(",\n");
    sb.append("  \"signal\": [");
    for (int i = 0; i < board.getLayerCount(); i++) {
      sb.append(i > 0 ? ", " : "").append(board.layerStructure.layers[i].isSignal);
    }
    sb.append("],\n");
    sb.append("  \"first\": ");
    appendState(sb, settings);
    sb.append(",\n");

    // Second call on the same board: costs already applied, so they must stay unchanged.
    settings.scoring.preferredDirectionTraceCost[0] += 0.5;
    settings.applyBoardSpecificOptimizations(board);
    sb.append("  \"second_after_bump\": ");
    appendState(sb, settings);
    sb.append("\n}\n");

    try (OutputStreamWriter w =
        new OutputStreamWriter(new FileOutputStream(args[1]), StandardCharsets.UTF_8)) {
      w.write(sb.toString());
    }
  }

  private static void appendState(StringBuilder sb, RouterSettings settings) {
    sb.append("{\"applied\": ").append(settings.areBoardSpecificTraceCostsApplied());
    sb.append(", \"routable\": [");
    for (int i = 0; i < settings.layers.length; i++) {
      LayerSettings l = settings.layers[i];
      sb.append(i > 0 ? ", " : "").append(l.routable);
    }
    sb.append("], \"horizontal\": [");
    for (int i = 0; i < settings.layers.length; i++) {
      sb.append(i > 0 ? ", " : "").append(settings.layers[i].preferredDirectionHorizontal);
    }
    sb.append("], \"bend\": [");
    for (int i = 0; i < settings.layers.length; i++) {
      sb.append(i > 0 ? ", " : "").append(settings.layers[i].bendCost);
    }
    sb.append("], \"preferred\": [");
    for (int i = 0; i < settings.layers.length; i++) {
      sb.append(i > 0 ? ", " : "").append(settings.scoring.preferredDirectionTraceCost[i]);
    }
    sb.append("], \"undesired\": [");
    for (int i = 0; i < settings.layers.length; i++) {
      sb.append(i > 0 ? ", " : "").append(settings.scoring.undesiredDirectionTraceCost[i]);
    }
    sb.append("]}");
  }
}
