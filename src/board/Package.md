# Java source for `Package`
Reference Java files for `src/board/Package.h`, `src/board/Package.cpp`:

## `java/app/freerouting/core/library/Package.java`

````java
package app.freerouting.core.library;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.board.model.items.Pin;
import app.freerouting.geometry.planar.Area;
import app.freerouting.geometry.planar.Shape;
import app.freerouting.geometry.planar.Vector;
import app.freerouting.logger.FRLogger;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Locale;

/**
 * Component package templates describing the padstacks and relative locations of the package pins,
 * and optional other stuff like an outline package keepouts.
 */
public class Package implements Comparable<Package>, ItemInfoPrinter.Printable, Serializable {

  /** The name of the package. */
  public final String name;

  /** Internally generated package ID. */
  public final int id;

  /** The outline of the component, which may be null. */
  public final Shape[] outline;

  public final double[] outlineWidths;
  public final boolean[] outlineIsClosed;
  public final Keepout[] keepouts;
  public final Keepout[] viaKeepouts;
  public final Keepout[] placeKeepoutArr;

  /** If false, the package is placed on the back side of the board. */
  public final boolean isFront;

  /** The array of pins of this padstack. */
  private final Pin[] pins;

  private final Packages packageList;

  /** Creates a new instance of Package. The package list contains this package. */
  public Package(
      String name,
      int id,
      Pin[] pins,
      Shape[] outline,
      double[] outlineWidths,
      boolean[] outlineIsClosed,
      Keepout[] keepouts,
      Keepout[] viaKeepouts,
      Keepout[] placeKeepoutArr,
      boolean isFront,
      Packages packageList) {
    this.name = name;
    this.id = id;
    this.pins = pins;
    this.outline = outline;
    this.outlineWidths = outlineWidths;
    this.outlineIsClosed = outlineIsClosed;
    this.keepouts = keepouts;
    this.viaKeepouts = viaKeepouts;
    this.placeKeepoutArr = placeKeepoutArr;
    this.isFront = isFront;
    this.packageList = packageList;
  }

  /** Compares 2 packages by name. Useful for example to display packages in alphabetic order. */
  @Override
  public int compareTo(Package other) {
    return this.name.compareToIgnoreCase(other.name);
  }

  /** Returns the pin with the input index from this package. */
  public Pin getPin(int pinIndex) {
    if (pinIndex < 0 || pinIndex >= pins.length) {
      FRLogger.warn("Package.getPin: pinIndex out of range");
      return null;
    }
    return pins[pinIndex];
  }

  /**
   * Returns the pin number of the pin with the input name from this package, or -1, if no such pin
   * exists Pin numbers are from 0 to pinCount - 1.
   */
  public int getPinIndex(String name) {
    for (int i = 0; i < pins.length; i++) {
      if (pins[i].name.equals(name)) {
        return i;
      }
    }
    return -1;
  }

  /** Returns the pin count of this package. */
  public int pinCount() {
    return pins.length;
  }

  @Override
  public String toString() {
    return this.name;
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("package") + " ");
    printer.appendBold(this.name);
    for (int i = 0; i < this.pins.length; i++) {
      Pin currentPin = this.pins[i];
      printer.newline();
      printer.indent();
      printer.append(tm.getText("pin") + " ");
      printer.append(currentPin.name);
      printer.append(", " + tm.getText("padstack") + " ");
      Padstack currentPadstack = this.packageList.padstackList.get(currentPin.padstackId);
      printer.append(currentPadstack.name, tm.getText("padstack_info"), currentPadstack);
      printer.append(" " + tm.getText("at") + " ");
      printer.append(currentPin.relativeLocation.toFloat());
      printer.append(", " + tm.getText("rotation") + " ");
      printer.appendWithoutTransforming(currentPin.rotationInDegree);
    }
    printer.newline();
  }

  /** Describes a pin padstack of a package. */
  public static class Pin implements Serializable {

    /** The name of the pin. */
    public final String name;

    /** The ID of the padstack mask of the pin. */
    public final int padstackId;

    /** The location of the pin relative to its package. */
    public final Vector relativeLocation;

    /** The rotation of the pin padstack. */
    public final double rotationInDegree;

    /** Creates a new package pin with the input coordinates relative to the package location. */
    public Pin(String name, int padstackId, Vector relativeLocation, double rotationInDegree) {
      this.name = name;
      this.padstackId = padstackId;
      this.relativeLocation = relativeLocation;
      this.rotationInDegree = rotationInDegree;
    }
  }

  /** Describes a named keepout belonging to a package. */
  public static class Keepout implements Serializable {

    public final String name;
    public final Area area;
    public final int layer;

    /** Creates a keepout with its area and layer. */
    public Keepout(String name, Area area, int layer) {
      this.name = name;
      this.area = area;
      this.layer = layer;
    }
  }
}
````

## `java/app/freerouting/core/library/Packages.java`

````java
package app.freerouting.core.library;

import app.freerouting.geometry.planar.Shape;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.util.Vector;

/** Describes a library of component packages. */
public class Packages implements Serializable {

  final Padstacks padstackList;

  /** The array of packages in this object. */
  private final Vector<Package> packages = new Vector<>();

  /**
   * Creates a new instance of Packages. padstackList is the list of padstacks used for the pins of
   * the packages in this data structure.
   */
  public Packages(Padstacks padstackList) {
    this.padstackList = padstackList;
  }

  /**
   * Returns the package with the input name and the input side or null, if no such package exists.
   */
  public Package get(String name, boolean isFront) {
    if (name == null) {
      return null;
    }
    Package otherSidePackage = null;
    for (Package currentPackage : packages) {
      if (currentPackage != null && currentPackage.name.equalsIgnoreCase(name)) {
        if (currentPackage.isFront == isFront) {
          return currentPackage;
        }
        otherSidePackage = currentPackage;
      }
    }
    String baseName = name.replaceAll("::\\d+$", "");
    if (!baseName.equalsIgnoreCase(name)) {
      for (Package currentPackage : packages) {
        if (currentPackage != null && currentPackage.name.equalsIgnoreCase(baseName)) {
          if (currentPackage.isFront == isFront) {
            return currentPackage;
          }
          otherSidePackage = currentPackage;
        }
      }
    }
    return otherSidePackage;
  }

  /** Returns the package with the specified ID. Package IDs start at 1. */
  public Package get(int packageId) {
    Package result = packages.elementAt(packageId - 1);
    if (result != null && result.id != packageId) {
      FRLogger.warn("Packages.get: inconsistent package ID");
    }
    return result;
  }

  /** Returns the count of packages in this object. */
  public int count() {
    return packages.size();
  }

  /** Appends a new package with the specified data to this object. */
  public Package add(
      String name,
      Package.Pin[] pins,
      Shape[] outline,
      double[] outlineWidths,
      boolean[] outlineIsClosed,
      Package.Keepout[] keepouts,
      Package.Keepout[] viaKeepouts,
      Package.Keepout[] placeKeepoutArr,
      boolean isFront) {
    Package newPackage =
        new Package(
            name,
            packages.size() + 1,
            pins,
            outline,
            outlineWidths,
            outlineIsClosed,
            keepouts,
            viaKeepouts,
            placeKeepoutArr,
            isFront,
            this);
    packages.add(newPackage);
    return newPackage;
  }

  /** Appends a new package with the specified pins. The package name is generated internally. */
  public Package add(Package.Pin[] pins) {
    String packageName = "Package#" + (packages.size() + 1);

    return add(
        packageName,
        pins,
        null,
        null,
        null,
        new Package.Keepout[0],
        new Package.Keepout[0],
        new Package.Keepout[0],
        true);
  }
}
````

## `java/app/freerouting/io/specctra/parser/Package.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.board.model.items.Item;
import app.freerouting.core.library.Padstack;
import app.freerouting.logger.FRLogger;
import java.io.IOException;
import java.util.Collection;
import java.util.Iterator;
import java.util.LinkedList;

/** Class for reading and writing package scopes from dsn-files. */
@SuppressWarnings({
  "checkstyle:MissingJavadocMethod",
  "checkstyle:MissingJavadocType",
  "checkstyle:VariableDeclarationUsageDistance"
})
public class Package {

  public final String name;

  /** List of objects of type PinInfo. */
  public final PinInfo[] pinInfoArr;

  /** The outline of the package. */
  public final Collection<Shape> outline;

  /** Collection of keepoouts belonging to this package. */
  public final Collection<Shape.ReadAreaScopeResult> keepouts;

  /** Collection of via keepoouts belonging to this package. */
  public final Collection<Shape.ReadAreaScopeResult> viaKeepouts;

  /** Collection of place keepoouts belonging to this package. */
  public final Collection<Shape.ReadAreaScopeResult> placeKeepouts;

  /** If false, the package is placed on the back side of the board. */
  public final boolean isFront;

  /** Creates a new instance of Package. */
  public Package(
      String name,
      PinInfo[] pinInfoArr,
      Collection<Shape> outline,
      Collection<Shape.ReadAreaScopeResult> keepouts,
      Collection<Shape.ReadAreaScopeResult> viaKeepouts,
      Collection<Shape.ReadAreaScopeResult> placeKeepouts,
      boolean isFront) {
    this.name = name;
    this.pinInfoArr = pinInfoArr;
    this.outline = outline;
    this.keepouts = keepouts;
    this.viaKeepouts = viaKeepouts;
    this.placeKeepouts = placeKeepouts;
    this.isFront = isFront;
  }

  public static Package readScope(IJFlexScanner scanner, LayerStructure layerStructure) {
    try {
      boolean isFront = true;
      Collection<Shape> outline = new LinkedList<>();
      Collection<Shape.ReadAreaScopeResult> keepouts = new LinkedList<>();
      Collection<Shape.ReadAreaScopeResult> viaKeepouts = new LinkedList<>();
      Collection<Shape.ReadAreaScopeResult> placeKeepouts = new LinkedList<>();
      Object nextToken = scanner.nextToken();
      if (!(nextToken instanceof String packageName)) {
        FRLogger.warn(
            "Package.read_scope: String expected at '" + scanner.getScopeIdentifier() + "'");
        return null;
      }
      scanner.setScopeIdentifier(packageName);
      Collection<PinInfo> pinInfoList = new LinkedList<>();
      for (; ; ) {
        Object prevToken = nextToken;
        nextToken = scanner.nextToken();

        if (nextToken == null) {
          FRLogger.warn(
              "Package.read_scope: unexpected end of file at '"
                  + scanner.getScopeIdentifier()
                  + "'");
          return null;
        }
        if (nextToken == Keyword.CLOSED_BRACKET) {
          // end of scope
          break;
        }
        if (prevToken == Keyword.OPEN_BRACKET) {
          if (nextToken == Keyword.PIN) {
            PinInfo nextPin = readPinInfo(scanner);
            if (nextPin == null) {
              return null;
            }
            pinInfoList.add(nextPin);
          } else if (nextToken == Keyword.SIDE) {
            isFront = readPlacementSide(scanner);
          } else if (nextToken == Keyword.OUTLINE) {
            Shape currentShape = Shape.readScope(scanner, layerStructure);
            if (currentShape != null) {
              outline.add(currentShape);
            }
            // overread closing bracket
            nextToken = scanner.nextToken();
            if (nextToken != Keyword.CLOSED_BRACKET) {
              FRLogger.warn(
                  "Package.read_scope: closed bracket expected at '"
                      + scanner.getScopeIdentifier()
                      + "'");
              return null;
            }
          } else if (nextToken == Keyword.KEEPOUT) {
            Shape.ReadAreaScopeResult keepoutArea =
                Shape.readAreaScope(scanner, layerStructure, false);
            if (keepoutArea != null) {
              keepouts.add(keepoutArea);
            } else {
              FRLogger.error(
                  "Package.read_scope: could not read keepout area of package '"
                      + packageName
                      + "'",
                  null);
            }
          } else if (nextToken == Keyword.VIA_KEEPOUT) {
            Shape.ReadAreaScopeResult keepoutArea =
                Shape.readAreaScope(scanner, layerStructure, false);
            if (keepoutArea != null) {
              viaKeepouts.add(keepoutArea);
            }
          } else if (nextToken == Keyword.PLACE_KEEPOUT) {
            Shape.ReadAreaScopeResult keepoutArea =
                Shape.readAreaScope(scanner, layerStructure, false);
            if (keepoutArea != null) {
              placeKeepouts.add(keepoutArea);
            }
          } else {
            ScopeKeyword.skipScope(scanner);
          }
        }
      }
      PinInfo[] pinInfoArr = new PinInfo[pinInfoList.size()];
      Iterator<PinInfo> it = pinInfoList.iterator();
      for (int i = 0; i < pinInfoArr.length; i++) {
        pinInfoArr[i] = it.next();
      }
      return new Package(
          packageName, pinInfoArr, outline, keepouts, viaKeepouts, placeKeepouts, isFront);
    } catch (IOException e) {
      FRLogger.error("Package.read_scope: IO error scanning file", e);
      return null;
    }
  }

  public static void writeScope(
      WriteScopeParameter scopeParameter, app.freerouting.core.library.Package boardPackage)
      throws IOException {
    scopeParameter.file.startScope();
    scopeParameter.file.write("image ");
    scopeParameter.identifierType.write(boardPackage.name, scopeParameter.file);
    // write the placement side of the package
    scopeParameter.file.newLine();
    scopeParameter.file.write("(side ");
    if (boardPackage.isFront) {
      scopeParameter.file.write("front)");
    } else {
      scopeParameter.file.write("back)");
    }
    // write the pins of the package
    for (int i = 0; i < boardPackage.pinCount(); i++) {
      app.freerouting.core.library.Package.Pin currentPin = boardPackage.getPin(i);
      scopeParameter.file.newLine();
      scopeParameter.file.write("(pin ");
      Padstack currentPadstack = scopeParameter.board.library.padstacks.get(currentPin.padstackId);
      scopeParameter.identifierType.write(currentPadstack.name, scopeParameter.file);
      scopeParameter.file.write(" ");
      scopeParameter.identifierType.write(currentPin.name, scopeParameter.file);
      double[] relCoor = scopeParameter.coordinateTransform.boardToDsn(currentPin.relativeLocation);
      for (int j = 0; j < relCoor.length; j++) {
        scopeParameter.file.write(" ");
        scopeParameter.file.write(String.valueOf(relCoor[j]));
      }
      int rotation = (int) Math.round(currentPin.rotationInDegree);
      if (rotation != 0) {
        scopeParameter.file.write("(rotate ");
        scopeParameter.file.write(String.valueOf(rotation));
        scopeParameter.file.write(")");
      }
      scopeParameter.file.write(")");
    }
    // write the keepouts belonging to  the package.
    for (int i = 0; i < boardPackage.keepouts.length; i++) {
      writePackageKeepout(boardPackage.keepouts[i], scopeParameter, false);
    }
    for (int i = 0; i < boardPackage.viaKeepouts.length; i++) {
      writePackageKeepout(boardPackage.viaKeepouts[i], scopeParameter, true);
    }
    // write the package outline.
    if (boardPackage.outline != null) {
      for (int i = 0; i < boardPackage.outline.length; i++) {
        scopeParameter.file.startScope();
        scopeParameter.file.write("outline");
        Shape currentOutline =
            scopeParameter.coordinateTransform.boardToDsnRel(boardPackage.outline[i], Layer.SIGNAL);
        currentOutline.writeScope(scopeParameter.file, scopeParameter.identifierType);
        scopeParameter.file.endScope();
      }
    }
    scopeParameter.file.endScope();
  }

  private static void writePackageKeepout(
      app.freerouting.core.library.Package.Keepout keepout,
      WriteScopeParameter scopeParameter,
      boolean isViaKeepout)
      throws IOException {
    Layer keepoutLayer;
    if (keepout.layer >= 0) {
      app.freerouting.board.model.structure.Layer boardLayer =
          scopeParameter.board.layerStructure.layers[keepout.layer];
      keepoutLayer = new Layer(boardLayer.name, keepout.layer, boardLayer.isSignal);
    } else {
      keepoutLayer = Layer.SIGNAL;
    }
    app.freerouting.geometry.planar.Shape boundaryShape;
    app.freerouting.geometry.planar.Shape[] holes;
    if (keepout.area instanceof app.freerouting.geometry.planar.Shape shape) {
      boundaryShape = shape;
      holes = new app.freerouting.geometry.planar.Shape[0];
    } else {
      boundaryShape = keepout.area.getBorder();
      holes = keepout.area.getHoles();
    }
    scopeParameter.file.startScope();
    if (isViaKeepout) {
      scopeParameter.file.write("via_keepout");
    } else {
      scopeParameter.file.write("keepout");
    }
    Shape dsnShape = scopeParameter.coordinateTransform.boardToDsn(boundaryShape, keepoutLayer);
    if (dsnShape != null) {
      dsnShape.writeScope(scopeParameter.file, scopeParameter.identifierType);
    }
    for (int j = 0; j < holes.length; j++) {
      Shape dsnHole = scopeParameter.coordinateTransform.boardToDsn(holes[j], keepoutLayer);
      dsnHole.writeHoleScope(scopeParameter.file, scopeParameter.identifierType);
    }
    scopeParameter.file.endScope();
  }

  /** Reads the information of a single pin in a package. */
  private static PinInfo readPinInfo(IJFlexScanner scanner) {
    try {
      // Read the padstack name.
      scanner.yybegin(SpecctraDsnStreamReader.NAME);
      Object nextToken = scanner.nextToken();
      if (!(nextToken instanceof String) && !(nextToken instanceof Integer)) {
        FRLogger.warn(
            "Package.read_pin_info: String or Integer expected at '"
                + scanner.getScopeIdentifier()
                + "'");
        return null;
      }
      final String padstackName = nextToken.toString();
      double rotation = 0;

      scanner.yybegin(
          SpecctraDsnStreamReader.NAME); // to be able to handle pin names starting with a digit.
      nextToken = scanner.nextToken();
      if (nextToken == Keyword.OPEN_BRACKET) {
        // read the padstack rotation
        nextToken = scanner.nextToken();
        if (nextToken == Keyword.ROTATE) {
          rotation = readRotation(scanner);
        } else {
          ScopeKeyword.skipScope(scanner);
        }
        scanner.yybegin(SpecctraDsnStreamReader.NAME);
        nextToken = scanner.nextToken();
      }
      // Read the pin name.
      if (!(nextToken instanceof String) && !(nextToken instanceof Integer)) {
        FRLogger.warn(
            "Package.read_pin_info: String or Integer expected at '"
                + scanner.getScopeIdentifier()
                + "'");
        return null;
      }
      String pinName = nextToken.toString();

      double[] pinCoor = new double[2];
      for (int i = 0; i < 2; i++) {
        nextToken = scanner.nextToken();
        if (nextToken instanceof Double double1) {
          pinCoor[i] = double1;
        } else if (nextToken instanceof Integer integer) {
          pinCoor[i] = integer;
        } else {
          FRLogger.warn(
              "Package.read_pin_info: number expected at '" + scanner.getScopeIdentifier() + "'");
          return null;
        }
      }
      // Handle scopes at the end of the pin scope.
      for (; ; ) {
        Object prevToken = nextToken;
        nextToken = scanner.nextToken();

        if (nextToken == null) {
          FRLogger.warn(
              "Package.read_pin_info: unexpected end of file at '"
                  + scanner.getScopeIdentifier()
                  + "'");
          return null;
        }
        if (nextToken == Keyword.CLOSED_BRACKET) {
          // end of scope
          break;
        }
        if (prevToken == Keyword.OPEN_BRACKET) {
          if (nextToken == Keyword.ROTATE) {
            rotation = readRotation(scanner);
          } else {
            ScopeKeyword.skipScope(scanner);
          }
        }
      }
      return new PinInfo(padstackName, pinName, pinCoor, rotation);
    } catch (IOException e) {
      FRLogger.error("Package.read_pin_info: IO error while scanning file", e);
      return null;
    }
  }

  private static double readRotation(IJFlexScanner scanner) {
    double result = 0;

    try {
      String nextString = scanner.nextString();
      result = Double.parseDouble(nextString);

      // Overread The closing bracket.
      Object nextToken = scanner.nextToken();
      if (nextToken != Keyword.CLOSED_BRACKET) {
        FRLogger.warn(
            "Package.read_rotation: closing bracket expected at '"
                + scanner.getScopeIdentifier()
                + "'");
      }
    } catch (IOException e) {
      FRLogger.error("Package.read_rotation: IO error while scanning file", e);
    }

    return result;
  }

  /** Writes the placements of package to a Specctra dsn-file. */
  public static void writePlacementScope(
      WriteScopeParameter scopeParameter, app.freerouting.core.library.Package boardPackage)
      throws IOException {
    Collection<Item> boardItems = scopeParameter.board.getItems();
    boolean componentFound = false;
    for (int i = 1; i <= scopeParameter.board.components.count(); i++) {
      app.freerouting.board.model.structure.Component currentComponent =
          scopeParameter.board.components.get(i);
      if (currentComponent.getPackage() == boardPackage) {
        // check, if not all items of the component are deleted
        boolean undeletedItemFound = false;
        for (Item currentItem : boardItems) {
          if (currentItem.getComponentId() == currentComponent.id) {
            undeletedItemFound = true;
            break;
          }
        }
        if (undeletedItemFound || !currentComponent.isPlaced()) {
          if (!componentFound) {
            // write the scope header
            scopeParameter.file.startScope();
            scopeParameter.file.write("component ");
            scopeParameter.identifierType.write(boardPackage.name, scopeParameter.file);
            componentFound = true;
          }
          Component.writeScope(scopeParameter, currentComponent);
        }
      }
    }
    if (componentFound) {
      scopeParameter.file.endScope();
    }
  }

  private static boolean readPlacementSide(IJFlexScanner scanner) throws IOException {
    Object nextToken = scanner.nextToken();
    boolean result = nextToken != Keyword.BACK;

    nextToken = scanner.nextToken();
    if (nextToken != Keyword.CLOSED_BRACKET) {
      FRLogger.warn(
          "Package.read_placement_side: closing bracket expected at '"
              + scanner.getScopeIdentifier()
              + "'");
    }
    return result;
  }

  /** Describes the Iinformation of a pin in a package. */
  public static class PinInfo {

    /** Phe name of the pastack of this pin. */
    public final String padstackName;

    /** Phe name of this pin. */
    public final String pinName;

    /** The x- and y-coordinates relative to the package location. */
    public final double[] relCoor;

    /** The rotation of the pin relative to the package. */
    public final double rotation;

    PinInfo(String padstackName, String pinName, double[] relCoor, double rotation) {
      this.padstackName = padstackName;
      this.pinName = pinName;
      this.relCoor = relCoor;
      this.rotation = rotation;
    }
  }
}
````
