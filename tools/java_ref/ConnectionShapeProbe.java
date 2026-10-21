import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.model.items.Connectable;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.board.searchtree.SearchTreeManager;
import app.freerouting.geometry.planar.IntBox;
import app.freerouting.geometry.planar.TileShape;
import app.freerouting.io.BoardReadResult;
import app.freerouting.io.specctra.DsnReader;
import java.io.FileInputStream;
import java.nio.file.Path;
import java.util.Locale;

/**
 * Diagnostic harness for T611c: prints the trace connection shape of every connectable item
 * (Java Connectable.getTraceConnectionShape) plus the default-tree shape.
 *
 * <p>Usage: java ConnectionShapeProbe &lt;board.dsn&gt; [netNo]
 */
public class ConnectionShapeProbe {

  public static void main(String[] args) throws Exception {
    String dsnPath = args[0];
    int wantedNet = args.length > 1 ? Integer.parseInt(args[1]) : -1;

    BoardReadResult readResult;
    try (FileInputStream is = new FileInputStream(dsnPath)) {
      readResult = DsnReader.readBoard(is, null, null, Path.of(dsnPath).getFileName().toString());
    }
    if (!(readResult instanceof BoardReadResult.Success s)) {
      System.err.println("load failed: " + readResult);
      System.exit(1);
      return;
    }
    BasicBoard board = s.board();
    ShapeSearchTree tree = board.searchTreeManager.getDefaultTree();

    for (Item item : board.getItems()) {
      if (!(item instanceof Connectable connectable)) {
        continue;
      }
      if (wantedNet >= 0 && !item.containsNet(wantedNet)) {
        continue;
      }
      int shapeCount = item.treeShapeCount(tree);
      for (int i = 0; i < shapeCount; i++) {
        TileShape conn = connectable.getTraceConnectionShape(tree, i);
        IntBox connBox = conn.boundingBox();
        int layer = item.shapeLayer(i);
        System.out.printf(
            Locale.ROOT,
            "item=%d type=%s nets=%s layer=%d index=%d conn_dim=%d conn_lines=%d conn_bbox=%s conn=%s%n",
            item.getId(),
            item.getClass().getSimpleName(),
            java.util.Arrays.toString(item.netNumbers),
            layer,
            i,
            conn.dimension(),
            conn.borderLineCount(),
            connBox,
            conn);
      }
    }
    System.out.println("probe done");
  }
}
