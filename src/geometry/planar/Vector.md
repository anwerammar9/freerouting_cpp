# Java source for `Vector`
Reference Java files for `src/geometry/planar/Vector.h`, `src/geometry/planar/Vector.cpp`:

## `java/app/freerouting/geometry/planar/IntVector.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.datastructures.BigIntAux;
import app.freerouting.datastructures.Signum;
import java.io.Serializable;

/** Implementation of the interface Vector via a tuple of integers. */
public class IntVector extends Vector implements Serializable {

  /** The x coordinate of this vector. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final int x;

  /** The y coordinate of this vector. */
  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final int y;

  /** Creates an IntVector from two integer coordinates. */
  public IntVector(int x, int y) {
    // range check omitted for performance reasons
    this.x = x;
    this.y = y;
  }

  /** Returns true, if this IntVector is equal to ob. */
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
    IntVector otherVector = (IntVector) other;
    return x == otherVector.x && y == otherVector.y;
  }

  /** Returns true, if both coordinates of this vector are 0. */
  @Override
  public final boolean isZero() {
    return x == 0 && y == 0;
  }

  /** Returns the Vector such that this plus this.minus() is zero. */
  @Override
  public Vector negate() {
    return new IntVector(-x, -y);
  }

  @Override
  public boolean isOrthogonal() {
    return x == 0 || y == 0;
  }

  @Override
  public boolean isDiagonal() {
    return Math.abs(x) == Math.abs(y);
  }

  /** Calculates the determinant of the matrix consisting of this Vector and other. */
  public final long determinant(IntVector other) {
    return (long) x * other.y - (long) y * other.x;
  }

  @Override
  public Vector turn90Degree(int factor) {
    int n = factor;
    while (n < 0) {
      n += 4;
    }
    while (n >= 4) {
      n -= 4;
    }
    return switch (n) {
      case 0 -> new IntVector(x, y); // 0 degrees
      case 1 -> new IntVector(-y, x); // 90 degrees
      case 2 -> new IntVector(-x, -y); // 180 degrees
      case 3 -> new IntVector(y, -x); // 270 degrees
      default -> IntVector.ZERO;
    };
  }

  @Override
  public Vector mirrorAtYAxis() {
    return new IntVector(-this.x, this.y);
  }

  @Override
  public Vector mirrorAtXAxis() {
    return new IntVector(this.x, -this.y);
  }

  /** Adds other to this vector. */
  @Override
  public final Vector add(Vector other) {
    return other.add(this);
  }

  @Override
  final Vector add(IntVector other) {
    return new IntVector(x + other.x, y + other.y);
  }

  @Override
  final Vector add(RationalVector other) {
    return other.add(this);
  }

  /** Returns the Point, which results from adding this vector to point. */
  @Override
  final Point addTo(IntPoint point) {
    return new IntPoint(point.x + x, point.y + y);
  }

  @Override
  final Point addTo(RationalPoint point) {
    return point.translateBy(this);
  }

  /**
   * Let L be the line from the Zero Vector to other. The function returns Side.ON_THE_LEFT, if this
   * Vector is on the left of L Side.ON_THE_RIGHT, if this Vector is on the right of L and
   * Side.COLLINEAR, if this Vector is collinear with L.
   */
  @Override
  public Side sideOf(Vector other) {
    Side tmp = other.sideOf(this);
    return tmp.negate();
  }

  @Override
  Side sideOf(IntVector other) {
    double determinant = (double) other.x * y - (double) other.y * x;
    return Side.of(determinant);
  }

  @Override
  Side sideOf(RationalVector other) {
    Side tmp = other.sideOf(this);
    return tmp.negate();
  }

  /**
   * The function returns Signum.POSITIVE, if the scalar product of this vector and other {@literal
   * >} 0, Signum.NEGATIVE, if the scalar product Vector is {@literal <} 0, and Signum.ZERO, if the
   * scalar product is equal 0.
   */
  @Override
  public Signum projection(Vector other) {
    return other.projection(this);
  }

  @Override
  Signum projection(IntVector other) {
    double tmp = (double) x * other.x + (double) y * other.y;
    return Signum.of(tmp);
  }

  @Override
  Signum projection(RationalVector other) {
    return other.projection(this);
  }

  @Override
  public double scalarProduct(Vector other) {
    return other.scalarProduct(this);
  }

  @Override
  double scalarProduct(IntVector other) {
    return (double) x * other.x + (double) y * other.y;
  }

  @Override
  double scalarProduct(RationalVector other) {
    return other.scalarProduct(this);
  }

  /** Converts this vector to a PointFloat. */
  @Override
  public FloatPoint toFloat() {
    return new FloatPoint(x, y);
  }

  @Override
  public Vector changeLengthApprox(double length) {
    FloatPoint newPoint = this.toFloat().changeSize(length);
    return newPoint.round().differenceBy(Point.ZERO);
  }

  @Override
  Direction toNormalizedDirection() {
    int dx = x;
    int dy = y;

    int gcd = BigIntAux.binaryGcd(Math.abs(dx), Math.abs(dy));
    if (gcd > 1) {
      dx /= gcd;
      dy /= gcd;
    }
    return new IntDirection(dx, dy);
  }
}
````

## `java/app/freerouting/geometry/planar/Line.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.datastructures.Signum;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.math.BigInteger;

/** Implements functionality for lines in the plane. */
public class Line implements Comparable<Line>, Serializable {

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final Point a;

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final Point b;

  private transient Direction dir; // should only be accessed from getDirection().

  /** Creates a directed Line from two points. */
  public Line(Point a, Point b) {
    this.a = a;
    this.b = b;
    this.dir = null;
    if (!(a instanceof IntPoint && b instanceof IntPoint)) {
      FRLogger.warn("Line(a, b) only implemented for IntPoints till now");
    }
  }

  /** Creates a directed Line from four integer coordinates. */
  public Line(int ax, int ay, int bx, int by) {
    this.a = new IntPoint(ax, ay);
    this.b = new IntPoint(bx, by);
    this.dir = null;
  }

  /** Creates a directed Line from a point and a direction. */
  public Line(Point a, Direction dir) {
    this.a = a;
    this.b = a.translateBy(dir.getVector());
    this.dir = dir;
    if (!(a instanceof IntPoint && b instanceof IntPoint)) {
      FRLogger.warn("Line(a, dir) only implemented for IntPoints till now");
    }
  }

  /** Creates a directed line from an IntPoint and an IntDirection. */
  public static Line getInstance(Point a, Direction dir) {
    Point b = a.translateBy(dir.getVector());
    return new Line(a, b);
  }

  /** Returns true if this and ob define the same line. */
  public int getId() {
    return 31 * a.getId() + b.getId();
  }

  @Override
  public final boolean equals(Object other) {
    if (this == other) {
      return true;
    }
    if (other == null) {
      return false;
    }
    if (!(other instanceof Line otherLine)) {
      return false;
    }
    if (sideOf(otherLine.a) != Side.COLLINEAR) {
      return false;
    }
    if (sideOf(otherLine.b) != Side.COLLINEAR) {
      return false;
    }
    Vector dir1 = b.differenceBy(a);
    Vector dir2 = otherLine.b.differenceBy(otherLine.a);
    return dir1.projection(dir2) == Signum.POSITIVE;
  }

  /**
   * Returns true, if this and other define the same line. Is designed for good performance, but
   * works only for lines consisting of IntPoints.
   */
  public final boolean fastEquals(Line other) {
    IntPoint thisA = (IntPoint) a;
    IntPoint thisB = (IntPoint) b;
    IntPoint otherA = (IntPoint) other.a;
    double dx1 = otherA.x - thisA.x;
    double dy1 = otherA.y - thisA.y;
    double dx2 = thisB.x - thisA.x;
    double dy2 = thisB.y - thisA.y;
    double det = dx1 * dy2 - dx2 * dy1;
    if (det != 0) {
      return false;
    }
    return direction().equals(other.direction());
  }

  /** Gets the direction of this directed line. */
  public Direction direction() {
    if (dir == null) {
      Vector d = b.differenceBy(a);
      dir = Direction.getInstance(d);
    }
    return dir;
  }

  /**
   * The function returns Side.ON_THE_LEFT, if this Line is on the left of point, Side.ON_THE_RIGHT,
   * if this Line is on the right of point and Side.COLLINEAR, if this Line contains point.
   */
  public Side sideOf(Point point) {
    Side result = point.sideOf(this);
    return result.negate();
  }

  /**
   * Returns Side.COLLINEAR, if point is on the line with tolerance tolerance. Otherwise,
   * Side.ON_THE_LEFT, if this line is on the left of point, or Side.ON_THE_RIGHT, if this line is
   * on the right of point,
   */
  public Side sideOf(FloatPoint point, double tolerance) {
    // only implemented for IntPoint lines for performance reasons
    IntPoint thisA = (IntPoint) a;
    IntPoint thisB = (IntPoint) b;
    double det =
        (thisB.y - thisA.y) * (point.x - thisA.x) - (thisB.x - thisA.x) * (point.y - thisA.y);
    Side result;
    if (det - tolerance > 0) {
      result = Side.ON_THE_LEFT;
    } else if (det + tolerance < 0) {
      result = Side.ON_THE_RIGHT;
    } else {
      result = Side.COLLINEAR;
    }

    return result;
  }

  /**
   * Returns Side.ON_THE_LEFT, if this line is on the left of point, Side.ON_THE_RIGHT, if this line
   * is on the right of point, Side.COLLINEAR otherwise.
   */
  public Side sideOf(FloatPoint point) {
    return sideOf(point, 0);
  }

  /**
   * Returns Side.ON_THE_LEFT, if this line is on the left of the intersection of 1 and 2,
   * Side.ON_THE_RIGHT, if this line is on the right of the intersection, and Side.COLLINEAR, if all
   * 3 lines intersect in exactly 1 point.
   */
  public Side sideOfIntersection(Line p1, Line p2) {

    FloatPoint intersectionApprox = p1.intersectionApprox(p2);
    Side result = this.sideOf(intersectionApprox, 1.0);
    if (result == Side.COLLINEAR) {
      // Previous calculation was with FloatPoints and a tolerance
      // for performance reasons. Make an exact check for
      // collinearity now with class Point instead of FloatPoint.
      Point intersection = p1.intersection(p2);
      result = this.sideOf(intersection);
    }
    return result;
  }

  /** Looks, if all interior points of tile are on the right side of this line. */
  public boolean isOnTheLeft(TileShape tile) {
    for (int i = 0; i < tile.borderLineCount(); i++) {
      if (this.sideOf(tile.corner(i)) == Side.ON_THE_RIGHT) {
        return false;
      }
    }
    return true;
  }

  /** Looks, if all interior points of tile are on the left side of this line. */
  public boolean isOnTheRight(TileShape tile) {
    for (int i = 0; i < tile.borderLineCount(); i++) {
      if (this.sideOf(tile.corner(i)) == Side.ON_THE_LEFT) {
        return false;
      }
    }
    return true;
  }

  /**
   * Returns the signed distance of this line from point. The result will be positive, if the line
   * is on the left of point, else negative.
   */
  public double signedDistance(FloatPoint point) {
    // only implemented for IntPoint lines for performance reasons
    IntPoint thisA = (IntPoint) a;
    IntPoint thisB = (IntPoint) b;
    double dx = thisB.x - thisA.x;
    double dy = thisB.y - thisA.y;
    double det = dy * (point.x - thisA.x) - dx * (point.y - thisA.y);
    // area of the parallelogramm spanned by the 3 points
    double length = Math.sqrt(dx * dx + dy * dy);
    return det / length;
  }

  /**
   * Returns true if the two lines define the same set of points, but may have opposite directions.
   */
  public boolean overlaps(Line other) {
    return sideOf(other.a) == Side.COLLINEAR && sideOf(other.b) == Side.COLLINEAR;
  }

  /** Returns the line defining the same set of points, but with opposite direction. */
  public Line opposite() {
    return new Line(b, a);
  }

  /**
   * Returns the intersection point of the 2 lines. If the lines are parallel result.isInfinite()
   * will be true.
   */
  public Point intersection(Line other) {
    // this function is at the moment only implemented for lines
    // consisting of IntPoints.
    // The general implementation is still missing.
    IntVector delta1 = (IntVector) b.differenceBy(a);
    IntVector delta2 = (IntVector) other.b.differenceBy(other.a);
    // Separate handling for orthogonal and 45 degree lines for better performance
    if (delta1.x == 0) { // this line is vertical
      if (delta2.y == 0) { // other line is horizontal
        return new IntPoint(((IntPoint) this.a).x, ((IntPoint) other.a).y);
      }
      if (delta2.x == delta2.y) { // other line is right diagonal
        int thisX = ((IntPoint) this.a).x;
        IntPoint otherA = (IntPoint) other.a;
        return new IntPoint(thisX, otherA.y + thisX - otherA.x);
      }
      if (delta2.x == -delta2.y) { // other line is left diagonal
        int thisX = ((IntPoint) this.a).x;
        IntPoint otherA = (IntPoint) other.a;
        return new IntPoint(thisX, otherA.y + otherA.x - thisX);
      }
    } else if (delta1.y == 0) { // this line is horizontal
      if (delta2.x == 0) { // other line is vertical
        return new IntPoint(((IntPoint) other.a).x, ((IntPoint) this.a).y);
      }
      if (delta2.x == delta2.y) { // other line is right diagonal
        int thisYcoordinate = ((IntPoint) this.a).y;
        IntPoint otherA = (IntPoint) other.a;
        return new IntPoint(otherA.x + thisYcoordinate - otherA.y, thisYcoordinate);
      }
      if (delta2.x == -delta2.y) { // other line is left diagonal
        int thisYcoordinate = ((IntPoint) this.a).y;
        IntPoint otherA = (IntPoint) other.a;
        return new IntPoint(otherA.x + otherA.y - thisYcoordinate, thisYcoordinate);
      }
    } else if (delta1.x == delta1.y) { // this line is right diagonal
      if (delta2.x == 0) { // other line is vertical
        int otherX = ((IntPoint) other.a).x;
        IntPoint thisA = (IntPoint) this.a;
        return new IntPoint(otherX, thisA.y + otherX - thisA.x);
      }
      if (delta2.y == 0) { // other line is horizontal
        int otherY = ((IntPoint) other.a).y;
        IntPoint thisA = (IntPoint) this.a;
        return new IntPoint(thisA.x + otherY - thisA.y, otherY);
      }
    } else if (delta1.x == -delta1.y) { // this line is left diagonal
      if (delta2.x == 0) { // other line is vertical
        int otherX = ((IntPoint) other.a).x;
        IntPoint thisA = (IntPoint) this.a;
        return new IntPoint(otherX, thisA.y + thisA.x - otherX);
      }
      if (delta2.y == 0) { // other line is horizontal
        int otherY = ((IntPoint) other.a).y;
        IntPoint thisA = (IntPoint) this.a;
        return new IntPoint(thisA.x + thisA.y - otherY, otherY);
      }
    }

    BigInteger det1 = BigInteger.valueOf(((IntPoint) a).determinant((IntPoint) b));
    BigInteger det2 = BigInteger.valueOf(((IntPoint) other.a).determinant((IntPoint) other.b));
    BigInteger det = BigInteger.valueOf(delta2.determinant(delta1));
    BigInteger tmp1 = det1.multiply(BigInteger.valueOf(delta2.x));
    BigInteger tmp2 = det2.multiply(BigInteger.valueOf(delta1.x));
    BigInteger isX = tmp1.subtract(tmp2);
    tmp1 = det1.multiply(BigInteger.valueOf(delta2.y));
    tmp2 = det2.multiply(BigInteger.valueOf(delta1.y));
    BigInteger isY = tmp1.subtract(tmp2);
    int signum = det.signum();
    if (signum != 0) {
      if (signum < 0) {
        det = det.negate();
        isX = isX.negate();
        isY = isY.negate();
      }
      if (isX.mod(det).signum() == 0 && isY.mod(det).signum() == 0) {
        isX = isX.divide(det);
        isY = isY.divide(det);
        if (Math.abs(isX.doubleValue()) <= Limits.CRIT_INT
            && Math.abs(isY.doubleValue()) <= Limits.CRIT_INT) {
          return new IntPoint(isX.intValue(), isY.intValue());
        }
        det = BigInteger.ONE;
      }
    }
    return new RationalPoint(isX, isY, det);
  }

  /**
   * Returns an approximation of the intersection of the 2 lines by a FloatPoint. If the lines are
   * parallel the result coordinates will be Integer.MAX_VALUE. Useful in situations where
   * performance is more important than accuracy.
   */
  public FloatPoint intersectionApprox(Line other) {
    // this function is at the moment only implemented for lines
    // consisting of IntPoints.
    // The general implementation is still missing.
    IntPoint thisA = (IntPoint) a;
    IntPoint thisB = (IntPoint) b;
    IntPoint otherA = (IntPoint) other.a;
    IntPoint otherB = (IntPoint) other.b;
    double d1x = thisB.x - thisA.x;
    double d1y = thisB.y - thisA.y;
    double d2x = otherB.x - otherA.x;
    double d2y = otherB.y - otherA.y;
    double det1 = (double) thisA.x * thisB.y - (double) thisA.y * thisB.x;
    double det2 = (double) otherA.x * otherB.y - (double) otherA.y * otherB.x;
    double det = d2x * d1y - d2y * d1x;
    double isX;
    double isY;
    if (det == 0) {
      isX = Integer.MAX_VALUE;
      isY = Integer.MAX_VALUE;
    } else {
      isX = (d2x * det1 - d1x * det2) / det;
      isY = (d2y * det1 - d1y * det2) / det;
    }
    return new FloatPoint(isX, isY);
  }

  /** Returns the perpendicular projection of point onto this line. */
  public Point perpendicularProjection(Point point) {
    return point.perpendicularProjection(this);
  }

  /**
   * Translates the line perpendicular by dist. If dist {@literal >} 0, the line is translated to
   * the left; otherwise, it is translated to the right.
   */
  public Line translate(double dist) {
    // this function is at the moment only implemented for lines
    // consisting of IntPoints.
    // The general implementation is still missing.
    IntPoint ai = (IntPoint) a;
    IntVector v = (IntVector) direction().getVector();
    double vxvx = (double) v.x * v.x;
    double vyvy = (double) v.y * v.y;
    double length = Math.sqrt(vxvx + vyvy);
    IntPoint newA;
    if (vxvx <= vyvy) {
      // translate along the x axis
      int relX = (int) Math.round((dist * length) / v.y);
      newA = new IntPoint(ai.x - relX, ai.y);
    } else {
      // translate along the  y axis
      int relY = (int) Math.round((dist * length) / v.x);
      newA = new IntPoint(ai.x, ai.y + relY);
    }
    return Line.getInstance(newA, direction());
  }

  /** Translates the line by vector. */
  public Line translateBy(Vector vector) {
    if (vector.equals(Vector.ZERO)) {
      return this;
    }
    Point newA = a.translateBy(vector);
    Point newB = b.translateBy(vector);
    return new Line(newA, newB);
  }

  /** Returns true if the line is axis-parallel. */
  public boolean isOrthogonal() {
    return direction().isOrthogonal();
  }

  /** Returns true if this line is diagonal. */
  public boolean isDiagonal() {
    return direction().isDiagonal();
  }

  /** Returns true if the direction of this line is a multiple of 45 degrees. */
  public boolean isMultipleOf45Degree() {
    return direction().isMultipleOf45Degree();
  }

  /** Checks if this line and other are parallel. */
  public boolean isParallel(Line other) {
    return this.direction().sideOf(other.direction()) == Side.COLLINEAR;
  }

  /** Checks if this line and other are perpendicular. */
  public boolean isPerpendicular(Line other) {
    Vector v1 = direction().getVector();
    Vector v2 = other.direction().getVector();
    return v1.projection(v2) == Signum.ZERO;
  }

  /** Returns true if this and ob define the same line. */
  public boolean isEqualOrOpposite(Line other) {

    return sideOf(other.a) == Side.COLLINEAR && sideOf(other.b) == Side.COLLINEAR;
  }

  /** Calculates the cosine of the angle between this line and other. */
  public double cosAngle(Line other) {
    Vector v1 = b.differenceBy(a);
    Vector v2 = other.b.differenceBy(other.a);
    return v1.cosAngle(v2);
  }

  /**
   * A line l_1 is defined bigger than a line l_2, if the direction of l_1 is bigger than the
   * direction of l_2. Implements the comparable interface. Throws a cast exception, if other is not
   * a Line. Fast implementation only for lines consisting of IntPoints because of critical
   * performance
   */
  @Override
  public int compareTo(Line other) {
    IntPoint thisA = (IntPoint) a;
    IntPoint thisB = (IntPoint) b;
    IntPoint otherA = (IntPoint) other.a;
    IntPoint otherB = (IntPoint) other.b;
    int dx1 = thisB.x - thisA.x;
    int dy1 = thisB.y - thisA.y;
    int dx2 = otherB.x - otherA.x;
    int dy2 = otherB.y - otherA.y;
    if (dy1 > 0) {
      if (dy2 < 0) {
        return -1;
      }
      if (dy2 == 0) {
        if (dx2 > 0) {
          return 1;
        }
        return -1;
      }
    } else if (dy1 < 0) {
      if (dy2 >= 0) {
        return 1;
      }
    } else { // dy1 == 0
      if (dx1 > 0) {
        if (dy2 != 0 || dx2 < 0) {
          return -1;
        }
        return 0;
      }
      // dx1 < 0
      if (dy2 > 0 || dy2 == 0 && dx2 > 0) {
        return 1;
      }
      if (dy2 < 0) {
        return -1;
      }
      return 0;
    }

    // now this direction and other are located in the same
    // open horizontal half plane

    double determinant = (double) dx2 * dy1 - (double) dy2 * dx1;
    return Signum.asInt(determinant);
  }

  /**
   * Calculates an approximation of the function value of this line at x, if the line is not
   * vertical.
   */
  public double functionValueApprox(double x) {
    FloatPoint p1 = a.toFloat();
    FloatPoint p2 = b.toFloat();
    double dx = p2.x - p1.x;
    if (dx == 0) {
      FRLogger.warn("function_value_approx: line is vertical");
      return 0;
    }
    double dy = p2.y - p1.y;
    double det = p1.x * p2.y - p2.x * p1.y;
    return (dy * x - det) / dx;
  }

  /**
   * Calculates an approximation of the function value in y of this line at y, if the line is not
   * horizontal.
   */
  @SuppressWarnings("checkstyle:AbbreviationAsWordInName")
  public double functionInYValueApprox(double y) {
    FloatPoint p1 = a.toFloat();
    FloatPoint p2 = b.toFloat();
    double dy = p2.y - p1.y;
    if (dy == 0) {
      FRLogger.warn("function_in_y_value_approx: line is horizontal");
      return 0;
    }
    double dx = p2.x - p1.x;
    double det = p1.x * p2.y - p2.x * p1.y;
    return (dx * y + det) / dy;
  }

  /**
   * Calculates the direction from fromPoint to the nearest point on this line to froPoint. Returns
   * null, if fromPoint is contained in this line.
   */
  public Direction perpendicularDirection(Point fromPoint) {
    Side lineSide = this.sideOf(fromPoint);
    if (lineSide == Side.COLLINEAR) {
      return null;
    }
    Direction dir1 = this.direction().turn45Degree(2);
    Direction dir2 = this.direction().turn45Degree(6);

    Point checkPoint1 = fromPoint.translateBy(dir1.getVector());
    if (this.sideOf(checkPoint1) != lineSide) {
      return dir1;
    }
    Point checkPoint2 = fromPoint.translateBy(dir2.getVector());
    if (this.sideOf(checkPoint2) != lineSide) {
      return dir2;
    }
    FloatPoint nearestLinePoint = fromPoint.toFloat().projectionApprox(this);
    Direction result;
    if (nearestLinePoint.distanceSquare(checkPoint1.toFloat())
        <= nearestLinePoint.distanceSquare(checkPoint2.toFloat())) {
      result = dir1;
    } else {
      result = dir2;
    }
    return result;
  }

  /** Turns this line by factor times 90 degree around pole. */
  public Line turn90Degree(int factor, IntPoint pole) {
    Point newA = a.turn90Degree(factor, pole);
    Point newB = b.turn90Degree(factor, pole);
    return new Line(newA, newB);
  }

  /** Mirrors this line at the vertical line through pole. */
  public Line mirrorVertical(IntPoint pole) {
    Point newA = b.mirrorVertical(pole);
    Point newB = a.mirrorVertical(pole);
    return new Line(newA, newB);
  }

  /** Mirrors this line at the horizontal line through pole. */
  public Line mirrorHorizontal(IntPoint pole) {
    Point newA = b.mirrorHorizontal(pole);
    Point newB = a.mirrorHorizontal(pole);
    return new Line(newA, newB);
  }

  /** Returns the Euclidean length of this line. */
  public float length() {
    IntPoint ipa = (IntPoint) a;
    IntPoint ipb = (IntPoint) b;

    return (float) Math.sqrt((ipb.x - ipa.x) * (ipb.x - ipa.x) + (ipb.y - ipa.y) * (ipb.y - ipa.y));
  }
}
````

## `java/app/freerouting/geometry/planar/Vector.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.datastructures.Signum;
import java.io.Serializable;
import java.math.BigInteger;

/**
 * Abstract class describing functionality of Vectors. Vectors are used for translating Points in
 * the plane.
 */
public abstract class Vector implements Serializable {

  /** Standard implementation of the zero vector. */
  public static final IntVector ZERO = new IntVector(0, 0);

  /** Creates a Vector (x, y) in the plane. */
  public static Vector getInstance(int x, int y) {
    IntVector result = new IntVector(x, y);
    if (Math.abs(x) > Limits.CRIT_INT || Math.abs(y) > Limits.CRIT_INT) {
      return new RationalVector(result);
    }
    return result;
  }

  /**
   * Creates a 2-dimensional Vector from the 3 input values. If z != 0 it correspondents to the
   * Vector in the plane with rational number coordinates (x / z, y / z).
   */
  public static Vector getInstance(BigInteger x, BigInteger y, BigInteger z) {
    if (z.signum() < 0) {
      // the dominator z of a RationalVector is expected to be positive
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
        return new IntVector(x.intValue(), y.intValue());
      }
    }
    return new RationalVector(x, y, z);
  }

  /** Returns true, if this vector is equal to the zero vector. */
  public abstract boolean isZero();

  /** Returns the Vector such that this plus this.negate() is zero. */
  public abstract Vector negate();

  /** Adds other to this vector. */
  public abstract Vector add(Vector other);

  abstract Vector add(IntVector other);

  abstract Vector add(RationalVector other);

  /**
   * Let L be the line from the Zero Vector to other. The function returns Side.ON_THE_LEFT, if this
   * Vector is on the left of L Side.ON_THE_RIGHT, if this Vector is on the right of L and
   * Side.COLLINEAR, if this Vector is collinear with L.
   */
  public abstract Side sideOf(Vector other);

  abstract Side sideOf(IntVector other);

  abstract Side sideOf(RationalVector other);

  /** Returns true, if the vector is horizontal or vertical. */
  public abstract boolean isOrthogonal();

  /** Returns true, if the vector is diagonal. */
  public abstract boolean isDiagonal();

  /** Returns true, if the vector is orthogonal or diagonal. */
  public boolean isMultipleOf45Degree() {
    return isOrthogonal() || isDiagonal();
  }

  /**
   * The function returns Signum.POSITIVE, if the scalar product of this vector and other {@literal
   * >} 0, Signum.NEGATIVE, if the scalar product Vector is {@literal <} 0, and Signum.ZERO, if the
   * scalar product is equal 0.
   */
  public abstract Signum projection(Vector other);

  abstract Signum projection(IntVector other);

  abstract Signum projection(RationalVector other);

  /** Returns an approximation of the scalar product of this vector with other by a double. */
  public abstract double scalarProduct(Vector other);

  abstract double scalarProduct(IntVector other);

  abstract double scalarProduct(RationalVector other);

  /** Approximates the coordinates of this vector by float coordinates. */
  public abstract FloatPoint toFloat();

  /** Turns this vector by factor times 90 degree. */
  public abstract Vector turn90Degree(int factor);

  /** Mirrors this vector at the x axis. */
  @SuppressWarnings("checkstyle:AbbreviationAsWordInName")
  public abstract Vector mirrorAtXAxis();

  /** Mirrors this vector at the y axis. */
  @SuppressWarnings("checkstyle:AbbreviationAsWordInName")
  public abstract Vector mirrorAtYAxis();

  /** Returns an approximation of the Euclidean length of this vector. */
  public double lengthApprox() {
    return this.toFloat().size();
  }

  /**
   * Returns an approximation of the cosinus of the angle between this vector and other by a double.
   */
  public double cosAngle(Vector other) {
    double result = this.scalarProduct(other);
    result /= this.toFloat().size() * other.toFloat().size();
    return result;
  }

  /** Returns an approximation of the signed angle between this vector and other. */
  public double angleApprox(Vector other) {
    double result = Math.acos(cosAngle(other));
    if (this.sideOf(other) == Side.ON_THE_LEFT) {
      result = -result;
    }
    return result;
  }

  /** Returns an approximation of the signed angle between this vector and the x axis. */
  public double angleApprox() {
    Vector other = new IntVector(1, 0);
    return other.angleApprox(this);
  }

  /** Returns an approximation vector of this vector with the same direction and length length. */
  public abstract Vector changeLengthApprox(double length);

  abstract Direction toNormalizedDirection();

  abstract Point addTo(IntPoint point);

  abstract Point addTo(RationalPoint point);
}
````
