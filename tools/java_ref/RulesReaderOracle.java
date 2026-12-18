import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.core.RoutingJob;
import app.freerouting.io.specctra.RulesReader;
import app.freerouting.management.HeadlessBoardManager;
import app.freerouting.rules.BoardRules;
import app.freerouting.rules.ClearanceMatrix;
import app.freerouting.rules.Net;
import app.freerouting.rules.NetClass;
import app.freerouting.rules.ViaInfo;
import app.freerouting.rules.ViaRule;
import app.freerouting.settings.RouterSettings;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * T204a oracle: loads a DSN through HeadlessBoardManager.loadFromSpecctraDsn (DefaultSettings),
 * applies RulesReader.read(rules, designName, board, settings) and prints the board rules and the
 * merged router settings as text. src/designforms/specctra/RulesReader_test.cpp prints the same.
 *
 * <p>Usage: java RulesReaderOracle &lt;dsn&gt; &lt;rules&gt; &lt;design name&gt; &lt;out.txt&gt;
 */
public class RulesReaderOracle {

  public static void main(String[] args) throws Exception {
    RoutingJob job = new RoutingJob();
    job.routerSettings = new DefaultSettings().getSettings();
    HeadlessBoardManager manager = new HeadlessBoardManager(job);
    try (FileInputStream is = new FileInputStream(args[0])) {
      manager.loadFromSpecctraDsn(is, null, null);
    }
    RoutingBoard board = manager.getRoutingBoard();
    RouterSettings settings = new DefaultSettings().getSettings();
    settings.setLayerCount(board.getLayerCount());
    boolean ok;
    try (FileInputStream is = new FileInputStream(args[1])) {
      ok = RulesReader.read(is, args[2], board, settings);
    }

    StringBuilder sb = new StringBuilder();
    sb.append("result ").append(ok).append('\n');
    BoardRules rules = board.rules;
    sb.append("angle ").append(rules.getTraceAngleRestriction()).append('\n');
    sb.append("default_half_width");
    for (int l = 0; l < board.getLayerCount(); l++) {
      sb.append(' ').append(rules.getDefaultTraceHalfWidth(l));
    }
    sb.append('\n');
    ClearanceMatrix matrix = rules.clearanceMatrix;
    for (int i = 0; i < matrix.getClassCount(); i++) {
      sb.append("clearance_class ").append(i).append(' ').append(matrix.getName(i)).append('\n');
    }
    for (int layer = 0; layer < matrix.getLayerCount(); layer++) {
      for (int i = 0; i < matrix.getClassCount(); i++) {
        sb.append("matrix ").append(layer).append(' ').append(i).append(':');
        for (int j = 0; j < matrix.getClassCount(); j++) {
          sb.append(' ').append(matrix.getValue(i, j, layer, false));
        }
        sb.append('\n');
      }
    }
    sb.append("padstacks ").append(board.library.padstacks.count()).append('\n');
    for (int i = 0; i < rules.viaInfos.count(); i++) {
      ViaInfo v = rules.viaInfos.get(i);
      sb.append("via_info ").append(v.getName()).append(" | ").append(v.getPadstack().name)
          .append(" | ").append(v.getClearanceClassIndex()).append(" | ").append(v.attachSmdAllowed())
          .append('\n');
    }
    for (ViaRule r : rules.viaRules) {
      sb.append("via_rule ").append(r.name).append(':');
      for (int i = 0; i < r.viaCount(); i++) {
        sb.append(" ").append(r.getVia(i).getName());
      }
      sb.append('\n');
    }
    for (int i = 0; i < rules.netClasses.count(); i++) {
      NetClass c = rules.netClasses.get(i);
      sb.append("net_class ").append(c.getName()).append(" | clearance ")
          .append(c.getTraceClearanceClass()).append(" | via_rule ")
          .append(c.getViaRule() == null ? "null" : c.getViaRule().name).append(" | half_width");
      for (int l = 0; l < c.layerCount(); l++) {
        sb.append(' ').append(c.getTraceHalfWidth(l));
      }
      sb.append(" | active");
      for (int l = 0; l < c.layerCount(); l++) {
        sb.append(' ').append(c.isActiveRoutingLayer(l));
      }
      sb.append(" | shove_fixed ").append(c.isShoveFixed()).append(" | pull_tight ")
          .append(c.getPullTight()).append('\n');
    }
    for (int i = 1; i <= rules.nets.maxNetNumber(); i++) {
      Net net = rules.nets.get(i);
      sb.append("net ").append(i).append(' ').append(net.name).append(" | ")
          .append(net.getNetClass() == null ? "null" : net.getNetClass().getName()).append('\n');
    }
    sb.append("settings via_costs ").append(settings.getViaCosts())
        .append(" plane_via_costs ").append(settings.getPlaneViaCosts())
        .append(" start_ripup_costs ").append(settings.getStartRipupCosts())
        .append(" vias_allowed ").append(settings.getViasAllowed())
        .append(" run_router ").append(settings.getRunRouter())
        .append(" run_optimizer ").append(settings.getRunOptimizer())
        .append(" run_fanout ").append(settings.getRunFanout()).append('\n');
    for (int l = 0; l < board.getLayerCount(); l++) {
      sb.append("settings_layer ").append(l).append(" active ").append(settings.getLayerActive(l))
          .append(" horizontal ").append(settings.getPreferredDirectionIsHorizontal(l))
          .append(String.format(Locale.ROOT, " costs %.4f %.4f%n",
              settings.getPreferredDirectionTraceCosts(l),
              settings.getAgainstPreferredDirectionTraceCosts(l)));
    }
    try (OutputStreamWriter w =
        new OutputStreamWriter(new FileOutputStream(args[3]), StandardCharsets.UTF_8)) {
      w.write(sb.toString());
    }
  }
}
