# Java source for `Net`
Reference Java files for `src/rules/Net.h`, `src/rules/Net.cpp`:

## `java/app/freerouting/io/specctra/parser/Net.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.board.model.items.Pin;
import app.freerouting.core.library.Package;
import app.freerouting.datastructures.IdentifierType;
import app.freerouting.datastructures.IndentFileWriter;
import app.freerouting.logger.FRLogger;
import java.io.IOException;
import java.util.Collection;
import java.util.Set;
import java.util.TreeSet;

/** Class for reading and writing net scopes from dsn-files. */
@SuppressWarnings({"checkstyle:MissingJavadocMethod", "checkstyle:MissingJavadocType"})
public class Net {

  public final Id id;

  /** List of elements of type Pin. */
  private Set<Pin> pinList;

  /** Creates a new instance of Net. */
  public Net(Id netId) {
    id = netId;
  }

  public static void writeScope(
      WriteScopeParameter scopeParameter,
      app.freerouting.rules.Net net,
      Collection<app.freerouting.board.model.items.Pin> pinList)
      throws IOException {
    scopeParameter.file.startScope();
    writeNetId(net, scopeParameter.file, scopeParameter.identifierType);
    // write the pins scope
    scopeParameter.file.startScope();
    scopeParameter.file.write("pins");
    for (app.freerouting.board.model.items.Pin currentPin : pinList) {
      if (currentPin.containsNet(net.netNumber)) {
        writePin(scopeParameter, currentPin);
      }
    }
    scopeParameter.file.endScope();
    scopeParameter.file.endScope();
  }

  public static void writeNetId(
      app.freerouting.rules.Net net, IndentFileWriter file, IdentifierType identifierType)
      throws IOException {
    file.write("net ");
    identifierType.write(net.name, file);
    file.write(" ");
    int subnetNumber = net.subnetNumber;
    file.write(String.valueOf(subnetNumber));
  }

  public static void writePin(
      WriteScopeParameter scopeParameter, app.freerouting.board.model.items.Pin pin)
      throws IOException {
    app.freerouting.board.model.structure.Component currentComponent =
        scopeParameter.board.components.get(pin.getComponentId());
    if (currentComponent == null) {
      FRLogger.warn("Net.write_scope: component not found at '" + currentComponent.name + "'");
      return;
    }
    Package.Pin libPin = currentComponent.getPackage().getPin(pin.getPinIndex());
    if (libPin == null) {
      FRLogger.warn("Net.write_scope:  pin number out of range at '" + currentComponent.name + "'");
      return;
    }
    scopeParameter.file.newLine();
    scopeParameter.identifierType.write(currentComponent.name, scopeParameter.file);
    scopeParameter.file.write("-");
    scopeParameter.identifierType.write(libPin.name, scopeParameter.file);
  }

  public Set<Pin> getPins() {
    return pinList;
  }

  public void setPins(Collection<Pin> pinList) {
    this.pinList = new TreeSet<>(pinList);
  }

  public static class Id implements Comparable<Id> {

    public final String name;
    public final int subnetNumber;

    public Id(String name, int subnetNumber) {
      this.name = name;
      this.subnetNumber = subnetNumber;
    }

    @Override
    public int compareTo(Id other) {
      int result = this.name.compareTo(other.name);
      if (result == 0) {
        result = this.subnetNumber - other.subnetNumber;
      }
      return result;
    }
  }

  /** Sorted tuple of component name and pin name. */
  public static class Pin implements Comparable<Pin> {

    public final String componentName;
    public final String pinName;

    public Pin(String componentName, String pinName) {
      this.componentName = componentName;
      this.pinName = pinName;
    }

    @Override
    public int compareTo(Pin other) {
      int result = this.componentName.compareTo(other.componentName);
      if (result == 0) {
        result = this.pinName.compareTo(other.pinName);
      }
      return result;
    }

    @Override
    public String toString() {
      return "Pin{" + componentName + '-' + pinName + '}';
    }
  }
}
````

## `java/app/freerouting/rules/Net.java`

````java
package app.freerouting.rules;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.board.actions.ItemInfoPrinter.Printable;
import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.model.items.Connectable;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.model.items.Pin;
import app.freerouting.board.model.items.Trace;
import app.freerouting.board.model.items.Via;
import app.freerouting.datastructures.UndoableObjects;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Collection;
import java.util.Iterator;
import java.util.LinkedList;
import java.util.Locale;

/** Describes properties for an individual electrical net. */
public class Net implements Comparable<Net>, ItemInfoPrinter.Printable, Serializable {

  /** The name of the net. */
  public final String name;

  /**
   * Used only if a net is divided internally because of fromto rules for example For normal nets it
   * is always 1.
   */
  public final int subnetNumber;

  /** The unique strict positive number of the net. */
  public final int netNumber;

  /** The net list, where this net belongs to. */
  public final Nets netList;

  /** Indicates whether this net contains a power plane. */
  private boolean containsPlane;

  /** The routing rule of this net. */
  private NetClass netClass;

  /** Creates a new net. */
  public Net(String name, int subnetNumber, int number, Nets netList, boolean containsPlane) {
    this.name = name;
    this.subnetNumber = subnetNumber;
    this.netNumber = number;
    this.containsPlane = containsPlane;
    this.netList = netList;
    this.netClass = netList.getBoard().rules.getDefaultNetClass();
  }

  @Override
  public String toString() {
    return "Net #" + this.netNumber + " (" + this.name + ")";
  }

  /** Compares two nets by name, which is useful for displaying nets alphabetically. */
  @Override
  public int compareTo(Net other) {
    return this.name.compareToIgnoreCase(other.name);
  }

  /** Returns the class of this net. */
  public NetClass getNetClass() {
    return this.netClass;
  }

  /** Sets the class of this net. */
  public void setClass(NetClass netClass) {
    this.netClass = netClass;
  }

  /** Returns the pins and conduction areas of this net. */
  public Collection<Item> getTerminalItems() {
    Collection<Item> result = new LinkedList<>();
    BasicBoard board = this.netList.getBoard();
    Iterator<UndoableObjects.UndoableObjectNode> it = board.itemList.startReadObject();
    for (; ; ) {
      Item currentItem = (Item) board.itemList.readObject(it);
      if (currentItem == null) {
        break;
      }
      if (currentItem instanceof Connectable) {
        if (currentItem.containsNet(this.netNumber) && !currentItem.isRoutable()) {
          result.add(currentItem);
        }
      }
    }
    return result;
  }

  /** Returns the pins of this net. */
  public Collection<Pin> getPins() {
    Collection<Pin> result = new LinkedList<>();
    BasicBoard board = this.netList.getBoard();
    Iterator<UndoableObjects.UndoableObjectNode> it = board.itemList.startReadObject();
    for (; ; ) {
      Item currentItem = (Item) board.itemList.readObject(it);
      if (currentItem == null) {
        break;
      }
      if (currentItem instanceof Pin pin) {
        if (currentItem.containsNet(this.netNumber)) {
          result.add(pin);
        }
      }
    }
    return result;
  }

  /** Returns all items of this net. */
  public Collection<Item> getItems() {
    Collection<Item> result = new LinkedList<>();
    BasicBoard board = this.netList.getBoard();
    Iterator<UndoableObjects.UndoableObjectNode> it = board.itemList.startReadObject();
    for (; ; ) {
      Item currentItem = (Item) board.itemList.readObject(it);
      if (currentItem == null) {
        break;
      }
      if (currentItem.containsNet(this.netNumber)) {
        result.add(currentItem);
      }
    }
    return result;
  }

  /** Returns the cumulative trace length of all traces on the board belonging to this net. */
  public double getTraceLength() {
    double cumulativeTraceLength = 0;
    Collection<Item> netItems = netList.getBoard().getConnectableItems(this.netNumber);
    for (Item currentItem : netItems) {

      if (currentItem instanceof Trace trace) {
        cumulativeTraceLength += trace.getLength();
      }
    }
    return cumulativeTraceLength;
  }

  /** Returns the count of vias on the board belonging to this net. */
  public int getViaCount() {
    int result = 0;
    Collection<Item> netItems = netList.getBoard().getConnectableItems(this.netNumber);
    for (Item currentItem : netItems) {
      if (currentItem instanceof Via) {
        ++result;
      }
    }
    return result;
  }

  /** Sets whether this net contains a power plane. */
  public void setContainsPlane(boolean value) {
    containsPlane = value;
  }

  /**
   * Indicates, if this net contains a power plane. Used by the autorouter for setting the via costs
   * to the cheap plane via costs. May also be true, if a layer covered with a conductionArea of
   * this net is a signal layer.
   */
  public boolean containsPlane() {
    return containsPlane;
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    int viaCount = this.getViaCount();
    double cumulativeTraceLength = this.getTraceLength();
    Collection<Item> terminalItems = this.getTerminalItems();
    Collection<Printable> terminals = new LinkedList<>(terminalItems);
    int terminalItemCount = terminals.size();

    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("net") + " ");
    printer.appendBold(this.name);
    printer.appendBold(": ");
    printer.append(tm.getText("class") + " ");
    printer.append(netClass.getName(), tm.getText("netClass"), netClass);
    printer.append(", ");
    printer.appendObjects(
        String.valueOf(terminalItemCount), tm.getText("terminal_items_2"), terminals);
    printer.append(" " + tm.getText("terminalItems"));
    printer.append(", " + tm.getText("viaCount") + " ");
    printer.append(String.valueOf(viaCount));
    printer.append(", " + tm.getText("traceLength") + " ");
    printer.append(cumulativeTraceLength);
    printer.newline();
  }
}
````

## `java/app/freerouting/rules/Nets.java`

````java
package app.freerouting.rules;

import app.freerouting.board.facade.BasicBoard;
import app.freerouting.logger.FRLogger;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Collection;
import java.util.LinkedList;
import java.util.Locale;
import java.util.Vector;

/** Describes the electrical nets on a board. */
public class Nets implements Serializable {

  /** The maximum legal net number for nets. */
  public static final int max_legal_net_number = 9999999;

  /** The auxiliary net number for internal use. */
  public static final int hidden_net_number = 10000001;

  /** The list of electrical nets on the board. */
  private final Vector<Net> nets;

  private BasicBoard board;

  /** Creates a new empty net list. */
  public Nets() {
    nets = new Vector<>();
  }

  /** Returns false if {@code netNumber} belongs to an internally used special-purpose net. */
  public static boolean isNormalNetNumber(int netNumber) {
    return netNumber > 0 && netNumber <= max_legal_net_number;
  }

  /** Returns the biggest net number on the board. */
  public int maxNetNumber() {
    return nets.size();
  }

  /** Returns the net with the given name and subnet number, or null if no such net exists. */
  public Net get(String name, int subnetNumber) {
    for (Net currentNet : nets) {
      if (currentNet != null && currentNet.name.equalsIgnoreCase(name)) {
        if (currentNet.subnetNumber == subnetNumber) {
          return currentNet;
        }
      }
    }
    return null;
  }

  /** Returns all subnets with the given name. */
  public Collection<Net> get(String name) {
    Collection<Net> result = new LinkedList<>();
    for (Net currentNet : nets) {
      if (currentNet != null && currentNet.name.equalsIgnoreCase(name)) {
        result.add(currentNet);
      }
    }
    return result;
  }

  /** Returns the net with the given net number, or null if no such net exists. */
  public Net get(int netNumber) {
    if (netNumber < 1 || netNumber > nets.size()) {
      return null;
    }
    Net result = nets.elementAt(netNumber - 1);
    if (result != null && result.netNumber != netNumber) {
      FRLogger.warn("Nets.get: inconsistent netNumber");
    }
    return result;
  }

  /** Generates a new net number. */
  public Net newNet(Locale locale) {
    TextManager tm = new TextManager(NetClasses.class, locale);

    String netName = tm.getText("net#") + (nets.size() + 1);
    return add(netName, 1, false);
  }

  /**
   * Adds a new net with default properties and the given name. {@code subnetNumber} is used only if
   * a net is divided internally because of from-to rules. For normal nets it is always 1.
   */
  public Net add(String name, int subnetNumber, boolean containsPlane) {
    int newNetNo = nets.size() + 1;
    if (newNetNo >= max_legal_net_number) {
      FRLogger.warn("Nets.add_net: maxNetNo out of range");
    }
    Net newNet = new Net(name, subnetNumber, newNetNo, this, containsPlane);
    nets.add(newNet);
    return newNet;
  }

  /** Gets the board of this net list, which provides access to the net's items. */
  public BasicBoard getBoard() {
    return this.board;
  }

  /** Sets the board of this net list, which provides access to the net's items. */
  public void setBoard(BasicBoard board) {
    this.board = board;
  }
}
````
