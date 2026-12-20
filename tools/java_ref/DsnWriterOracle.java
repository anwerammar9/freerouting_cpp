import app.freerouting.board.facade.RoutingBoard;
import app.freerouting.core.RoutingJob;
import app.freerouting.io.specctra.DsnWriter;
import app.freerouting.management.HeadlessBoardManager;
import app.freerouting.settings.sources.DefaultSettings;
import java.io.FileInputStream;
import java.io.FileOutputStream;

/**
 * T204c oracle: loads a DSN through HeadlessBoardManager.loadFromSpecctraDsn (DefaultSettings) and writes it
 * back with DsnWriter.write. With "compat" as the 4th argument the compatibility mode is used.
 *
 * <p>Usage: java DsnWriterOracle &lt;dsn&gt; &lt;design name&gt; &lt;out.dsn&gt; [compat]
 */
public class DsnWriterOracle {

  public static void main(String[] args) throws Exception {
    RoutingJob job = new RoutingJob();
    job.routerSettings = new DefaultSettings().getSettings();
    HeadlessBoardManager manager = new HeadlessBoardManager(job);
    try (FileInputStream is = new FileInputStream(args[0])) {
      manager.loadFromSpecctraDsn(is, null, null);
    }
    RoutingBoard board = manager.getRoutingBoard();
    boolean compat = args.length > 3 && args[3].equals("compat");
    try (FileOutputStream out = new FileOutputStream(args[2])) {
      DsnWriter.write(board, out, args[1], compat);
    }
  }
}
