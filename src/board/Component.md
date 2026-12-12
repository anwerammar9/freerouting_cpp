# Java source for `Component`
Reference Java files for `src/board/Component.h`, `src/board/Component.cpp`:

## `java/app/freerouting/board/model/structure/Component.java`

````java
package app.freerouting.board.model.structure;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.core.library.LogicalPart;
import app.freerouting.core.library.Package;
import app.freerouting.datastructures.UndoableObjects;
import app.freerouting.geometry.planar.IntPoint;
import app.freerouting.geometry.planar.Point;
import app.freerouting.geometry.planar.Vector;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Locale;

/**
 * Describes board components consisting of an array of pins and other stuff like component
 * keepouts.
 */
public class Component
    implements UndoableObjects.Storable, ItemInfoPrinter.Printable, Serializable {

  /** The name of the component. */
  public final String name;

  /** Internal generated unique identification number. */
  public final int id;

  /** If true, the component cannot be moved. */
  public final boolean positionFixed;

  /** The library package of the component if it is placed on the component side. */
  private final Package libPackageFront;

  /** The library package of the component if it is placed on the solder side. */
  private final Package libPackageBack;

  private final String partNumber;

  /** The location of the component. */
  private Point location;

  /** The rotation of the library package of the component in degree. */
  private double rotationInDegree;

  /** Contains information for gate swapping and pin swapping, if != null. */
  private LogicalPart logicalPart;

  /** If false, the component will be placed on the back side of the board. */
  private boolean onFront;

  /**
   * Creates a new instance of Component with the input parameters. If onFront is false, the
   * component will be placed on the back side.
   */
  Component(
      String name,
      Point location,
      double rotationInDegree,
      boolean onFront,
      Package packageFront,
      Package packageBack,
      int id,
      boolean positionFixed,
      String partNumber) {
    this.name = name;
    this.location = location;
    this.rotationInDegree = rotationInDegree;
    while (this.rotationInDegree >= 360) {
      this.rotationInDegree -= 360;
    }
    while (this.rotationInDegree < 0) {
      this.rotationInDegree += 360;
    }
    this.onFront = onFront;
    libPackageFront = packageFront;
    libPackageBack = packageBack;
    this.id = id;
    this.positionFixed = positionFixed;
    this.partNumber = partNumber;
  }

  /** Returns the location of this component. */
  public Point getLocation() {
    return location;
  }

  /** Returns the rotation of this component in degree. */
  public double getRotationInDegree() {
    return rotationInDegree;
  }

  public boolean isPlaced() {
    return location != null;
  }

  /** If false, the component will be placed on the back side of the board. */
  public boolean placedOnFront() {
    return this.onFront;
  }

  /**
   * Translates the location of this Component by pVector. The Pins in the board must be moved
   * separately.
   */
  public void translateBy(Vector vector) {
    if (location != null) {
      location = location.translateBy(vector);
    }
  }

  /** Turns this component by factor times 90 degree around pole. */
  public void turn90Degree(int factor, IntPoint pole) {
    if (factor == 0) {
      return;
    }
    this.rotationInDegree = this.rotationInDegree + factor * 90;
    while (this.rotationInDegree >= 360) {
      this.rotationInDegree -= 360;
    }
    while (this.rotationInDegree < 0) {
      this.rotationInDegree += 360;
    }
    if (location != null) {
      this.location = this.location.turn90Degree(factor, pole);
    }
  }

  /** Rotates this component by angleInDegree around pole. */
  public void rotate(double angleInDegree, IntPoint pole, boolean flipStyleRotateFirst) {
    if (angleInDegree == 0) {
      return;
    }
    double turnAngle = angleInDegree;
    if (flipStyleRotateFirst && !this.placedOnFront()) {
      // take care of the order of mirroring and rotating on the back side of the board
      turnAngle = 360 - angleInDegree;
    }
    this.rotationInDegree = this.rotationInDegree + turnAngle;
    while (this.rotationInDegree >= 360) {
      this.rotationInDegree -= 360;
    }
    while (this.rotationInDegree < 0) {
      this.rotationInDegree += 360;
    }
    if (location != null) {
      this.location =
          this.location.toFloat().rotate(Math.toRadians(angleInDegree), pole.toFloat()).round();
    }
  }

  /**
   * Changes the placement side of this component and mirrors it at the vertical line through pole.
   */
  public void changeSide(IntPoint pole) {
    this.onFront = !this.onFront;
    this.location = this.location.mirrorVertical(pole);
  }

  /**
   * Compares 2 components by name. Useful for example to display components in alphabetic order.
   */
  @Override
  public int compareTo(Object other) {
    if (other instanceof Component component) {
      return this.name.compareToIgnoreCase(component.name);
    }
    return 1;
  }

  public String getPartNumber() {
    return this.partNumber;
  }

  /** Creates a copy of this component. */
  @Override
  public Component clone() {
    Component result =
        new Component(
            name,
            location,
            rotationInDegree,
            onFront,
            libPackageFront,
            libPackageBack,
            id,
            positionFixed,
            partNumber);
    result.logicalPart = this.logicalPart;
    return result;
  }

  @Override
  public String toString() {
    return this.name;
  }

  /** Returns information for pin swap and gate swap, if != null. */
  public LogicalPart getLogicalPart() {
    return this.logicalPart;
  }

  /** Sets the information for pin swap and gate swap. */
  public void setLogicalPart(LogicalPart logicalPart) {
    this.logicalPart = logicalPart;
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("component") + " ");
    printer.appendBold(this.name);
    if (this.location != null) {
      printer.append(" " + tm.getText("at") + " ");
      printer.append(this.location.toFloat());

      printer.append(", " + tm.getText("rotation") + " ");
      printer.appendWithoutTransforming(rotationInDegree);

      if (this.onFront) {
        printer.append(", " + tm.getText("front"));
      } else {
        printer.append(", " + tm.getText("back"));
      }
    } else {
      printer.append(" " + tm.getText("not_yet_placed"));
    }
    printer.append(", " + tm.getText("package"));
    Package libPackage = this.getPackage();
    printer.append(libPackage.name, tm.getText("package_info"), libPackage);
    if (this.logicalPart != null) {
      printer.append(", " + tm.getText("logicalPart") + " ");
      printer.append(this.logicalPart.name, tm.getText("logical_part_info"), this.logicalPart);
    }
    printer.newline();
  }

  /** Returns the library package of this component. */
  public Package getPackage() {
    Package result;
    if (this.onFront) {
      result = libPackageFront;
    } else {
      result = libPackageBack;
    }
    return result;
  }
}
````

## `java/app/freerouting/board/model/structure/Components.java`

````java
package app.freerouting.board.model.structure;

import app.freerouting.board.state.BoardObservers;
import app.freerouting.core.library.Package;
import app.freerouting.datastructures.UndoableObjects;
import app.freerouting.geometry.planar.IntPoint;
import app.freerouting.geometry.planar.Point;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.util.Iterator;
import java.util.Vector;

/** Contains the lists of components on the board. */
public class Components implements Serializable {

  private final UndoableObjects undoList = new UndoableObjects();
  private final Vector<Component> componentArr = new Vector<>();

  /**
   * If true, components on the back side are rotated before mirroring, else they are mirrored
   * before rotating.
   */
  private boolean flipStyleRotateFirst;

  /**
   * Inserts a component into the list. The items of the component have to be inserted separately
   * into the board. If onFront is false, the component will be placed on the back side, and
   * packageBack is used instead of packageFront.
   */
  public Component add(
      String name,
      Point location,
      double rotationInDegree,
      boolean onFront,
      Package packageFront,
      Package packageBack,
      boolean positionFixed,
      String partNumber) {

    Component newComponent =
        new Component(
            name,
            location,
            rotationInDegree,
            onFront,
            packageFront,
            packageBack,
            componentArr.size() + 1,
            positionFixed,
            partNumber);
    componentArr.add(newComponent);
    undoList.insert(newComponent);
    return newComponent;
  }

  /**
   * Adds a component to this object. The items of the component have to be inserted separately into
   * the board. If onFront is false, the component will be placed on the back side. The component
   * name is generated internally.
   */
  public Component add(Point location, double rotation, boolean onFront, Package componentPackage) {
    String componentName = "Component#" + (componentArr.size() + 1);
    return add(
        componentName,
        location,
        rotation,
        onFront,
        componentPackage,
        componentPackage,
        false,
        null);
  }

  /** Returns the component with the input name or null, if no such component exists. */
  public Component get(String name) {
    for (Component current : componentArr) {
      if (current.name.equals(name)) {
        return current;
      }
    }
    return null;
  }

  /**
   * Returns the component with the input component ID or null, if no such component exists.
   * Component IDs are from 1 to component count.
   */
  public Component get(int componentId) {
    Component result = componentArr.elementAt(componentId - 1);
    if (result != null && result.id != componentId) {
      FRLogger.warn("Components.get: inconsistent component ID");
    }
    return result;
  }

  /** Count. */
  public int count() {
    return componentArr.size();
  }

  public Iterable<Component> getAll() {
    return componentArr;
  }

  /** Generates a snapshot for the undo algorithm. */
  public void generateSnapshot() {
    this.undoList.generateSnapshot();
  }

  /**
   * Restores the situation at the previous snapshot. Returns false, if no more undo is possible.
   */
  public boolean undo(BoardObservers observers) {
    if (!this.undoList.undo(null, null)) {
      return false;
    }
    restoreComponentArrFromUndoList(observers);
    return true;
  }

  /** Restores the situation before the last undo. Returns false, if no more redo is possible. */
  public boolean redo(BoardObservers observers) {
    if (!this.undoList.redo(null, null)) {
      return false;
    }
    restoreComponentArrFromUndoList(observers);
    return true;
  }

  /*
   * Restore the components in componentArr from the undo list.
   */
  private void restoreComponentArrFromUndoList(BoardObservers observers) {
    Iterator<UndoableObjects.UndoableObjectNode> it = this.undoList.startReadObject();
    for (; ; ) {
      Component currentComponent = (Component) this.undoList.readObject(it);
      if (currentComponent == null) {
        break;
      }
      this.componentArr.setElementAt(currentComponent, currentComponent.id - 1);

      if (observers != null) {
        observers.notifyMoved(currentComponent);
      }
    }
  }

  /**
   * Moves the component with ID componentId. Works contrary to Component.translate_by with the undo
   * algorithm of the board.
   */
  public void move(int componentId, app.freerouting.geometry.planar.Vector vector) {
    Component currentComponent = this.get(componentId);
    this.undoList.saveForUndo(currentComponent);
    currentComponent.translateBy(vector);
  }

  /**
   * Turns the component with ID componentId by factor times 90 degree around pole. Works contrary
   * to Component.turn_90_degree with the undo algorithm of the board.
   */
  public void turn90Degree(int componentId, int factor, IntPoint pole) {
    Component currentComponent = this.get(componentId);
    this.undoList.saveForUndo(currentComponent);
    currentComponent.turn90Degree(factor, pole);
  }

  /**
   * Rotates the component with ID componentId by rotationInDegree around pole. Works contrary to
   * Component.rotate with the undo algorithm of the board.
   */
  public void rotate(int componentId, double rotationInDegree, IntPoint pole) {
    Component currentComponent = this.get(componentId);
    this.undoList.saveForUndo(currentComponent);
    currentComponent.rotate(rotationInDegree, pole, flipStyleRotateFirst);
  }

  /**
   * Changes the placement side of the component with ID componentId and mirrors it at the vertical
   * line through pole. Works contrary to Component.change_side the undo algorithm of the board.
   */
  public void changeSide(int componentId, IntPoint pole) {
    Component currentComponent = this.get(componentId);
    this.undoList.saveForUndo(currentComponent);
    currentComponent.changeSide(pole);
  }

  /**
   * If true, components on the back side are rotated before mirroring, else they are mirrored
   * before rotating.
   */
  public boolean getFlipStyleRotateFirst() {
    return flipStyleRotateFirst;
  }

  /**
   * If true, components on the back side are rotated before mirroring, else they are mirrored
   * before rotating.
   */
  public void setFlipStyleRotateFirst(boolean value) {
    flipStyleRotateFirst = value;
  }
}
````

## `java/app/freerouting/io/specctra/parser/Component.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.model.items.ObstacleArea;
import app.freerouting.board.model.items.Pin;
import app.freerouting.core.library.Package;
import app.freerouting.datastructures.UndoableObjects;
import app.freerouting.logger.FRLogger;
import java.io.IOException;
import java.util.Iterator;
import java.util.Map;
import java.util.TreeMap;

/** Handles the placement data of a library component. */
@SuppressWarnings({
  "checkstyle:MissingJavadocMethod",
  "checkstyle:MissingJavadocType",
  "checkstyle:OverloadMethodsDeclarationOrder"
})
public class Component extends ScopeKeyword {

  /** Creates a new instance of Component. */
  public Component() {
    super("component");
  }

  /** Used also when reading a session file. */
  public static ComponentPlacement readScope(IJFlexScanner scanner) throws IOException {
    Object nextToken = scanner.nextToken();
    if (!(nextToken instanceof String name)) {
      FRLogger.warn(
          "Component.read_scope: component name expected at '"
              + scanner.getScopeIdentifier()
              + "'");
      return null;
    }
    ComponentPlacement componentPlacement = new ComponentPlacement(name);
    Object prevToken = nextToken;
    nextToken = scanner.nextToken();
    while (nextToken != CLOSED_BRACKET && nextToken != null) {
      if (prevToken == OPEN_BRACKET && nextToken == PLACE) {
        ComponentPlacement.ComponentLocation nextLocation = readPlaceScope(scanner);
        if (nextLocation != null) {
          componentPlacement.locations.add(nextLocation);
        } else {
          return null;
        }
      }
      prevToken = nextToken;
      nextToken = scanner.nextToken();
    }
    return componentPlacement;
  }

  public static void writeScope(
      WriteScopeParameter scopeParameter, app.freerouting.board.model.structure.Component component)
      throws IOException {
    scopeParameter.file.startScope();
    scopeParameter.file.write("place ");
    scopeParameter.file.newLine();
    scopeParameter.identifierType.write(component.name, scopeParameter.file);
    if (component.isPlaced()) {
      double[] coor =
          scopeParameter.coordinateTransform.boardToDsn(component.getLocation().toFloat());
      for (int i = 0; i < coor.length; i++) {
        scopeParameter.file.write(" ");
        scopeParameter.file.write(String.valueOf(coor[i]));
      }
      if (component.placedOnFront()) {
        scopeParameter.file.write(" front ");
      } else {
        scopeParameter.file.write(" back ");
      }
      int rotation = (int) Math.round(component.getRotationInDegree());
      scopeParameter.file.write(String.valueOf(rotation));
    }
    if (component.positionFixed) {
      scopeParameter.file.newLine();
      scopeParameter.file.write(" (lock_type position)");
    }
    int pinCount = component.getPackage().pinCount();
    for (int i = 0; i < pinCount; i++) {
      writePinInfo(scopeParameter, component, i);
    }
    writeKeepoutInfos(scopeParameter, component);
    scopeParameter.file.endScope();
  }

  private static void writePinInfo(
      WriteScopeParameter scopeParameter,
      app.freerouting.board.model.structure.Component component,
      int pinIndex)
      throws IOException {
    if (!component.isPlaced()) {
      return;
    }
    Package.Pin packagePin = component.getPackage().getPin(pinIndex);
    if (packagePin == null) {
      FRLogger.warn("Component.write_pin_info: package pin not found at '" + component.name + "'");
      return;
    }
    Pin componentPin = scopeParameter.board.getPin(component.id, pinIndex);
    if (componentPin == null) {
      FRLogger.warn(
          "Component.write_pin_info: component pin not found at '" + component.name + "'");
      return;
    }
    String clClassName =
        scopeParameter.board.rules.clearanceMatrix.getName(componentPin.clearanceClassIndex());
    if (clClassName == null) {
      FRLogger.warn(
          "Component.write_pin_info: clearance class  name not found at '" + component.name + "'");
      return;
    }
    scopeParameter.file.newLine();
    scopeParameter.file.write("(pin ");
    scopeParameter.identifierType.write(packagePin.name, scopeParameter.file);
    scopeParameter.file.write(" (clearance_class ");
    scopeParameter.identifierType.write(clClassName, scopeParameter.file);
    scopeParameter.file.write("))");
  }

  private static void writeKeepoutInfos(
      WriteScopeParameter scopeParameter, app.freerouting.board.model.structure.Component component)
      throws IOException {
    if (!component.isPlaced()) {
      return;
    }
    Package.Keepout[] currentKeepoutArr;
    String keepoutType;
    for (int j = 0; j < 3; j++) {
      if (j == 0) {
        currentKeepoutArr = component.getPackage().keepouts;
        keepoutType = "(keepout ";
      } else if (j == 1) {
        currentKeepoutArr = component.getPackage().viaKeepouts;
        keepoutType = "(via_keepout ";
      } else {
        currentKeepoutArr = component.getPackage().placeKeepoutArr;
        keepoutType = "(place_keepout ";
      }
      for (int i = 0; i < currentKeepoutArr.length; i++) {
        Package.Keepout currentKeepout = currentKeepoutArr[i];
        ObstacleArea currentObstacleArea =
            getKeepout(scopeParameter.board, component.id, currentKeepout.name);
        if (currentObstacleArea == null || currentObstacleArea.clearanceClassIndex() == 0) {
          continue;
        }
        String clClassName =
            scopeParameter.board.rules.clearanceMatrix.getName(
                currentObstacleArea.clearanceClassIndex());
        if (clClassName == null) {
          FRLogger.warn(
              "Component.write_keepout_infos: clearance class name not found at '"
                  + component.name
                  + "'");
          return;
        }
        scopeParameter.file.newLine();
        scopeParameter.file.write(keepoutType);
        scopeParameter.identifierType.write(currentKeepout.name, scopeParameter.file);
        scopeParameter.file.write(" (clearance_class ");
        scopeParameter.identifierType.write(clClassName, scopeParameter.file);
        scopeParameter.file.write("))");
      }
    }
  }

  private static ObstacleArea getKeepout(BasicBoard board, int componentId, String name) {
    Iterator<UndoableObjects.UndoableObjectNode> it = board.itemList.startReadObject();
    for (; ; ) {
      Item currentItem = (Item) board.itemList.readObject(it);
      if (currentItem == null) {
        break;
      }
      if (currentItem.getComponentId() == componentId
          && currentItem instanceof ObstacleArea currentArea) {
        if (currentArea.name != null && currentArea.name.equals(name)) {
          return currentArea;
        }
      }
    }
    return null;
  }

  private static ComponentPlacement.ComponentLocation readPlaceScope(IJFlexScanner scanner) {
    try {
      Map<String, ComponentPlacement.ItemClearanceInfo> pinInfos = new TreeMap<>();
      Map<String, ComponentPlacement.ItemClearanceInfo> keepoutInfos = new TreeMap<>();
      Map<String, ComponentPlacement.ItemClearanceInfo> viaKeepoutInfos = new TreeMap<>();
      Map<String, ComponentPlacement.ItemClearanceInfo> placeKeepoutInfos = new TreeMap<>();

      String name = scanner.nextString(true);

      Object nextToken;
      double[] location = new double[2];
      for (int i = 0; i < 2; i++) {
        nextToken = scanner.nextToken();
        if (nextToken instanceof Double double1) {
          location[i] = double1;
        } else if (nextToken instanceof Integer integer) {
          location[i] = integer;
        } else if (nextToken == CLOSED_BRACKET) {
          // component is not yet placed
          return new ComponentPlacement.ComponentLocation(
              name,
              null,
              true,
              0,
              false,
              pinInfos,
              keepoutInfos,
              viaKeepoutInfos,
              placeKeepoutInfos,
              null);
        } else {
          FRLogger.warn(
              "Component.read_place_scope: Double was expected as the second and third "
                  + "parameter of the component/place command at '"
                  + scanner.getScopeIdentifier()
                  + "'");
          return null;
        }
      }

      nextToken = scanner.nextToken();
      boolean isFront = true;
      if (nextToken == BACK) {
        isFront = false;
      } else if (nextToken != FRONT) {
        FRLogger.warn(
            "Component.read_place_scope: Keyword.FRONT expected at '"
                + scanner.getScopeIdentifier()
                + "'");
      }
      double rotation;
      nextToken = scanner.nextToken();
      if (nextToken instanceof Double double1) {
        rotation = double1;
      } else if (nextToken instanceof Integer integer) {
        rotation = integer;
      } else {
        FRLogger.warn(
            "Component.read_place_scope: number expected at '"
                + scanner.getScopeIdentifier()
                + "'");
        return null;
      }
      boolean positionFixed = false;
      String partNumber = null;
      nextToken = scanner.nextToken();
      while (nextToken == OPEN_BRACKET) {
        nextToken = scanner.nextToken();
        if (nextToken == LOCK_TYPE) {
          positionFixed = readLockType(scanner);
        } else if (nextToken == PIN) {
          ComponentPlacement.ItemClearanceInfo currentPinInfo = readItemClearanceInfo(scanner);
          if (currentPinInfo == null) {
            return null;
          }
          pinInfos.put(currentPinInfo.name, currentPinInfo);
        } else if (nextToken == KEEPOUT) {
          ComponentPlacement.ItemClearanceInfo currentKeepoutInfo = readItemClearanceInfo(scanner);
          if (currentKeepoutInfo == null) {
            return null;
          }
          keepoutInfos.put(currentKeepoutInfo.name, currentKeepoutInfo);
        } else if (nextToken == VIA_KEEPOUT) {
          ComponentPlacement.ItemClearanceInfo currentKeepoutInfo = readItemClearanceInfo(scanner);
          if (currentKeepoutInfo == null) {
            return null;
          }
          viaKeepoutInfos.put(currentKeepoutInfo.name, currentKeepoutInfo);
        } else if (nextToken == PLACE_KEEPOUT) {
          ComponentPlacement.ItemClearanceInfo currentKeepoutInfo = readItemClearanceInfo(scanner);
          if (currentKeepoutInfo == null) {
            return null;
          }
          placeKeepoutInfos.put(currentKeepoutInfo.name, currentKeepoutInfo);
        } else if (nextToken == Keyword.PN
            || (nextToken instanceof String && "PN".equalsIgnoreCase((String) nextToken))) {
          partNumber = DsnFile.readStringScope(scanner);
        } else {
          skipScope(scanner);
        }
        nextToken = scanner.nextToken();
      }
      if (nextToken != CLOSED_BRACKET) {
        FRLogger.warn(
            "Component.read_place_scope: ) expected at '" + scanner.getScopeIdentifier() + "'");
        return null;
      }
      return new ComponentPlacement.ComponentLocation(
          name,
          location,
          isFront,
          rotation,
          positionFixed,
          pinInfos,
          keepoutInfos,
          viaKeepoutInfos,
          placeKeepoutInfos,
          partNumber);
    } catch (IOException e) {
      FRLogger.error("Component.read_scope: IO error scanning file", e);
      return null;
    }
  }

  private static ComponentPlacement.ItemClearanceInfo readItemClearanceInfo(IJFlexScanner scanner)
      throws IOException {
    scanner.yybegin(SpecctraDsnStreamReader.NAME);
    Object nextToken = scanner.nextToken();
    if (!(nextToken instanceof String name)) {
      FRLogger.warn(
          "Component.read_item_clearance_info: String expected at '"
              + scanner.getScopeIdentifier()
              + "'");
      return null;
    }
    String clClassName = null;
    nextToken = scanner.nextToken();
    while (nextToken == OPEN_BRACKET) {
      nextToken = scanner.nextToken();
      if (nextToken == CLEARANCE_CLASS
          || (nextToken instanceof String s
              && ("clearance_class".equalsIgnoreCase(s) || "clearanceClass".equalsIgnoreCase(s)))) {
        clClassName = DsnFile.readStringScope(scanner);
      } else {
        skipScope(scanner);
      }
      nextToken = scanner.nextToken();
    }
    if (nextToken != CLOSED_BRACKET) {
      FRLogger.warn(
          "Component.read_item_clearance_info: ) expected at '"
              + scanner.getScopeIdentifier()
              + "'");
      return null;
    }
    if (clClassName == null) {
      FRLogger.warn(
          "Component.read_item_clearance_info: clearance class name not found at '"
              + scanner.getScopeIdentifier()
              + "'");
      return null;
    }
    return new ComponentPlacement.ItemClearanceInfo(name, clClassName);
  }

  private static boolean readLockType(IJFlexScanner scanner) throws IOException {
    boolean result = false;
    for (; ; ) {
      Object nextToken = scanner.nextToken();
      if (nextToken == CLOSED_BRACKET) {
        break;
      }
      if (nextToken == POSITION) {
        result = true;
      }
    }
    return result;
  }

  /** Overwrites the function read_scope in ScopeKeyword. */
  @Override
  public boolean readScope(ReadScopeParameter scopeParameter) {
    try {
      ComponentPlacement componentPlacement = readScope(scopeParameter.scanner);
      if (componentPlacement == null) {
        return false;
      }
      scopeParameter.placementList.add(componentPlacement);
    } catch (IOException e) {
      FRLogger.error("Component.read_scope: IO error scanning file", e);
      return false;
    }
    return true;
  }
}
````
