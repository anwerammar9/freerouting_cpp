# Java source for `CoordinateTransform`
Reference Java files for `src/board/CoordinateTransform.h`, `src/board/CoordinateTransform.cpp`:

## `java/app/freerouting/board/state/CoordinateTransform.java`

````java
package app.freerouting.board.state;

import app.freerouting.board.model.items.PrintableShape;
import app.freerouting.board.model.structure.Unit;
import app.freerouting.geometry.planar.Circle;
import app.freerouting.geometry.planar.FloatPoint;
import app.freerouting.geometry.planar.IntBox;
import app.freerouting.geometry.planar.PolylineShape;
import app.freerouting.geometry.planar.Shape;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.util.Locale;

/** Class for transforming objects between user coordinate space and board coordinate space. */
public class CoordinateTransform implements Serializable {

  /** The unit used for user coordinates. */
  public final Unit userUnit;

  /** The factor of the user unit. */
  public final double userUnitFactor;

  /** The unit used for board coordinates. */
  public final Unit boardUnit;

  /** The factor of the board unit. */
  public final double boardUnitFactor;

  /**
   * The factor used for transforming coordinates between user coordinate space and board coordinate
   * space.
   */
  private final double scaleFactor;

  /** Creates a new instance of CoordinateTransform. */
  public CoordinateTransform(
      double userUnitFactor, Unit userUnit, double boardUnitFactor, Unit boardUnit) {
    this.userUnit = userUnit;
    this.boardUnit = boardUnit;
    this.userUnitFactor = userUnitFactor;
    this.boardUnitFactor = boardUnitFactor;
    scaleFactor = boardUnitFactor / userUnitFactor;

    if (userUnitFactor != 1.0) {
      throw new RuntimeException("userUnitFactor must be 1.0");
    }
  }

  /** Scales a value from the board to the user coordinate system. */
  public double boardToUser(double value) {
    return Unit.scale(value * scaleFactor, boardUnit, userUnit);
  }

  /**
   * Transforms a geometry.planar.FloatPoint from the board coordinate space to the user coordinate
   * space.
   */
  public FloatPoint boardToUser(FloatPoint point) {
    return new FloatPoint(boardToUser(point.x), boardToUser(point.y));
  }

  /** Transforms a board shape to a printable user-coordinate representation. */
  public PrintableShape boardToUser(Shape shape, Locale locale) {
    PrintableShape result;
    if (shape instanceof Circle circle) {
      result = boardToUser(circle, locale);
    } else if (shape instanceof IntBox box) {
      result = boardToUser(box, locale);
    } else if (shape instanceof PolylineShape polylineShape) {
      result = boardToUser(polylineShape, locale);
    } else {
      FRLogger.warn("CoordinateTransform.board_to_user not yet implemented for shape");
      result = null;
    }
    return result;
  }

  /** Transforms a board circle to a printable user-coordinate circle. */
  public PrintableShape.Circle boardToUser(Circle circle, Locale locale) {
    return new PrintableShape.Circle(
        boardToUser(circle.center.toFloat()), boardToUser(circle.radius), locale);
  }

  /** Transforms a board bounding box to a printable user-coordinate rectangle. */
  public PrintableShape.Rectangle boardToUser(IntBox box, Locale locale) {
    return new PrintableShape.Rectangle(
        boardToUser(box.ll.toFloat()), boardToUser(box.ur.toFloat()), locale);
  }

  /** Transforms a board polyline shape to a printable user-coordinate polygon. */
  public PrintableShape.Polygon boardToUser(PolylineShape shape, Locale locale) {
    FloatPoint[] corners = shape.cornerApproxArr();
    FloatPoint[] transformedCorners = new FloatPoint[corners.length];
    for (int i = 0; i < corners.length; i++) {
      transformedCorners[i] = boardToUser(corners[i]);
    }
    return new PrintableShape.Polygon(transformedCorners, locale);
  }

  /** Scales a value from the user to the board coordinate system. */
  public double userToBoard(double value) {
    return Unit.scale(value / scaleFactor, userUnit, boardUnit);
  }

  /**
   * Transforms a geometry.planar.FloatPoint from the user coordinate space to the board coordinate
   * space.
   */
  public FloatPoint userToBoard(FloatPoint point) {
    return new FloatPoint(userToBoard(point.x), userToBoard(point.y));
  }
}
````

## `java/app/freerouting/io/CoordinateTransform.java`

````java
package app.freerouting.io;

import app.freerouting.geometry.planar.FloatPoint;
import app.freerouting.geometry.planar.IntBox;
import app.freerouting.geometry.planar.Line;
import app.freerouting.geometry.planar.PolylineShape;
import app.freerouting.geometry.planar.Vector;
import app.freerouting.io.specctra.parser.Circle;
import app.freerouting.io.specctra.parser.Layer;
import app.freerouting.io.specctra.parser.Polygon;
import app.freerouting.io.specctra.parser.Rectangle;
import app.freerouting.io.specctra.parser.Shape;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;

/**
 * Computes transformations between board coordinates and external coordinates, such as Specctra DSN
 * or KiCad JSON coordinates.
 */
public class CoordinateTransform implements Serializable {

  private final double scaleFactor;
  private final double baseX;
  private final double baseY;

  /** Creates a new instance of CoordinateTransform. */
  public CoordinateTransform(double scaleFactor, double baseX, double baseY) {
    this.scaleFactor = scaleFactor;
    this.baseX = baseX;
    this.baseY = baseY;
  }

  /** Scales a value from the board to the external coordinate system. */
  public double boardToDsn(double value) {
    return value / scaleFactor;
  }

  /** Transforms a point from the board to the external coordinate system. */
  public double[] boardToDsn(FloatPoint point) {
    double[] result = new double[2];
    result[0] = boardToDsn(point.x) + baseX;
    result[1] = boardToDsn(point.y) + baseY;
    return result;
  }

  /** Transforms points from the board to the external coordinate system. */
  public double[] boardToDsn(FloatPoint[] points) {
    double[] result = new double[2 * points.length];
    for (int i = 0; i < points.length; i++) {
      result[2 * i] = boardToDsn(points[i].x) + baseX;
      result[2 * i + 1] = boardToDsn(points[i].y) + baseY;
    }
    return result;
  }

  /** Transforms lines from the board to the external coordinate system. */
  public double[] boardToDsn(Line[] lines) {
    double[] result = new double[4 * lines.length];
    for (int i = 0; i < lines.length; i++) {
      FloatPoint a = lines[i].a.toFloat();
      FloatPoint b = lines[i].b.toFloat();
      result[4 * i] = boardToDsn(a.x) + baseX;
      result[4 * i + 1] = boardToDsn(a.y) + baseY;
      result[4 * i + 2] = boardToDsn(b.x) + baseX;
      result[4 * i + 3] = boardToDsn(b.y) + baseY;
    }
    return result;
  }

  /** Transforms a vector from the board to the external coordinate system. */
  public double[] boardToDsn(Vector vector) {
    double[] result = new double[2];
    FloatPoint value = vector.toFloat();
    result[0] = boardToDsn(value.x);
    result[1] = boardToDsn(value.y);
    return result;
  }

  /** Transforms a box from the board to the external coordinate system. */
  public double[] boardToDsn(IntBox box) {
    double[] result = new double[4];
    result[0] = box.ll.x / scaleFactor + baseX;
    result[1] = box.ll.y / scaleFactor + baseY;
    result[2] = box.ur.x / scaleFactor + baseX;
    result[3] = box.ur.y / scaleFactor + baseY;
    return result;
  }

  /** Transforms a board shape to an external shape. */
  public Shape boardToDsn(app.freerouting.geometry.planar.Shape boardShape, Layer layer) {
    Shape result;
    if (boardShape instanceof IntBox box) {
      result = new Rectangle(layer, boardToDsn(box));
    } else if (boardShape instanceof PolylineShape) {
      FloatPoint[] corners = boardShape.cornerApproxArr();
      double[] coordinates = boardToDsn(corners);
      result = new Polygon(layer, coordinates);
    } else if (boardShape instanceof app.freerouting.geometry.planar.Circle boardCircle) {
      double diameter = 2 * boardToDsn(boardCircle.radius);
      double[] centerCoordinates = boardToDsn(boardCircle.center.toFloat());
      result = new Circle(layer, diameter, centerCoordinates[0], centerCoordinates[1]);
    } else {
      FRLogger.warn("CoordinateTransform.board_to_dsn not yet implemented for boardShape");
      result = null;
    }
    return result;
  }

  /** Transforms a point to relative external (vector) coordinates. */
  public double[] boardToDsnRel(FloatPoint point) {
    double[] result = new double[2];
    result[0] = boardToDsn(point.x);
    result[1] = boardToDsn(point.y);
    return result;
  }

  /** Transforms points to relative external (vector) coordinates. */
  public double[] boardToDsnRel(FloatPoint[] points) {
    double[] result = new double[2 * points.length];
    for (int i = 0; i < points.length; i++) {
      result[2 * i] = boardToDsn(points[i].x);
      result[2 * i + 1] = boardToDsn(points[i].y);
    }
    return result;
  }

  /** Transforms a box to relative external (vector) coordinates. */
  public double[] boardToDsnRel(IntBox box) {
    double[] result = new double[4];
    result[0] = box.ll.x / scaleFactor;
    result[1] = box.ll.y / scaleFactor;
    result[2] = box.ur.x / scaleFactor;
    result[3] = box.ur.y / scaleFactor;
    return result;
  }

  /** Transforms a board shape to a relative external shape. */
  public Shape boardToDsnRel(app.freerouting.geometry.planar.Shape boardShape, Layer layer) {
    Shape result;
    if (boardShape instanceof IntBox box) {
      result = new Rectangle(layer, boardToDsnRel(box));
    } else if (boardShape instanceof PolylineShape) {
      FloatPoint[] corners = boardShape.cornerApproxArr();
      double[] coordinates = boardToDsnRel(corners);
      result = new Polygon(layer, coordinates);
    } else if (boardShape instanceof app.freerouting.geometry.planar.Circle boardCircle) {
      double diameter = 2 * boardToDsn(boardCircle.radius);
      double[] centerCoordinates = boardToDsnRel(boardCircle.center.toFloat());
      result = new Circle(layer, diameter, centerCoordinates[0], centerCoordinates[1]);
    } else {
      FRLogger.warn("CoordinateTransform.board_to_dsn not yet implemented for boardShape");
      result = null;
    }
    return result;
  }

  /** Scales a value from the external to the board coordinate system. */
  public double dsnToBoard(double value) {
    return value * scaleFactor;
  }

  /** Transforms an external tuple to a board point. */
  public FloatPoint dsnToBoard(double[] tuple) {
    double x = dsnToBoard(tuple[0] - baseX);
    double y = dsnToBoard(tuple[1] - baseY);
    return new FloatPoint(x, y);
  }

  /** Transforms an external tuple to a board point in relative coordinates. */
  public FloatPoint dsnToBoardRel(double[] tuple) {
    double x = dsnToBoard(tuple[0]);
    double y = dsnToBoard(tuple[1]);
    return new FloatPoint(x, y);
  }
}
````
