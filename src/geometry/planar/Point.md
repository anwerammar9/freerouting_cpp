# Java source for `Point`
Reference Java files for `src/geometry/planar/Point.h`, `src/geometry/planar/Point.cpp`:

## `java/app/freerouting/geometry/planar/FloatPoint.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.text.NumberFormat;
import java.util.Locale;

/**
 * Implements a point in the plane as a tuple of double's. Because arithmetic calculations with
 * doubles are in general not exact, FloatPoint is not derived from the abstract class Point.
 */
public class FloatPoint implements Serializable {

  public static final FloatPoint ZERO = new FloatPoint(0, 0);

  /** The x coordinate of this point. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final double x;

  /** The y coordinate of this point. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final double y;

  /** Creates an instance of class FloatPoint from two doubles. */
  public FloatPoint(double x, double y) {
    this.x = x;
    this.y = y;
  }

  /** Creates a FloatPoint from an IntPoint. */
  public FloatPoint(IntPoint pt) {
    x = pt.x;
    y = pt.y;
  }

  /** Calculates the smallest IntOctagon containing all the input points. */
  public static IntOctagon boundingOctagon(FloatPoint[] points) {
    double minX = Integer.MAX_VALUE;
    double minY = Integer.MAX_VALUE;
    double maxX = Integer.MIN_VALUE;
    double maxY = Integer.MIN_VALUE;
    double minUpperLeftDiagonalX = Integer.MAX_VALUE;
    double maxLowerRightDiagonalX = Integer.MIN_VALUE;
    double minLowerLeftDiagonalX = Integer.MAX_VALUE;
    double maxUpperRightDiagonalX = Integer.MIN_VALUE;
    for (int i = 0; i < points.length; i++) {
      FloatPoint current = points[i];
      minX = Math.min(minX, current.x);
      minY = Math.min(minY, current.y);
      maxX = Math.max(maxX, current.x);
      maxY = Math.max(maxY, current.y);
      double tmp = current.x - current.y;
      minUpperLeftDiagonalX = Math.min(minUpperLeftDiagonalX, tmp);
      maxLowerRightDiagonalX = Math.max(maxLowerRightDiagonalX, tmp);
      tmp = current.x + current.y;
      minLowerLeftDiagonalX = Math.min(minLowerLeftDiagonalX, tmp);
      maxUpperRightDiagonalX = Math.max(maxUpperRightDiagonalX, tmp);
    }
    return new IntOctagon(
        (int) Math.floor(minX),
        (int) Math.floor(minY),
        (int) Math.ceil(maxX),
        (int) Math.ceil(maxY),
        (int) Math.floor(minUpperLeftDiagonalX),
        (int) Math.ceil(maxLowerRightDiagonalX),
        (int) Math.floor(minLowerLeftDiagonalX),
        (int) Math.ceil(maxUpperRightDiagonalX));
  }

  /** Returns the square of the distance from this point to the zero point. */
  public final double sizeSquare() {
    return x * x + y * y;
  }

  /** Returns the distance from this point to the zero point. */
  public final double size() {
    return Math.sqrt(sizeSquare());
  }

  /** Returns the square of the distance from this Point to the Point other. */
  public final double distanceSquare(FloatPoint other) {
    double dx = other.x - x;
    double dy = other.y - y;
    return dx * dx + dy * dy;
  }

  /** Returns the distance from this point to the point other. */
  public final double distance(FloatPoint other) {
    return Math.sqrt(distanceSquare(other));
  }

  /** Computes the weighted distance to other. */
  public double weightedDistance(FloatPoint other, double horizontalWeight, double verticalWeight) {
    double deltaX = this.x - other.x;
    double deltaY = this.y - other.y;
    deltaX *= horizontalWeight;
    deltaY *= verticalWeight;
    return Math.sqrt(deltaX * deltaX + deltaY * deltaY);
  }

  /** Rounds the coordinates from an object of class Point_double to an object of class IntPoint. */
  public IntPoint round() {
    return new IntPoint((int) Math.round(x), (int) Math.round(y));
  }

  /**
   * Rounds this point, so that if this point is on the right side of any directed line with
   * direction dir, the result point will also be on the right side.
   */
  public IntPoint roundToTheRight(Direction dir) {
    FloatPoint directionVector = dir.getVector().toFloat();
    int roundedX;

    if (directionVector.y > 0) {
      roundedX = (int) Math.ceil(x);
    } else if (directionVector.y < 0) {
      roundedX = (int) Math.floor(x);
    } else {
      roundedX = (int) Math.round(x);
    }

    int roundedY;

    if (directionVector.x > 0) {
      roundedY = (int) Math.floor(y);
    } else if (directionVector.x < 0) {
      roundedY = (int) Math.ceil(y);
    } else {
      roundedY = (int) Math.round(y);
    }
    return new IntPoint(roundedX, roundedY);
  }

  /**
   * Round this Point so the x coordinate of the result will be a multiple of horizontalGrid and the
   * y coordinate a multiple of verticalGrid.
   */
  public IntPoint roundToGrid(int horizontalGrid, int verticalGrid) {
    double roundedX;
    if (horizontalGrid > 0) {
      roundedX = Math.rint(this.x / horizontalGrid) * horizontalGrid;
    } else {
      roundedX = this.x;
    }
    double roundedY;
    if (verticalGrid > 0) {
      roundedY = Math.rint(this.y / verticalGrid) * verticalGrid;
    } else {
      roundedY = this.y;
    }
    return new IntPoint((int) roundedX, (int) roundedY);
  }

  /**
   * Rounds this point, so that if this point is on the left side of any directed line with
   * direction dir, the result point will also be on the left side.
   */
  public IntPoint roundToTheLeft(Direction dir) {
    FloatPoint directionVector = dir.getVector().toFloat();
    int roundedX;

    if (directionVector.y > 0) {
      roundedX = (int) Math.floor(x);
    } else if (directionVector.y < 0) {
      roundedX = (int) Math.ceil(x);
    } else {
      roundedX = (int) Math.round(x);
    }

    int roundedY;

    if (directionVector.x > 0) {
      roundedY = (int) Math.ceil(y);
    } else if (directionVector.x < 0) {
      roundedY = (int) Math.floor(y);
    } else {
      roundedY = (int) Math.round(y);
    }
    return new IntPoint(roundedX, roundedY);
  }

  /** Adds the coordinates of this FloatPoint and other. */
  public FloatPoint add(FloatPoint other) {
    return new FloatPoint(this.x + other.x, this.y + other.y);
  }

  /** Subtracts the coordinates of other from this FloatPoint. */
  public FloatPoint subtract(FloatPoint other) {
    return new FloatPoint(this.x - other.x, this.y - other.y);
  }

  /** Returns an approximation of the perpendicular projection of this point onto line. */
  public FloatPoint projectionApprox(Line line) {
    FloatLine floatLine = new FloatLine(line.a.toFloat(), line.b.toFloat());
    return floatLine.perpendicularProjection(this);
  }

  /** Calculates the scalar product of (1 - this). with (2 - this). */
  public double scalarProduct(FloatPoint p1, FloatPoint p2) {
    if (p1 == null || p2 == null) {
      FRLogger.warn("FloatPoint.scalarProduct: parameter point is null");
      return 0;
    }
    double dx1 = p1.x - this.x;
    double dx2 = p2.x - this.x;
    double dy1 = p1.y - this.y;
    double dy2 = p2.y - this.y;
    return dx1 * dx2 + dy1 * dy2;
  }

  /**
   * Approximates a FloatPoint on the line from zero to this point with distance newLength from
   * zero.
   */
  public FloatPoint changeSize(double newSize) {
    if (x == 0 && y == 0) {
      // the size of the zero point cannot be changed
      return this;
    }
    double length = Math.sqrt(x * x + y * y);
    double newX = (x * newSize) / length;
    double newY = (y * newSize) / length;
    return new FloatPoint(newX, newY);
  }

  /**
   * Approximates a FloatPoint on the line from this point to toPoint with distance newLength from
   * this point.
   */
  public FloatPoint changeLength(FloatPoint toPoint, double newLength) {
    double dx = toPoint.x - this.x;
    double dy = toPoint.y - this.y;
    if (dx == 0 && dy == 0) {
      FRLogger.warn("IntPoint.change_length: Points are equal");
      return toPoint;
    }
    double length = Math.sqrt(dx * dx + dy * dy);
    double newX = this.x + (dx * newLength) / length;
    double newY = this.y + (dy * newLength) / length;
    return new FloatPoint(newX, newY);
  }

  /** Returns the middle point between this point and toPoint. */
  public FloatPoint middlePoint(FloatPoint toPoint) {
    if (toPoint == this) {
      return this;
    }
    double middleX = 0.5 * (this.x + toPoint.x);
    double middleY = 0.5 * (this.y + toPoint.y);
    return new FloatPoint(middleX, middleY);
  }

  /**
   * The function returns Side.ON_THE_LEFT, if this Point is on the left of the line from 1 to 2;
   * and Side.ON_THE_RIGHT, if this Point is on the right of the line from 1 to 2. Collinearity is
   * not defined, because numerical calculations ar not exact for FloatPoints.
   */
  public Side sideOf(FloatPoint p1, FloatPoint p2) {
    double d21X = p2.x - p1.x;
    double d21Y = p2.y - p1.y;
    double d01X = this.x - p1.x;
    double d01Y = this.y - p1.y;
    double determinant = d21X * d01Y - d21Y * d01X;
    return Side.of(determinant);
  }

  /** Rotates this FloatPoint by angle (in radians) around the pole. */
  public FloatPoint rotate(double angle, FloatPoint pole) {
    if (angle == 0) {
      return this;
    }

    double dx = x - pole.x;
    double dy = y - pole.y;
    double sinAngle = Math.sin(angle);
    double cosAngle = Math.cos(angle);
    double newDx = dx * cosAngle - dy * sinAngle;
    double newDy = dx * sinAngle + dy * cosAngle;
    return new FloatPoint(pole.x + newDx, pole.y + newDy);
  }

  /** Turns this FloatPoint by factor times 90 degrees around ZERO. */
  public FloatPoint turn90Degree(int factor) {
    int n = factor;
    while (n < 0) {
      n += 4;
    }
    while (n >= 4) {
      n -= 4;
    }
    return switch (n) {
      case 0 -> new FloatPoint(x, y); // 0 degrees
      case 1 -> new FloatPoint(-y, x); // 90 degrees
      case 2 -> new FloatPoint(-x, -y); // 180 degrees
      case 3 -> new FloatPoint(y, -x); // 270 degrees
      default -> ZERO;
    };
  }

  /** Turns this FloatPoint by factor times 90 degrees around pole. */
  public FloatPoint turn90Degree(int factor, FloatPoint pole) {
    FloatPoint v = this.subtract(pole);
    v = v.turn90Degree(factor);
    return pole.add(v);
  }

  /** Checks, if this point is contained in the box spanned by 1 and 2 with the input tolerance. */
  public boolean isContainedInBox(FloatPoint p1, FloatPoint p2, double tolerance) {
    double minX;
    double maxX;
    if (p1.x < p2.x) {
      minX = p1.x;
      maxX = p2.x;
    } else {
      minX = p2.x;
      maxX = p1.x;
    }
    if (this.x < minX - tolerance || this.x > maxX + tolerance) {
      return false;
    }
    double minY;
    double maxY;
    if (p1.y < p2.y) {
      minY = p1.y;
      maxY = p2.y;
    } else {
      minY = p2.y;
      maxY = p1.y;
    }
    return this.y >= minY - tolerance && this.y <= maxY + tolerance;
  }

  /** Creates the smallest IntBox containing this point. */
  public IntBox boundingBox() {
    IntPoint lowerLeft = new IntPoint((int) Math.floor(this.x), (int) Math.floor(this.y));
    IntPoint upperRight = new IntPoint((int) Math.ceil(this.x), (int) Math.ceil(this.y));
    return new IntBox(lowerLeft, upperRight);
  }

  /**
   * Calculates the touching points of the tangents from this point to a circle around toPoint with
   * radius distance. Solves the quadratic equation, which results by substituting x by the term in
   * y from the equation of the polar line of a circle with center toPoint and radius distance and
   * putting it into the circle equation. The polar line is the line through the 2 tangential points
   * of the circle looked at from this point and has the equation (this.x - toPoint.x) * (x -
   * toPoint.x) + (this.y - toPoint.y) * (y - toPoint.y) = distance **2
   */
  public FloatPoint[] tangentialPoints(FloatPoint toPoint, double distance) {
    // turn the situation 90 degree if the x difference is smaller
    // than the y difference for better numerical stability

    double dx = Math.abs(this.x - toPoint.x);
    double dy = Math.abs(this.y - toPoint.y);
    boolean situationTurned = dy > dx;
    FloatPoint pole;
    FloatPoint circleCenter;

    if (situationTurned) {
      // turn the situation by 90 degree
      pole = new FloatPoint(-this.y, this.x);
      circleCenter = new FloatPoint(-toPoint.y, toPoint.x);
    } else {
      pole = this;
      circleCenter = toPoint;
    }

    dx = pole.x - circleCenter.x;
    dy = pole.y - circleCenter.y;
    double dxSquare = dx * dx;
    double dySquare = dy * dy;
    double distSquare = dxSquare + dySquare;
    double radiusSquare = distance * distance;
    double discriminant = radiusSquare * dySquare - (radiusSquare - dxSquare) * distSquare;

    if (discriminant <= 0) {
      // pole is inside the circle.
      return new FloatPoint[0];
    }
    double squareRoot = Math.sqrt(discriminant);

    FloatPoint[] result = new FloatPoint[2];

    double a1 = radiusSquare * dy;
    double dy1 = (a1 + distance * squareRoot) / distSquare;
    double dy2 = (a1 - distance * squareRoot) / distSquare;

    double firstPointY = dy1 + circleCenter.y;
    double firstPointX = (radiusSquare - dy * dy1) / dx + circleCenter.x;
    double secondPointY = dy2 + circleCenter.y;
    double secondPointX = (radiusSquare - dy * dy2) / dx + circleCenter.x;

    if (situationTurned) {
      // turn the result by 270 degree
      result[0] = new FloatPoint(firstPointY, -firstPointX);
      result[1] = new FloatPoint(secondPointY, -secondPointX);
    } else {
      result[0] = new FloatPoint(firstPointX, firstPointY);
      result[1] = new FloatPoint(secondPointX, secondPointY);
    }
    return result;
  }

  /**
   * Calculates the left tangential point of the line from this point to a circle around toPoint
   * with radius distance. Returns null, if this point is inside this circle.
   */
  public FloatPoint leftTangentialPoint(FloatPoint toPoint, double distance) {
    if (toPoint == null) {
      return null;
    }
    FloatPoint[] tangentPoints = tangentialPoints(toPoint, distance);
    if (tangentPoints.length < 2) {
      return null;
    }
    FloatPoint result;
    if (toPoint.sideOf(this, tangentPoints[0]) == Side.ON_THE_RIGHT) {
      result = tangentPoints[0];
    } else {
      result = tangentPoints[1];
    }
    return result;
  }

  /**
   * Calculates the right tangential point of the line from this point to a circle around toPoint
   * with radius distance. Returns null, if this point is inside this circle.
   */
  public FloatPoint rightTangentialPoint(FloatPoint toPoint, double distance) {
    if (toPoint == null) {
      return null;
    }
    FloatPoint[] tangentPoints = tangentialPoints(toPoint, distance);
    if (tangentPoints.length < 2) {
      return null;
    }
    FloatPoint result;
    if (toPoint.sideOf(this, tangentPoints[0]) == Side.ON_THE_LEFT) {
      result = tangentPoints[0];
    } else {
      result = tangentPoints[1];
    }
    return result;
  }

  /**
   * Calculates the center of the circle through this point, 1 and 2 by calculating the intersection
   * of the two lines perpendicular to and passing through the midpoints of the lines (this, 1) and
   * (1, 2).
   */
  public FloatPoint circleCenter(FloatPoint p1, FloatPoint p2) {
    double slope1 = (p1.y - this.y) / (p1.x - this.x);
    double slope2 = (p2.y - p1.y) / (p2.x - p1.x);
    double centerX =
        (slope1 * slope2 * (this.y - p2.y) + slope2 * (this.x + p1.x) - slope1 * (p1.x + p2.x))
            / (2 * (slope2 - slope1));
    double centerY = (0.5 * (this.x + p1.x) - centerX) / slope1 + 0.5 * (this.y + p1.y);
    return new FloatPoint(centerX, centerY);
  }

  /** Returns true, if this point is contained in the circle through 1, 2 and 3. */
  public boolean insideCircle(FloatPoint p1, FloatPoint p2, FloatPoint p3) {
    FloatPoint center = p1.circleCenter(p2, p3);
    double radiusSquare = center.distanceSquare(p1);
    return this.distanceSquare(center)
        < radiusSquare - 1; // - 1 is a tolerance for numerical stability.
  }

  /** Returns a localized string representation of this point. */
  public String toString(Locale locale) {
    NumberFormat nf = NumberFormat.getInstance(locale);
    nf.setMaximumFractionDigits(4);
    return "(" + nf.format(x) + " , " + nf.format(y) + ")";
  }

  /** Returns a padded, localized string representation of this point. */
  public String toString(Locale locale, int fractionDigits, int padding) {
    NumberFormat nf = NumberFormat.getInstance(locale);
    nf.setMinimumFractionDigits(fractionDigits);
    nf.setMaximumFractionDigits(fractionDigits);
    return "X "
        + String.format("%" + padding + "s", nf.format(x))
        + "   Y "
        + String.format("%" + padding + "s", nf.format(-y));
  }

  @Override
  public String toString() {
    return toString(Locale.ENGLISH);
  }
}
````

## `java/app/freerouting/geometry/planar/IntPoint.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.math.BigInteger;

/** Implementation of the abstract class Point as a tuple of integers. */
public final class IntPoint extends Point implements Serializable {

  /** The x coordinate of this point. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final int x;

  /** The y coordinate of this point. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final int y;

  /** Creates an IntPoint from two integer coordinates. */
  public IntPoint(int x, int y) {
    if (Math.abs(x) > Limits.CRIT_INT) {
      FRLogger.debug("IntPoint: x is out of range");
    }
    if (Math.abs(y) > Limits.CRIT_INT) {
      FRLogger.debug("IntPoint: y is out of range");
    }

    this.x = x;
    this.y = y;
  }

  /** Returns true, if this IntPoint is equal to ob. */
  @Override
  public final boolean equals(Object other) {
    if (this == other) {
      return true;
    }
    if (other == null) {
      return false;
    }
    if (getClass() != other.getClass()) {
      return false;
    }
    IntPoint otherPoint = (IntPoint) other;
    return x == otherPoint.x && y == otherPoint.y;
  }

  @Override
  public int hashCode() {
    return 31 * x + y;
  }

  @Override
  public boolean isInfinite() {
    return false;
  }

  @Override
  public IntBox surroundingBox() {
    return new IntBox(this, this);
  }

  @Override
  public IntOctagon surroundingOctagon() {
    int tmp1 = x - y;
    int tmp2 = x + y;

    return new IntOctagon(x, y, x, y, tmp1, tmp1, tmp2, tmp2);
  }

  @Override
  public boolean isContainedIn(IntBox box) {
    return x >= box.ll.x && y >= box.ll.y && x <= box.ur.x && y <= box.ur.y;
  }

  /** Returns the translation of this point by vector. */
  @Override
  public final Point translateBy(Vector vector) {
    if (vector.equals(Vector.ZERO)) {
      return this;
    }
    return vector.addTo(this);
  }

  @Override
  Point translateBy(IntVector vector) {
    return new IntPoint(x + vector.x, y + vector.y);
  }

  @Override
  Point translateBy(RationalVector vector) {
    return vector.addTo(this);
  }

  /** Returns the difference vector of this point and other. */
  @Override
  public Vector differenceBy(Point other) {
    Vector tmp = other.differenceBy(this);
    return tmp.negate();
  }

  @Override
  Vector differenceBy(RationalPoint other) {
    Vector tmp = other.differenceBy(this);
    return tmp.negate();
  }

  @Override
  IntVector differenceBy(IntPoint other) {
    return new IntVector(x - other.x, y - other.y);
  }

  @Override
  public Side sideOf(Line line) {
    Vector v1 = differenceBy(line.a);
    Vector v2 = line.b.differenceBy(line.a);
    return v1.sideOf(v2);
  }

  /** Converts this point to a FloatPoint. */
  @Override
  public FloatPoint toFloat() {
    return new FloatPoint(x, y);
  }

  @Override
  public int getId() {
    return 31 * x + y;
  }

  /** Returns the determinant of the vectors (x, y) and (other.x, other.y). */
  public final long determinant(IntPoint other) {
    return (long) x * other.y - (long) y * other.x;
  }

  @SuppressWarnings("checkstyle:VariableDeclarationUsageDistance")
  @Override
  public Point perpendicularProjection(Line line) {
    // this function is at the moment only implemented for lines
    // consisting of IntPoints.
    // The general implementation is still missing.
    IntVector v = (IntVector) line.b.differenceBy(line.a);
    BigInteger vxvx = BigInteger.valueOf((long) v.x * v.x);
    BigInteger vyvy = BigInteger.valueOf((long) v.y * v.y);
    BigInteger vxvy = BigInteger.valueOf((long) v.x * v.y);
    BigInteger denominator = vxvx.add(vyvy);
    BigInteger det = BigInteger.valueOf(((IntPoint) line.a).determinant((IntPoint) line.b));
    BigInteger pointX = BigInteger.valueOf(x);
    BigInteger pointY = BigInteger.valueOf(y);

    BigInteger tmp1 = vxvx.multiply(pointX);
    BigInteger tmp2 = vxvy.multiply(pointY);
    tmp1 = tmp1.add(tmp2);
    tmp2 = det.multiply(BigInteger.valueOf(v.y));
    BigInteger projX = tmp1.add(tmp2);

    tmp1 = vxvy.multiply(pointX);
    tmp2 = vyvy.multiply(pointY);
    tmp1 = tmp1.add(tmp2);
    tmp2 = det.multiply(BigInteger.valueOf(v.x));
    BigInteger projY = tmp1.subtract(tmp2);

    int signum = denominator.signum();
    if (signum != 0) {
      if (signum < 0) {
        denominator = denominator.negate();
        projX = projX.negate();
        projY = projY.negate();
      }
      if (projX.mod(denominator).signum() == 0 && projY.mod(denominator).signum() == 0) {
        projX = projX.divide(denominator);
        projY = projY.divide(denominator);
        return new IntPoint(projX.intValue(), projY.intValue());
      }
    }
    return new RationalPoint(projX, projY, denominator);
  }

  /** Returns the signed area of the parallelogramm spanned by the vectors 2 - 1 and this - 1. */
  public double signedArea(IntPoint p1, IntPoint p2) {
    IntVector d21 = p2.differenceBy(p1);
    IntVector d01 = this.differenceBy(p1);
    return d21.determinant(d01);
  }

  /** Calculates the square of the distance between this point and toPoint. */
  public double distanceSquare(IntPoint toPoint) {
    double dx = toPoint.x - this.x;
    double dy = toPoint.y - this.y;
    return dx * dx + dy * dy;
  }

  /** Calculates the distance between this point and toPoint. */
  public double distance(IntPoint toPoint) {
    return Math.sqrt(distanceSquare(toPoint));
  }

  /**
   * Calculates the nearest point to this point on the horizontal or vertical line through other
   * (Snaps this point to on orthogonal line through other).
   */
  public IntPoint orthogonalProjection(IntPoint other) {
    IntPoint result;
    int horizontalDistance = Math.abs(this.x - other.x);
    int verticalDistance = Math.abs(this.y - other.y);
    if (horizontalDistance <= verticalDistance) {
      // projection onto the vertical line through other
      result = new IntPoint(other.x, this.y);
    } else {
      // projection onto the horizontal line through other
      result = new IntPoint(this.x, other.y);
    }
    return result;
  }

  /**
   * Calculates the nearest point to this point on an orthogonal or diagonal line through other
   * (Snaps this point to on 45 degree line through other).
   */
  public IntPoint fortyfiveDegreeProjection(IntPoint other) {
    int dx = this.x - other.x;
    int dy = this.y - other.y;
    double[] distArr = new double[4];
    distArr[0] = Math.abs(dx);
    distArr[1] = Math.abs(dy);
    double diagonal1 = ((double) dy - (double) dx) / 2;
    double diagonal2 = ((double) dy + (double) dx) / 2;
    distArr[2] = Math.abs(diagonal1);
    distArr[3] = Math.abs(diagonal2);
    double minDist = distArr[0];
    for (int i = 1; i < 4; i++) {
      if (distArr[i] < minDist) {
        minDist = distArr[i];
      }
    }
    IntPoint result;
    if (minDist == distArr[0]) {
      // projection onto the vertical line through other
      result = new IntPoint(other.x, this.y);
    } else if (minDist == distArr[1]) {
      // projection onto the horizontal line through other
      result = new IntPoint(this.x, other.y);
    } else if (minDist == distArr[2]) {
      // projection onto the right diagonal line through other
      int diagonalValue = (int) diagonal2;
      result = new IntPoint(other.x + diagonalValue, other.y + diagonalValue);
    } else {
      // projection onto the left diagonal line through other
      int diagonalValue = (int) diagonal1;
      result = new IntPoint(other.x - diagonalValue, other.y + diagonalValue);
    }
    return result;
  }

  /**
   * Calculates a corner point p so that the lines through this point and p and from p to toPoint
   * are multiples of 45 degree, and that the angle at p will be 45 degree. If leftTurn, toPoint
   * will be on the left of the line from this point to p, else on the right. Returns null, if the
   * line from this point to toPoint is already a multiple of 45 degree.
   */
  public IntPoint fortyfiveDegreeCorner(IntPoint toPoint, boolean leftTurn) {
    int dx = toPoint.x - this.x;
    int dy = toPoint.y - this.y;
    IntPoint result;

    // handle the 8 sections between the 45 degree lines

    if (dy > 0 && dy < dx) {
      if (leftTurn) {
        result = new IntPoint(toPoint.x - dy, this.y);
      } else {
        result = new IntPoint(this.x + dy, toPoint.y);
      }
    } else if (dx > 0 && dy > dx) {
      if (leftTurn) {
        result = new IntPoint(toPoint.x, this.y + dx);
      } else {
        result = new IntPoint(this.x, toPoint.y - dx);
      }
    } else if (dx < 0 && dy > -dx) {
      if (leftTurn) {
        result = new IntPoint(this.x, toPoint.y + dx);
      } else {
        result = new IntPoint(toPoint.x, this.y - dx);
      }
    } else if (dy > 0 && dy < -dx) {
      if (leftTurn) {
        result = new IntPoint(this.x - dy, toPoint.y);
      } else {
        result = new IntPoint(toPoint.x + dy, this.y);
      }
    } else if (dy < 0 && dy > dx) {
      if (leftTurn) {
        result = new IntPoint(toPoint.x - dy, this.y);
      } else {
        result = new IntPoint(this.x + dy, toPoint.y);
      }
    } else if (dx < 0 && dy < dx) {
      if (leftTurn) {
        result = new IntPoint(toPoint.x, this.y + dx);
      } else {
        result = new IntPoint(this.x, toPoint.y - dx);
      }
    } else if (dx > 0 && dy < -dx) {
      if (leftTurn) {
        result = new IntPoint(this.x, toPoint.y + dx);
      } else {
        result = new IntPoint(toPoint.x, this.y - dx);
      }
    } else if (dy < 0 && dy > -dx) {
      if (leftTurn) {
        result = new IntPoint(this.x - dy, toPoint.y);
      } else {
        result = new IntPoint(toPoint.x + dy, this.y);
      }
    } else {
      // the line from this point to toPoint is already a multiple of 45 degree
      result = null;
    }
    return result;
  }

  /**
   * Calculates a corner point p so that the lines through this point and p and from p to toPoint
   * are horizontal or vertical, and that the angle at p will be 90 degree. If leftTurn, toPoint
   * will be on the left of the line from this point to p, else on the right. Returns null, if the
   * line from this point to toPoint is already orthogonal.
   */
  public IntPoint ninetyDegreeCorner(IntPoint toPoint, boolean leftTurn) {
    int dx = toPoint.x - this.x;
    int dy = toPoint.y - this.y;
    IntPoint result;

    // handle the 4 quadrants

    if (dx > 0 && dy > 0 || dx < 0 && dy < 0) {
      if (leftTurn) {
        result = new IntPoint(toPoint.x, this.y);
      } else {
        result = new IntPoint(this.x, toPoint.y);
      }
    } else if (dx < 0 && dy > 0 || dx > 0 && dy < 0) {
      if (leftTurn) {
        result = new IntPoint(this.x, toPoint.y);
      } else {
        result = new IntPoint(toPoint.x, this.y);
      }
    } else {
      // the line from this point to toPoint is already orthogonal
      result = null;
    }
    return result;
  }

  @Override
  public int compareX(Point other) {
    return -other.compareX(this);
  }

  @Override
  int compareX(IntPoint other) {
    int result;
    if (this.x > other.x) {
      result = 1;
    } else if (this.x == other.x) {
      result = 0;
    } else {
      result = -1;
    }
    return result;
  }

  @Override
  int compareX(RationalPoint other) {
    return -other.compareX(this);
  }

  @Override
  public int compareY(Point other) {
    return -other.compareY(this);
  }

  @Override
  int compareY(IntPoint other) {
    int result;
    if (this.y > other.y) {
      result = 1;
    } else if (this.y == other.y) {
      result = 0;
    } else {
      result = -1;
    }
    return result;
  }

  @Override
  int compareY(RationalPoint other) {
    return -other.compareY(this);
  }

  @Override
  public String toString() {
    return "(" + this.x + "," + this.y + ")";
  }
}
````

## `java/app/freerouting/geometry/planar/Point.java`

````java
package app.freerouting.geometry.planar;

import java.io.Serializable;
import java.math.BigInteger;

/** Abstract class describing functionality for Points in the plane. */
public abstract sealed class Point implements Serializable permits IntPoint, RationalPoint {

  /** Standard implementation of the zero point. */
  public static final IntPoint ZERO = new IntPoint(0, 0);

  /**
   * Creates an IntPoint from x and y. If x or y is too big for an IntPoint, a RationalPoint is
   * created.
   */
  public static Point getInstance(int x, int y) {
    IntPoint result = new IntPoint(x, y);
    if (Math.abs(x) > Limits.CRIT_INT || Math.abs(y) > Limits.CRIT_INT) {
      return new RationalPoint(result);
    }
    return result;
  }

  /** Factory method for creating a Point from 3 BigIntegers. */
  public static Point getInstance(BigInteger x, BigInteger y, BigInteger z) {
    if (z.signum() < 0) {
      // the dominator z of a RationalPoint is expected to be positive
      x = x.negate();
      y = y.negate();
      z = z.negate();
    }
    if (x.mod(z).signum() == 0) {
      // x and y can be divided by z
      x = x.divide(z);
      y = y.divide(z);
      z = BigInteger.ONE;
    }
    if (z.equals(BigInteger.ONE)) {
      if (x.abs().compareTo(Limits.CRIT_INT_BIG) <= 0
          && y.abs().compareTo(Limits.CRIT_INT_BIG) <= 0) {
        // the Point fits into an IntPoint
        return new IntPoint(x.intValue(), y.intValue());
      }
    }
    return new RationalPoint(x, y, z);
  }

  /** Returns the translation of this point by vector. */
  public abstract Point translateBy(Vector vector);

  abstract Point translateBy(IntVector vector);

  abstract Point translateBy(RationalVector vector);

  /** Returns the difference vector of this point and other. */
  public abstract Vector differenceBy(Point other);

  abstract Vector differenceBy(IntPoint other);

  abstract Vector differenceBy(RationalPoint other);

  /** Approximates the coordinates of this point by float coordinates. */
  public abstract FloatPoint toFloat();

  /** Returns a unique ID for this point for deterministic tie-breaking. */
  public abstract int getId();

  /** Returns true, if this Point is a RationalPoint with denominator z = 0. */
  public abstract boolean isInfinite();

  /** Creates the smallest Box with integer coordinates containing this point. */
  public abstract IntBox surroundingBox();

  /** Creates the smallest Octagon with integer coordinates containing this point. */
  public abstract IntOctagon surroundingOctagon();

  /** Returns true, if this point lies in the interior or on the border of box. */
  public abstract boolean isContainedIn(IntBox box);

  /** Returns the side of a line on which this point lies. */
  public abstract Side sideOf(Line line);

  /**
   * The function returns Side.ON_THE_LEFT, if this Point is on the left of the line from 1 to 2;
   * Side.ON_THE_RIGHT, if this Point is on the right of the line from 1 to 2; and Side.COLLINEAR,
   * if this Point is collinear with 1 and 2.
   */
  public Side sideOf(Point p1, Point p2) {
    Vector v1 = differenceBy(p1);
    Vector v2 = p2.differenceBy(p1);
    return v1.sideOf(v2);
  }

  /** Returns the nearest point to this point on line. */
  public abstract Point perpendicularProjection(Line line);

  /**
   * Calculates the perpendicular direction from this point to line. Returns Direction. NULL, if
   * this point lies on line.
   */
  public Direction perpendicularDirection(Line line) {
    Side side = this.sideOf(line);
    if (side == Side.COLLINEAR) {
      return Direction.NULL;
    }
    Direction result;
    if (side == Side.ON_THE_RIGHT) {
      result = line.direction().turn45Degree(2);
    } else {
      result = line.direction().turn45Degree(6);
    }
    return result;
  }

  /**
   * Returns 1, if this Point has a strict bigger x coordinate than other, 0, if the x coordinates
   * are equal, and -1 otherwise.
   */
  public abstract int compareX(Point other);

  abstract int compareX(IntPoint other);

  abstract int compareX(RationalPoint other);

  /**
   * Returns 1, if this Point has a strict bigger y coordinate than other, 0, if the y coordinates
   * are equal, and -1 otherwise.
   */
  public abstract int compareY(Point other);

  abstract int compareY(IntPoint other);

  abstract int compareY(RationalPoint other);

  /**
   * The function returns compare_x (other), if the result is not 0. Otherwise, it returns compare_y
   * (other).
   */
  @SuppressWarnings("checkstyle:AbbreviationAsWordInName")
  public int compareXY(Point other) {
    int result = compareX(other);
    if (result == 0) {
      result = compareY(other);
    }
    return result;
  }

  /** Turns this point by factor times 90 degree around pole. */
  public Point turn90Degree(int factor, Point pole) {
    Vector v = this.differenceBy(pole);
    v = v.turn90Degree(factor);
    return pole.translateBy(v);
  }

  /** Mirrors this point at the vertical line through pole. */
  public Point mirrorVertical(Point pole) {
    Vector v = this.differenceBy(pole);
    v = v.mirrorAtYAxis();
    return pole.translateBy(v);
  }

  /** Mirrors this point at the horizontal line through pole. */
  public Point mirrorHorizontal(Point pole) {
    Vector v = this.differenceBy(pole);
    v = v.mirrorAtXAxis();
    return pole.translateBy(v);
  }
}
````

## `java/app/freerouting/geometry/planar/Side.java`

````java
package app.freerouting.geometry.planar;

/**
 * Implementation of an enum class Side with the three values ON_THE_LEFT, ON_THE_RIGHT, COLLINEAR.
 */
public final class Side {

  public static final Side ON_THE_LEFT = new Side("onTheLeft");
  public static final Side ON_THE_RIGHT = new Side("onTheRight");
  public static final Side COLLINEAR = new Side("collinear");
  private final String name;

  private Side(String name) {
    this.name = name;
  }

  /**
   * Returns ON_THE_LEFT if value &lt; 0, ON_THE_RIGHT if value &gt; 0, and COLLINEAR if value == 0.
   */
  static Side of(double value) {
    Side result;
    if (value > 0) {
      result = Side.ON_THE_LEFT;
    } else if (value < 0) {
      result = Side.ON_THE_RIGHT;
    } else {
      result = Side.COLLINEAR;
    }
    return result;
  }

  /** Returns the string of this instance. */
  @Override
  public String toString() {
    return name;
  }

  /** Returns the opposite side of this side. */
  public final Side negate() {
    Side result;
    if (this == ON_THE_LEFT) {
      result = ON_THE_RIGHT;
    } else if (this == ON_THE_RIGHT) {
      result = ON_THE_LEFT;
    } else {
      result = this;
    }
    return result;
  }
}
````
