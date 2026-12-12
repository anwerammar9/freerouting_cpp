# Java source for `Shape`
Reference Java files for `src/geometry/planar/Shape.h`, `src/geometry/planar/Shape.cpp`:

## `java/app/freerouting/geometry/planar/Circle.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.text.NumberFormat;
import java.util.Locale;

/** Describes functionality of a circle shape in the plane. */
public class Circle implements ConvexShape, Serializable {

  public final IntPoint center;
  public final int radius;

  /** Creates a new instance of Circle. */
  public Circle(IntPoint center, int radius) {
    this.center = center;
    if (radius < 0) {
      FRLogger.warn("Circle: unexpected negative radius");
      this.radius = -radius;
    } else {
      this.radius = radius;
    }
  }

  @Override
  public boolean isEmpty() {
    return false;
  }

  @Override
  public boolean isBounded() {
    return true;
  }

  @Override
  public int dimension() {
    if (radius == 0) {
      // circle is reduced to a point
      return 0;
    }
    return 2;
  }

  @Override
  public double circumference() {
    return 2.0 * Math.PI * radius;
  }

  @Override
  public double area() {
    return (Math.PI * radius) * radius;
  }

  @Override
  public FloatPoint centreOfGravity() {
    return center.toFloat();
  }

  @Override
  public boolean isOutside(Point point) {
    FloatPoint fp = point.toFloat();
    return fp.distanceSquare(center.toFloat()) > (double) radius * radius;
  }

  @Override
  public boolean contains(Point point) {
    return !isOutside(point);
  }

  @Override
  public boolean contains(FloatPoint point) {
    return point.distanceSquare(center.toFloat()) <= (double) radius * radius;
  }

  @Override
  public boolean containsInside(Point point) {
    FloatPoint fp = point.toFloat();
    return fp.distanceSquare(center.toFloat()) < (double) radius * radius;
  }

  @Override
  public boolean containsOnBorder(Point point) {
    FloatPoint fp = point.toFloat();
    return fp.distanceSquare(center.toFloat()) == (double) radius * radius;
  }

  @Override
  public double distance(FloatPoint point) {
    double d = point.distance(center.toFloat()) - radius;
    return Math.max(d, 0.0);
  }

  @Override
  public double smallestRadius() {
    return radius;
  }

  @Override
  public IntBox boundingBox() {
    int lowerLeftX = center.x - radius;
    int upperRightX = center.x + radius;
    int lowerLeftY = center.y - radius;
    int upperRightY = center.y + radius;
    return new IntBox(lowerLeftX, lowerLeftY, upperRightX, upperRightY);
  }

  @Override
  public IntOctagon boundingOctagon() {
    int leftX = center.x - radius;
    int rightX = center.x + radius;
    int bottomY = center.y - radius;
    int topY = center.y + radius;

    final double sqrt2Minus1 = Math.sqrt(2) - 1;
    final int ceilCornerValue = (int) Math.ceil(sqrt2Minus1 * radius);
    final int floorCornerValue = (int) Math.floor(sqrt2Minus1 * radius);

    int upperLeftDiagonalX = leftX - (center.y + floorCornerValue);
    int lowerRightDiagonalX = rightX - (center.y - ceilCornerValue);
    int lowerLeftDiagonalX = leftX + (center.y - floorCornerValue);
    int upperRightDiagonalX = rightX + (center.y + ceilCornerValue);
    return new IntOctagon(
        leftX,
        bottomY,
        rightX,
        topY,
        upperLeftDiagonalX,
        lowerRightDiagonalX,
        lowerLeftDiagonalX,
        upperRightDiagonalX);
  }

  @Override
  public TileShape boundingTile() {
    return boundingOctagon();
    // the following caused problems with the spring_over algorithm in routing.
    /* if (this.precalculated_bounding_tile == null)
    {
        this.precalculated_bounding_tile = bounding_tile(c_max_approximation_segment_length);
    }
    return this.precalculated_bounding_tile; */
  }

  /**
   * Creates a bounding tile shape around this circle, so that the length of the line segments of
   * the tile is at most maxSegmentLength.
   */
  public TileShape boundingTile(int maxSegmentLength) {
    int quadrantDivisionCount = this.radius / maxSegmentLength + 1;
    if (quadrantDivisionCount <= 2) {
      return this.boundingOctagon();
    }
    Line[] tangentLineArr = new Line[quadrantDivisionCount * 4];
    for (int i = 0; i < quadrantDivisionCount; i++) {
      // calculate the tangential points in the first quadrant
      Vector borderDelta;
      if (i == 0) {
        borderDelta = new IntVector(this.radius, 0);
      } else {
        double currentAngle = i * Math.PI / (2.0 * quadrantDivisionCount);
        int currentX = (int) Math.ceil(Math.sin(currentAngle) * this.radius);
        int currentY = (int) Math.ceil(Math.cos(currentAngle) * this.radius);
        borderDelta = new IntVector(currentX, currentY);
      }
      Point currentA = this.center.translateBy(borderDelta);
      Point currentB = currentA.turn90Degree(1, this.center);
      Direction currentDirection = Direction.getInstance(currentB.differenceBy(this.center));
      Line currentTangent = new Line(currentA, currentDirection);
      tangentLineArr[quadrantDivisionCount + i] = currentTangent;
      tangentLineArr[2 * quadrantDivisionCount + i] = currentTangent.turn90Degree(1, this.center);
      tangentLineArr[3 * quadrantDivisionCount + i] = currentTangent.turn90Degree(2, this.center);
      tangentLineArr[i] = currentTangent.turn90Degree(3, this.center);
    }
    return TileShape.getInstance(tangentLineArr);
  }

  @Override
  public boolean isContainedIn(IntBox box) {
    if (box.ll.x > center.x - radius) {
      return false;
    }
    if (box.ll.y > center.y - radius) {
      return false;
    }
    if (box.ur.x < center.x + radius) {
      return false;
    }
    return box.ur.y >= center.y + radius;
  }

  @Override
  public Circle turn90Degree(int factor, IntPoint pole) {
    IntPoint newCenter = (IntPoint) center.turn90Degree(factor, pole);
    return new Circle(newCenter, radius);
  }

  @Override
  public Circle rotateApprox(double angle, FloatPoint pole) {
    IntPoint newCenter = center.toFloat().rotate(angle, pole).round();
    return new Circle(newCenter, radius);
  }

  @Override
  public Circle mirrorVertical(IntPoint pole) {
    IntPoint newCenter = (IntPoint) center.mirrorVertical(pole);
    return new Circle(newCenter, radius);
  }

  @Override
  public Circle mirrorHorizontal(IntPoint pole) {
    IntPoint newCenter = (IntPoint) center.mirrorHorizontal(pole);
    return new Circle(newCenter, radius);
  }

  @Override
  public double maxWidth() {
    return 2 * this.radius;
  }

  @Override
  public double minWidth() {
    return 2 * this.radius;
  }

  @Override
  public RegularTileShape boundingShape(ShapeBoundingDirections dirs) {
    return dirs.bounds(this);
  }

  @Override
  public Circle offset(double offset) {
    double newRadius = this.radius + offset;
    int r = (int) Math.round(newRadius);
    return new Circle(this.center, r);
  }

  @Override
  public Circle shrink(double offset) {
    double newRadius = this.radius - offset;
    int r = Math.max((int) Math.round(newRadius), 1);
    return new Circle(this.center, r);
  }

  @Override
  public Circle translateBy(Vector vector) {
    if (vector.equals(Vector.ZERO)) {
      return this;
    }
    if (!(vector instanceof IntVector)) {
      FRLogger.warn("Circle.translate_by only implemented for IntVectors till now");
      return this;
    }
    IntPoint newCenter = (IntPoint) center.translateBy(vector);
    return new Circle(newCenter, radius);
  }

  @Override
  public FloatPoint nearestPointApprox(FloatPoint point) {
    FRLogger.warn("Circle.nearest_point_approx not yet implemented");
    return null;
  }

  @Override
  public double borderDistance(FloatPoint point) {
    double d = point.distance(center.toFloat()) - radius;
    return Math.abs(d);
  }

  @Override
  public Circle enlarge(double offset) {
    if (offset == 0) {
      return this;
    }
    int newRadius = radius + (int) Math.round(offset);
    return new Circle(center, newRadius);
  }

  @Override
  public boolean intersects(Shape other) {
    return other.intersects(this);
  }

  @Override
  public boolean intersects(Circle other) {
    double radiusSumSquare = radius + other.radius;
    radiusSumSquare *= radiusSumSquare;
    return center.distanceSquare(other.center) <= radiusSumSquare;
  }

  @Override
  public boolean intersects(IntBox box) {
    return box.distance(center.toFloat()) <= radius;
  }

  @Override
  public boolean intersects(IntOctagon oct) {
    return oct.distance(center.toFloat()) <= radius;
  }

  @Override
  public boolean intersects(Simplex simplex) {
    return simplex.distance(center.toFloat()) <= radius;
  }

  @Override
  public Polyline[] cutout(Polyline polyline) {
    FRLogger.warn("Circle.cutout not yet implemented");
    return null;
  }

  @Override
  public TileShape[] splitToConvex() {
    TileShape[] result = new TileShape[1];
    result[0] = this.boundingTile();
    return result;
  }

  @Override
  public Circle getBorder() {
    return this;
  }

  @Override
  public Shape[] getHoles() {
    return new Shape[0];
  }

  @Override
  public FloatPoint[] cornerApproxArr() {
    return new FloatPoint[0];
  }

  @Override
  public String toString() {
    return toString(Locale.ENGLISH);
  }

  /** Returns a localized string representation of this circle. */
  public String toString(Locale locale) {
    String result = "Circle: ";
    if (!center.equals(Point.ZERO)) {
      String centerString = "center " + center;
      result += centerString;
    }
    NumberFormat nf = NumberFormat.getInstance(locale);
    String radiusString = "radius " + nf.format(radius);
    result += radiusString;
    return result;
  }

  // private TileShape precalculated_bounding_tile = null;

  // private static final int c_max_approximation_segment_length = 10000;
}
````

## `java/app/freerouting/geometry/planar/Shape.java`

````java
package app.freerouting.geometry.planar;

/**
 * Interface describing functionality for connected 2-dimensional shapes in the plane. A Shape
 * object is expected to be simply connected, that means, it may not contain holes.
 */
public interface Shape extends Area {

  /**
   * Returns the length of the border of this shape. If the shape is unbounded, Integer.MAX_VALUE is
   * returned.
   */
  double circumference();

  /**
   * Returns the content of the area of the shape. If the shape is unbounded, Double.MAX_VALUE is
   * returned.
   */
  double area();

  /** Returns the gravity point of this shape. */
  FloatPoint centreOfGravity();

  /** Returns true, if point is not contained in the inside or the boundary of the shape. */
  boolean isOutside(Point point);

  /** Returns true, if point is contained in this shape, but not on the border. */
  boolean containsInside(Point point);

  /** Returns true, if point lies exact on the boundary of the shape. */
  boolean containsOnBorder(Point point);

  /**
   * Returns the distance between point and its nearest point on the shape. 0, if point is contained
   * in this shape
   */
  double distance(FloatPoint point);

  /** Return a bounding TileShape of this shape. */
  TileShape boundingTile();

  /** Returns the bounding RegularTileShape with the fixed directions dirs. */
  RegularTileShape boundingShape(ShapeBoundingDirections dirs);

  /** Returns the distance between point and its nearest point on the border of the shape. */
  double borderDistance(FloatPoint point);

  /** Returns the smallest distance from the centre of gravity to the border of the shape. */
  double smallestRadius();

  /**
   * Returns the offset shape of this shape by offsetting the boundary by distance to the outside.
   * The result instance may be of a different class than this instance. (For example an enlarged
   * IntBox is an IntOctagon).
   */
  Shape enlarge(double offset);

  /** Checks, if this shape and other have a nonempty intersection. */
  boolean intersects(Shape other);

  /** Auxiliary function to implement the same function with parameter type Shape. */
  boolean intersects(IntBox other);

  /** Auxiliary function to implement the same function with parameter type Shape. */
  boolean intersects(IntOctagon other);

  /** Auxiliary function to implement the same function with parameter type Shape. */
  boolean intersects(Simplex other);

  /** Auxiliary function to implement the same function with parameter type Shape. */
  boolean intersects(Circle other);

  /**
   * Cuts out the parts of polyline in the interior of this shape and returns a list of the
   * remaining pieces of polyline. Pieces completely contained in the border of this shape are not
   * returned.
   */
  Polyline[] cutout(Polyline polyline);
}
````
