import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.board.model.items.ConductionArea;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.model.items.ObstacleArea;
import app.freerouting.board.model.structure.BoardOutline;
import app.freerouting.core.RoutingJob;
import app.freerouting.management.HeadlessBoardManager;
import app.freerouting.rules.ClearanceMatrix;
import app.freerouting.rules.Net;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;

/**
 * T124b oracle: loads a DSN through HeadlessBoardManager.loadFromSpecctraDsn with a RoutingJob whose
 * router settings are DefaultSettings plus optional overrides, i.e. exactly the path that runs
 * applyRouterSettingsForLoadedBoard, and prints the resulting rules as JSON.
 *
 * <p>Usage: java BoardSettingsOracle &lt;dsn&gt; &lt;out.json&gt; [hole_clearance_um=V]
 * [copper_to_edge_clearance_um=V] [plane_nets=a,b] [plane_as_obstacle=true|false]
 */
public class BoardSettingsOracle {

  public static void main(String[] args) throws Exception {
    RoutingJob job = new RoutingJob();
    job.routerSettings = new DefaultSettings().getSettings();
    for (int i = 2; i < args.length; i++) {
      String[] kv = args[i].split("=", 2);
      switch (kv[0]) {
        case "hole_clearance_um" -> job.routerSettings.holeClearanceUm = Double.parseDouble(kv[1]);
        case "copper_to_edge_clearance_um" ->
            job.routerSettings.copperToEdgeClearanceUm = Double.parseDouble(kv[1]);
        case "plane_nets" -> job.routerSettings.planeNets = kv[1].split(",");
        case "plane_as_obstacle" -> job.routerSettings.planeAsObstacle = Boolean.parseBoolean(kv[1]);
        default -> throw new IllegalArgumentException(args[i]);
      }
    }
    HeadlessBoardManager manager = new HeadlessBoardManager(job);
    try (FileInputStream is = new FileInputStream(args[0])) {
      manager.loadFromSpecctraDsn(is, null, null);
    }
    RoutingBoard board = manager.getRoutingBoard();
    ClearanceMatrix matrix = board.rules.clearanceMatrix;

    StringBuilder sb = new StringBuilder("{\n");
    sb.append("  \"file\": \"").append(Path.of(args[0]).getFileName()).append("\",\n");
    sb.append("  \"hole_clearance\": ").append(board.rules.getHoleClearance()).append(",\n");
    sb.append("  \"ignore_conduction\": ").append(board.rules.getIgnoreConduction()).append(",\n");
    sb.append("  \"classes\": [");
    for (int i = 0; i < matrix.getClassCount(); i++) {
      sb.append(i > 0 ? ", " : "").append('"').append(matrix.getName(i)).append('"');
    }
    sb.append("],\n  \"matrix\": [");
    for (int layer = 0; layer < matrix.getLayerCount(); layer++) {
      sb.append(layer > 0 ? ",\n    " : "\n    ").append('[');
      for (int i = 0; i < matrix.getClassCount(); i++) {
        sb.append(i > 0 ? ", " : "").append('[');
        for (int j = 0; j < matrix.getClassCount(); j++) {
          sb.append(j > 0 ? ", " : "").append(matrix.getValue(i, j, layer, false));
        }
        sb.append(']');
      }
      sb.append(']');
    }
    sb.append("],\n");
    StringBuilder keepouts = new StringBuilder();
    StringBuilder conduction = new StringBuilder();
    int outlineClass = -1;
    for (Item item : board.getItems()) {
      if (item instanceof BoardOutline && outlineClass < 0) {
        outlineClass = item.clearanceClassIndex();
      }
      if (item.getClass() == ObstacleArea.class) {
        keepouts.append(keepouts.length() > 0 ? ", " : "").append(item.clearanceClassIndex());
      }
      if (item instanceof ConductionArea c) {
        conduction.append(conduction.length() > 0 ? ", " : "").append(c.getIsObstacle());
      }
    }
    sb.append("  \"outline_class\": ").append(outlineClass).append(",\n");
    sb.append("  \"keepout_classes\": [").append(keepouts).append("],\n");
    sb.append("  \"conduction_is_obstacle\": [").append(conduction).append("],\n");
    sb.append("  \"plane_nets\": [");
    boolean first = true;
    for (int n = 1; n <= board.rules.nets.maxNetNumber(); n++) {
      Net net = board.rules.nets.get(n);
      if (net != null && net.containsPlane()) {
        sb.append(first ? "" : ", ").append('"').append(net.name).append('"');
        first = false;
      }
    }
    sb.append("]\n}\n");
    try (OutputStreamWriter w =
        new OutputStreamWriter(new FileOutputStream(args[1]), StandardCharsets.UTF_8)) {
      w.write(sb.toString());
    }
  }
}
