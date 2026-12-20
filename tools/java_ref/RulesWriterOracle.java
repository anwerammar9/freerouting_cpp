import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.core.RoutingJob;
import app.freerouting.io.specctra.RulesWriter;
import app.freerouting.management.HeadlessBoardManager;
import app.freerouting.settings.RouterSettings;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;

/**
 * T204b oracle: loads a DSN through HeadlessBoardManager.loadFromSpecctraDsn (DefaultSettings) and writes its
 * rules with RulesWriter.write. With "settings" as the 4th argument the (autoroute_settings ...) scope of the
 * default router settings (layer count of the board) is written too.
 *
 * <p>Usage: java RulesWriterOracle &lt;dsn&gt; &lt;design name&gt; &lt;out.rules&gt; [settings]
 */
public class RulesWriterOracle {

  public static void main(String[] args) throws Exception {
    RoutingJob job = new RoutingJob();
    job.routerSettings = new DefaultSettings().getSettings();
    HeadlessBoardManager manager = new HeadlessBoardManager(job);
    try (FileInputStream is = new FileInputStream(args[0])) {
      manager.loadFromSpecctraDsn(is, null, null);
    }
    RoutingBoard board = manager.getRoutingBoard();
    try (FileOutputStream out = new FileOutputStream(args[2])) {
      if (args.length > 3 && args[3].equals("settings")) {
        RouterSettings settings = new DefaultSettings().getSettings();
        settings.setLayerCount(board.getLayerCount());
        RulesWriter.write(board, settings, out, args[1]);
      } else {
        RulesWriter.write(board, out, args[1]);
      }
    }
  }
}
