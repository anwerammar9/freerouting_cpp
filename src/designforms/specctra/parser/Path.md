# Java source for `Path`
Reference Java files for `src/designforms/specctra/parser/Path.h`, `src/designforms/specctra/parser/Path.cpp`:

## `java/app/freerouting/io/specctra/parser/Path.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.datastructures.IdentifierType;
import app.freerouting.datastructures.IndentFileWriter;
import java.io.IOException;

/** Class for writing path scopes from dsn-files. */
public abstract class Path extends Shape {

  public final double width;
  public final double[] coordinateArr;

  /** Creates a new instance of Path. */
  Path(Layer layer, double width, double[] coordinateArr) {
    super(layer);
    this.width = width;
    this.coordinateArr = coordinateArr;
  }

  /** Writes this path as a scope to an output dsn-file. */
  @Override
  public abstract void writeScope(IndentFileWriter file, IdentifierType identifier)
      throws IOException;
}
````

## `java/app/freerouting/io/specctra/parser/PolygonPath.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.datastructures.IdentifierType;
import app.freerouting.datastructures.IndentFileWriter;
import app.freerouting.geometry.planar.FloatPoint;
import app.freerouting.geometry.planar.IntOctagon;
import app.freerouting.geometry.planar.IntPoint;
import app.freerouting.geometry.planar.PolygonShape;
import app.freerouting.io.CoordinateTransform;
import java.io.IOException;

/** Class for reading and writing path scopes consisting of a polygon from dsn-files. */
public class PolygonPath extends Path {

  /** Creates a new instance of PolygonPath. */
  public PolygonPath(Layer layer, double width, double[] coordinateArr) {
    super(layer, width, coordinateArr);
  }

  /** Writes this path as a scope to an output dsn-file. */
  @Override
  public void writeScope(IndentFileWriter file, IdentifierType identifierType) throws IOException {
    file.startScope();
    file.write("path ");
    identifierType.write(this.layer.name, file);
    file.write(" ");
    file.write(String.valueOf(this.width));
    int cornerCount = coordinateArr.length / 2;
    for (int i = 0; i < cornerCount; i++) {
      file.newLine();
      file.write(String.valueOf(coordinateArr[2 * i]));
      file.write(" ");
      file.write(String.valueOf(coordinateArr[2 * i + 1]));
    }
    file.endScope();
  }

  @Override
  public void writeScopeInt(IndentFileWriter file, IdentifierType identifierType)
      throws IOException {
    file.startScope();
    file.write("path ");
    identifierType.write(this.layer.name, file);
    file.write(" ");
    file.write(String.valueOf(this.width));
    int cornerCount = coordinateArr.length / 2;
    for (int i = 0; i < cornerCount; i++) {
      file.newLine();
      int currentCoor = (int) Math.round(coordinateArr[2 * i]);
      file.write(String.valueOf(currentCoor));
      file.write(" ");
      currentCoor = (int) Math.round(coordinateArr[2 * i + 1]);
      file.write(String.valueOf(currentCoor));
    }
    file.endScope();
  }

  @Override
  public app.freerouting.geometry.planar.Shape transformToBoard(
      CoordinateTransform coordinateTransform) {
    FloatPoint[] corners = new FloatPoint[this.coordinateArr.length / 2];
    double[] currentPoint = new double[2];
    for (int i = 0; i < corners.length; i++) {
      currentPoint[0] = this.coordinateArr[2 * i];
      currentPoint[1] = this.coordinateArr[2 * i + 1];
      corners[i] = coordinateTransform.dsnToBoard(currentPoint);
    }
    final double offset = coordinateTransform.dsnToBoard(this.width) / 2;
    if (corners.length <= 2) {
      IntOctagon boundingOct = FloatPoint.boundingOctagon(corners);
      return boundingOct.enlarge(offset);
    }
    IntPoint[] roundedCornerArr = new IntPoint[corners.length];
    for (int i = 0; i < corners.length; i++) {
      roundedCornerArr[i] = corners[i].round();
    }
    app.freerouting.geometry.planar.Shape result = new PolygonShape(roundedCornerArr);
    if (offset > 0) {
      result = result.boundingTile().enlarge(offset);
    }
    return result;
  }

  @Override
  public app.freerouting.geometry.planar.Shape transformToBoardRel(
      CoordinateTransform coordinateTransform) {
    FloatPoint[] corners = new FloatPoint[this.coordinateArr.length / 2];
    double[] currentPoint = new double[2];
    for (int i = 0; i < corners.length; i++) {
      currentPoint[0] = this.coordinateArr[2 * i];
      currentPoint[1] = this.coordinateArr[2 * i + 1];
      corners[i] = coordinateTransform.dsnToBoardRel(currentPoint);
    }
    final double offset = coordinateTransform.dsnToBoard(this.width) / 2;
    if (corners.length <= 2) {
      IntOctagon boundingOct = FloatPoint.boundingOctagon(corners);
      return boundingOct.enlarge(offset);
    }
    IntPoint[] roundedCornerArr = new IntPoint[corners.length];
    for (int i = 0; i < corners.length; i++) {
      roundedCornerArr[i] = corners[i].round();
    }
    app.freerouting.geometry.planar.Shape result = new PolygonShape(roundedCornerArr);
    if (offset > 0) {
      result = result.boundingTile().enlarge(offset);
    }
    return result;
  }

  @Override
  public Rectangle boundingBox() {
    final double offset = this.width / 2;
    double[] bounds = new double[4];
    bounds[0] = Integer.MAX_VALUE;
    bounds[1] = Integer.MAX_VALUE;
    bounds[2] = Integer.MIN_VALUE;
    bounds[3] = Integer.MIN_VALUE;
    for (int i = 0; i < coordinateArr.length; i++) {
      if (i % 2 == 0) {
        // x coordinate
        bounds[0] = Math.min(bounds[0], coordinateArr[i] - offset);
        bounds[2] = Math.max(bounds[2], coordinateArr[i]) + offset;
      } else {
        // x coordinate
        bounds[1] = Math.min(bounds[1], coordinateArr[i] - offset);
        bounds[3] = Math.max(bounds[3], coordinateArr[i] + offset);
      }
    }
    return new Rectangle(layer, bounds);
  }
}
````

## `java/app/freerouting/io/specctra/parser/PolylinePath.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.datastructures.IdentifierType;
import app.freerouting.datastructures.IndentFileWriter;
import app.freerouting.geometry.planar.Shape;
import app.freerouting.io.CoordinateTransform;
import app.freerouting.logger.FRLogger;
import java.io.IOException;

/** Describes a path defined by a sequence of lines instead of a sequence of corners. */
public class PolylinePath extends Path {

  /** Creates a new instance of PolylinePath. */
  public PolylinePath(Layer layer, double width, double[] corners) {
    super(layer, width, corners);
  }

  /** Writes this path as a scope to an output dsn-file. */
  @Override
  public void writeScope(IndentFileWriter file, IdentifierType identifier) throws IOException {
    file.startScope();
    file.write("polyline_path ");
    identifier.write(this.layer.name, file);
    file.write(" ");
    file.write(String.valueOf(this.width));
    int lineCount = coordinateArr.length / 4;
    for (int i = 0; i < lineCount; i++) {
      file.newLine();
      for (int j = 0; j < 4; j++) {
        file.write(String.valueOf(coordinateArr[4 * i + j]));
        file.write(" ");
      }
    }
    file.endScope();
  }

  @Override
  public void writeScopeInt(IndentFileWriter file, IdentifierType identifier) throws IOException {
    file.startScope();
    file.write("polyline_path ");
    identifier.write(this.layer.name, file);
    file.write(" ");
    file.write(String.valueOf(this.width));
    int lineCount = coordinateArr.length / 4;
    for (int i = 0; i < lineCount; i++) {
      file.newLine();
      for (int j = 0; j < 4; j++) {
        int currentCoor = (int) Math.round(coordinateArr[4 * i + j]);
        file.write(String.valueOf(currentCoor));
        file.write(" ");
      }
    }
    file.endScope();
  }

  @Override
  public Shape transformToBoardRel(CoordinateTransform coordinateTransform) {
    FRLogger.warn("PolylinePath.transform_to_board_rel not implemented");
    return null;
  }

  @Override
  public Shape transformToBoard(CoordinateTransform coordinateTransform) {
    FRLogger.warn("PolylinePath.transform_to_board not implemented");
    return null;
  }

  @Override
  public Rectangle boundingBox() {
    FRLogger.warn("PolylinePath.boundingBox not implemented");
    return null;
  }
}
````
