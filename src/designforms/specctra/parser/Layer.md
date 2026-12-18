# Java source for `Layer`
Reference Java files for `src/designforms/specctra/parser/Layer.h`, `src/designforms/specctra/parser/Layer.cpp`:

## `java/app/freerouting/io/specctra/parser/Layer.java`

````java
package app.freerouting.io.specctra.parser;

import java.io.IOException;
import java.util.Collection;
import java.util.LinkedList;

/** Describes a layer in a Specctra dsn file. */
public class Layer {

  /** All layers of the board. */
  public static final Layer PCB = new Layer("pcb", -1, false);

  /** The signal layers. */
  public static final Layer SIGNAL = new Layer("signal", -1, true);

  public final String name;
  public final int no;
  public final boolean isSignal;
  public final Collection<String> netNames;

  /**
   * Creates a new instance of Layer. no is the physical layer number starting with 0 at the
   * component side and ending at the solder side. If isSignal, the layer is a signal layer,
   * otherwise it is a powerground layer. For Layer objects describing more than 1 layer the number
   * is -1. netNames is a list of nets for this layer, if the layer is a power plane.
   */
  public Layer(String name, int no, boolean isSignal, Collection<String> netNames) {
    this.name = name;
    this.no = no;
    this.isSignal = isSignal;
    this.netNames = netNames;
  }

  /**
   * Creates a new instance of Layer. no is the physical layer number starting with 0 at the
   * component side and ending at the solder side. If isSignal, the layer is a signal layer,
   * otherwise it is a powerground layer. For Layer objects describing more than 1 layer the number
   * is -1.
   */
  public Layer(String name, int no, boolean isSignal) {
    this.name = name;
    this.no = no;
    this.isSignal = isSignal;
    netNames = new LinkedList<>();
  }

  /** Writes a layer scope in the structure scope. */
  public static void writeScope(
      WriteScopeParameter scopeParameter, int layerIndex, boolean writeRule) throws IOException {
    scopeParameter.file.startScope();
    scopeParameter.file.write("layer ");
    app.freerouting.board.model.structure.Layer boardLayer =
        scopeParameter.board.layerStructure.layers[layerIndex];
    scopeParameter.identifierType.write(boardLayer.name, scopeParameter.file);
    scopeParameter.file.newLine();
    scopeParameter.file.write("(type ");
    if (boardLayer.isSignal) {
      scopeParameter.file.write("signal)");
    } else {
      scopeParameter.file.write("power)");
    }
    if (writeRule) {
      Rule.writeDefaultRule(scopeParameter, layerIndex);
    }
    scopeParameter.file.endScope();
  }
}
````

## `java/app/freerouting/io/specctra/parser/LayerStructure.java`

````java
package app.freerouting.io.specctra.parser;

import java.util.Collection;
import java.util.Iterator;

/** Describes a layer structure read from a dsn file. */
@SuppressWarnings({"checkstyle:MissingJavadocMethod", "checkstyle:MissingJavadocType"})
public class LayerStructure {

  public final Layer[] layers;

  /** Creates a new instance of LayerStructure from a list of layers. */
  public LayerStructure(Collection<Layer> layerList) {
    layers = new Layer[layerList.size()];
    Iterator<Layer> it = layerList.iterator();
    for (int i = 0; i < layers.length; i++) {
      layers[i] = it.next();
    }
  }

  /** Creates a dsn-LayerStructure from a board LayerStructure. */
  public LayerStructure(app.freerouting.board.model.structure.LayerStructure boardLayerStructure) {
    layers = new Layer[boardLayerStructure.layers.length];
    for (int i = 0; i < layers.length; i++) {
      app.freerouting.board.model.structure.Layer boardLayer = boardLayerStructure.layers[i];
      layers[i] = new Layer(boardLayer.name, i, boardLayer.isSignal);
    }
  }

  /** Returns the number of the named layer, or {@code -1} when it does not exist. */
  public int getNo(String name) {
    for (int i = 0; i < layers.length; i++) {
      if (name.equals(layers[i].name)) {
        return i;
      }
    }
    // check for special layers of the Electra autorouter used for the outline
    if (name.contains("Top")) {
      return 0;
    }
    if (name.contains("Bottom")) {
      return layers.length - 1;
    }
    return -1;
  }

  public int signalLayerCount() {
    int result = 0;
    for (Layer currentLayer : layers) {
      if (currentLayer.isSignal) {
        ++result;
      }
    }
    return result;
  }

  /** Returns, if the net with name netName contains a power plane. */
  public boolean containsPlane(String netName) {

    for (Layer currentLayer : layers) {
      if (!currentLayer.isSignal) {
        if (currentLayer.netNames.contains(netName)) {
          return true;
        }
      }
    }
    return false;
  }
}
````
