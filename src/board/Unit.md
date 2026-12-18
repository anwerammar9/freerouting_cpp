# Java source for `Unit`
Reference Java files for `src/board/Unit.h`:

## `java/app/freerouting/board/model/structure/Unit.java`

````java
package app.freerouting.board.model.structure;

import java.io.Serializable;

/** Enum for the user units inch, mil or millimeter. */
public enum Unit implements Serializable {
  MIL(25.4),
  INCH(25_400),
  MM(1000),
  UM(1);

  private final double micrometers;

  Unit(double micrometers) {
    this.micrometers = micrometers;
  }

  /** Scales value from fromUnit to toUnit. */
  public static double scale(double value, Unit fromUnit, Unit toUnit) {
    return value * fromUnit.micrometers / toUnit.micrometers;
  }

  /**
   * Return the unit corresponding to the input string, or null, if the input string is different
   * from mil, inch and mm.
   */
  public static Unit fromString(String string) {
    try {
      return Unit.valueOf(string.toUpperCase());
    } catch (IllegalArgumentException _) {
      return null;
    }
  }

  @Override
  public String toString() {
    return super.toString().toLowerCase();
  }
}
````

## `java/app/freerouting/io/specctra/parser/Unit.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.datastructures.IndentFileWriter;
import java.io.IOException;

/** Class for reading resolution scopes from dsn-files. */
@SuppressWarnings({"checkstyle:MissingJavadocMethod", "checkstyle:MissingJavadocType"})
public class Unit extends ScopeKeyword {

  /** Creates a new instance of Unit. */
  public Unit() {
    super("unit");
  }

  public static void writeScope(
      IndentFileWriter file, app.freerouting.board.model.structure.Unit unit) throws IOException {
    file.newLine();
    file.write("(unit ");
    file.write(unit.toString());
    file.write(")");
  }

  @Override
  public boolean readScope(ReadScopeParameter scopeParameter) {
    return false;
  }
}
````
