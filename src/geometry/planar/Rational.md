# Java source for `Rational`
Reference Java files for `src/geometry/planar/Rational.h`, `src/geometry/planar/Rational.cpp`:

## `java/app/freerouting/geometry/planar/RationalPoint.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.datastructures.BigIntAux;
import java.io.Serializable;
import java.math.BigInteger;

/**
 * Implementation of points in the projective plane represented by 3 coordinates x, y, z, which are
 * infinite precision integers. Two projective points (x1, y1, z1) and (x2, y2 z2) are equal, if
 * they are located on the same line through the zero point, that means, there exist a number r with
 * x2 = r*x1, y2 = r*y1 and z2 = r*z1. The affine Point with rational coordinates represented by the
 * projective Point (x, y, z) is (x/z, y/z). The projective plane with integer coordinates contains
 * in addition to the affine plane with rational coordinates the so-called line at infinity, which
 * consist of all projective points (x, y, z) with z = 0.
 */
public final class RationalPoint extends Point implements Serializable {

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  final BigInteger x;

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  final BigInteger y;

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  final BigInteger z;

  /**
   * Creates a RationalPoint from 3 BigIntegers x, y and z. They represent the 2-dimensional point
   * with the rational number Tuple ( x / z , y / z). Throws IllegalArgumentException if denominator
   * z is <= 0
   */
  RationalPoint(BigInteger x, BigInteger y, BigInteger z) {
    this.x = x;
    this.y = y;
    this.z = z;
    if (z.signum() < 0) {
      throw new IllegalArgumentException("RationalPoint: z is expected to be >= 0");
    }
  }

  /** Creates a RationalPoint from an IntPoint. */
  RationalPoint(IntPoint point) {
    x = BigInteger.valueOf(point.x);
    y = BigInteger.valueOf(point.y);
    z = BigInteger.ONE;
  }

  /** Approximates the coordinates of this point by float coordinates. */
  @Override
  public FloatPoint toFloat() {
    double xd = x.doubleValue();
    double yd = y.doubleValue();
    double zd = z.doubleValue();
    if (zd == 0) {
      xd = Float.MAX_VALUE;
      yd = Float.MAX_VALUE;
    } else {
      xd /= zd;
      yd /= zd;
    }

    return new FloatPoint(xd, yd);
  }

  @Override
  public int getId() {
    int result = x.hashCode();
    result = 31 * result + y.hashCode();
    return 31 * result + z.hashCode();
  }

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
    RationalPoint otherPoint = (RationalPoint) other;
    BigInteger det = BigIntAux.determinant(x, otherPoint.x, z, otherPoint.z);
    if (det.signum() != 0) {
      return false;
    }
    det = BigIntAux.determinant(y, otherPoint.y, z, otherPoint.z);
    return det.signum() == 0;
  }

  @Override
  public int hashCode() {
    if (z.signum() == 0) {
      return 0;
    }
    BigInteger gcd = x.abs().gcd(y.abs()).gcd(z);
    BigInteger rx = x;
    BigInteger ry = y;
    BigInteger rz = z;
    if (gcd.compareTo(BigInteger.ONE) > 0) {
      rx = x.divide(gcd);
      ry = y.divide(gcd);
      rz = z.divide(gcd);
    }
    int result = rx.hashCode();
    result = 31 * result + ry.hashCode();
    return 31 * result + rz.hashCode();
  }

  @Override
  public boolean isInfinite() {
    return z.signum() == 0;
  }

  @Override
  public IntBox surroundingBox() {
    FloatPoint fp = toFloat();
    int llx = (int) Math.floor(fp.x);
    int lly = (int) Math.floor(fp.y);
    int urx = (int) Math.ceil(fp.x);
    int ury = (int) Math.ceil(fp.y);
    return new IntBox(llx, lly, urx, ury);
  }

  @Override
  public IntOctagon surroundingOctagon() {
    FloatPoint fp = toFloat();
    int lx = (int) Math.floor(fp.x);
    int ly = (int) Math.floor(fp.y);
    int rx = (int) Math.ceil(fp.x);
    int uy = (int) Math.ceil(fp.y);

    double tmp = fp.x - fp.y;
    int ulx = (int) Math.floor(tmp);
    int lrx = (int) Math.ceil(tmp);

    tmp = fp.x + fp.y;
    int llx = (int) Math.floor(tmp);
    int urx = (int) Math.ceil(tmp);
    return new IntOctagon(lx, ly, rx, uy, ulx, lrx, llx, urx);
  }

  @Override
  public boolean isContainedIn(IntBox box) {
    BigInteger tmp = BigInteger.valueOf(box.ll.x).multiply(z);
    if (x.compareTo(tmp) < 0) {
      return false;
    }
    tmp = BigInteger.valueOf(box.ll.y).multiply(z);
    if (y.compareTo(tmp) < 0) {
      return false;
    }
    tmp = BigInteger.valueOf(box.ur.x).multiply(z);
    if (x.compareTo(tmp) > 0) {
      return false;
    }
    tmp = BigInteger.valueOf(box.ur.y).multiply(z);
    return y.compareTo(tmp) <= 0;
  }

  /** Returns the translation of this point by vector. */
  @Override
  public Point translateBy(Vector vector) {
    if (vector.equals(Vector.ZERO)) {
      return this;
    }
    return vector.addTo(this);
  }

  @Override
  Point translateBy(IntVector vector) {
    RationalVector rationalVector = new RationalVector(vector);
    return translateBy(rationalVector);
  }

  @Override
  Point translateBy(RationalVector vector) {
    BigInteger[] v1 = new BigInteger[3];
    v1[0] = x;
    v1[1] = y;
    v1[2] = z;

    BigInteger[] v2 = new BigInteger[3];
    v2[0] = vector.x;
    v2[1] = vector.y;
    v2[2] = vector.z;
    BigInteger[] result = BigIntAux.addRationalCoordinates(v1, v2);
    return new RationalPoint(result[0], result[1], result[2]);
  }

  /** Returns the difference vector of this point and other. */
  @Override
  public Vector differenceBy(Point other) {
    Vector tmp = other.differenceBy(this);
    return tmp.negate();
  }

  @Override
  Vector differenceBy(IntPoint other) {
    RationalPoint rationalOther = new RationalPoint(other);
    return differenceBy(rationalOther);
  }

  @Override
  Vector differenceBy(RationalPoint other) {
    BigInteger[] v1 = new BigInteger[3];
    v1[0] = x;
    v1[1] = y;
    v1[2] = z;

    BigInteger[] v2 = new BigInteger[3];
    v2[0] = other.x.negate();
    v2[1] = other.y.negate();
    v2[2] = other.z;
    BigInteger[] result = BigIntAux.addRationalCoordinates(v1, v2);
    return new RationalVector(result[0], result[1], result[2]);
  }

  /**
   * The function returns Side.ON_THE_LEFT, if this Point is on the left of the line from 1 to 2;
   * Side.ON_THE_RIGHT, if this Point is on the right f the line from 1 to 2; and Side.COLLINEAR, if
   * this Point is collinear with 1 and 2.
   */
  @Override
  public Side sideOf(Point p1, Point p2) {
    Vector v1 = differenceBy(p1);
    Vector v2 = p2.differenceBy(p1);
    return v1.sideOf(v2);
  }

  @Override
  public Side sideOf(Line line) {
    return sideOf(line.a, line.b);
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

    BigInteger tmp1 = vxvx.multiply(x);
    BigInteger tmp2 = vxvy.multiply(y);
    tmp1 = tmp1.add(tmp2);
    tmp2 = det.multiply(BigInteger.valueOf(v.y));
    tmp2 = tmp2.multiply(z);
    BigInteger projX = tmp1.add(tmp2);

    tmp1 = vxvy.multiply(x);
    tmp2 = vyvy.multiply(y);
    tmp1 = tmp1.add(tmp2);
    tmp2 = det.multiply(BigInteger.valueOf(v.x));
    tmp2 = tmp2.multiply(z);
    BigInteger projY = tmp1.add(tmp2);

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
        if (projX.abs().compareTo(Limits.CRIT_INT_BIG) <= 0
            && projY.abs().compareTo(Limits.CRIT_INT_BIG) <= 0) {
          return new IntPoint(projX.intValue(), projY.intValue());
        }
        denominator = BigInteger.ONE;
      }
    }
    return new RationalPoint(projX, projY, denominator);
  }

  @Override
  public int compareX(Point other) {
    return -other.compareX(this);
  }

  @Override
  int compareX(RationalPoint other) {
    BigInteger tmp1 = this.x.multiply(other.z);
    BigInteger tmp2 = other.x.multiply(this.z);
    return tmp1.compareTo(tmp2);
  }

  @Override
  int compareX(IntPoint other) {
    BigInteger tmp1 = this.z.multiply(BigInteger.valueOf(other.x));
    return this.x.compareTo(tmp1);
  }

  @Override
  public int compareY(Point other) {
    return -other.compareY(this);
  }

  @Override
  int compareY(RationalPoint other) {
    BigInteger tmp1 = this.y.multiply(other.z);
    BigInteger tmp2 = other.y.multiply(this.z);
    return tmp1.compareTo(tmp2);
  }

  @Override
  int compareY(IntPoint other) {
    BigInteger tmp1 = this.z.multiply(BigInteger.valueOf(other.y));
    return this.y.compareTo(tmp1);
  }
}
````

## `java/app/freerouting/geometry/planar/RationalVector.java`

````java
package app.freerouting.geometry.planar;

import app.freerouting.datastructures.BigIntAux;
import app.freerouting.datastructures.Signum;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.math.BigInteger;

/**
 * Analog RationalPoint, but implementing the functionality of a Vector instead of the functionality
 * of a Point.
 */
public class RationalVector extends Vector implements Serializable {

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final BigInteger x;

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final BigInteger y;

  @SuppressWarnings("checkstyle:GoogleNonConstantFieldName")
  public final BigInteger z;

  /**
   * Creates a RationalVector from 3 BigIntegers x, y and z. They represent the 2-dimensional Vector
   * with the rational number Tuple ( x / z , y / z).
   */
  public RationalVector(BigInteger x, BigInteger y, BigInteger z) {
    if (z.signum() >= 0) {
      this.x = x;
      this.y = y;
      this.z = z;

    } else {
      this.x = x.negate();
      this.y = y.negate();
      this.z = z.negate();
    }
  }

  /** Creates a RationalVector from an IntVector. */
  RationalVector(IntVector vector) {
    x = BigInteger.valueOf(vector.x);
    y = BigInteger.valueOf(vector.y);
    z = BigInteger.ONE;
  }

  /** Returns true, if the x and y coordinates of this vector are 0. */
  @Override
  public final boolean isZero() {
    return x.signum() == 0 && y.signum() == 0;
  }

  /** Returns true, if this RationalVector is equal to ob. */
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
    RationalVector otherVector = (RationalVector) other;
    BigInteger det = BigIntAux.determinant(x, otherVector.x, z, otherVector.z);
    if (det.signum() != 0) {
      return false;
    }
    det = BigIntAux.determinant(y, otherVector.y, z, otherVector.z);
    return det.signum() == 0;
  }

  /** Returns the Vector such that this plus this.minus() is zero. */
  @Override
  public Vector negate() {
    return new RationalVector(x.negate(), y.negate(), z);
  }

  /** Adds other to this vector. */
  @Override
  public final Vector add(Vector other) {
    return other.add(this);
  }

  @Override
  final Vector add(IntVector other) {
    RationalVector vector = new RationalVector(other);
    return add(vector);
  }

  @Override
  final Vector add(RationalVector other) {
    BigInteger[] v1 = new BigInteger[3];
    v1[0] = x;
    v1[1] = y;
    v1[2] = z;

    BigInteger[] v2 = new BigInteger[3];
    v2[0] = other.x;
    v2[1] = other.y;
    v2[2] = other.z;
    BigInteger[] result = BigIntAux.addRationalCoordinates(v1, v2);
    return new RationalVector(result[0], result[1], result[2]);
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
    RationalVector vector = new RationalVector(other);
    return sideOf(vector);
  }

  @Override
  Side sideOf(RationalVector other) {
    BigInteger tmp1 = y.multiply(other.x);
    BigInteger tmp2 = x.multiply(other.y);
    BigInteger determinant = tmp1.subtract(tmp2);
    int signum = determinant.signum();
    return Side.of(signum);
  }

  @Override
  public boolean isOrthogonal() {
    return x.signum() == 0 || y.signum() == 0;
  }

  @Override
  public boolean isDiagonal() {
    return x.abs().equals(y.abs());
  }

  /**
   * The function returns Signum.POSITIVE, if the scalar product of this vector and other {@literal
   * >} 0, Signum.NEGATIVE, if the scalar product is {@literal <} 0, and Signum.ZERO, if the scalar
   * product is equal 0.
   */
  @Override
  public Signum projection(Vector other) {
    return other.projection(this);
  }

  @Override
  Signum projection(IntVector other) {
    Vector vector = new RationalVector(other);
    return vector.projection(this);
  }

  @Override
  Signum projection(RationalVector other) {
    BigInteger tmp1 = x.multiply(other.x);
    BigInteger tmp2 = y.multiply(other.y);
    BigInteger tmp3 = tmp1.add(tmp2);
    int result = tmp3.signum();
    return Signum.of(result);
  }

  /** Calculates the scalar product of this vector and other. */
  @Override
  public double scalarProduct(Vector other) {
    return other.scalarProduct(this);
  }

  @Override
  double scalarProduct(IntVector other) {
    Vector vector = new RationalVector(other);
    return vector.scalarProduct(this);
  }

  @Override
  double scalarProduct(RationalVector other) {
    FloatPoint v1 = toFloat();
    FloatPoint v2 = other.toFloat();
    return v1.x * v2.x + v1.y * v2.y;
  }

  /** Approximates the coordinates of this vector by float coordinates. */
  @Override
  public FloatPoint toFloat() {
    double xd = x.doubleValue();
    double yd = y.doubleValue();
    double zd = z.doubleValue();
    return new FloatPoint(xd / zd, yd / zd);
  }

  @Override
  public Vector changeLengthApprox(double length) {
    FRLogger.warn("RationalVector: change_length_approx not yet implemented");
    return this;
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
      case 0 -> this; // 0 degrees
      case 1 -> new RationalVector(y.negate(), x, this.z); // 90 degrees
      case 2 -> new RationalVector(x.negate(), y.negate(), this.z); // 180 degrees
      case 3 -> new RationalVector(y, x.negate(), this.z); // 270 degrees
      default -> this;
    };
  }

  @Override
  public Vector mirrorAtYAxis() {
    return new RationalVector(this.x.negate(), this.y, this.z);
  }

  @Override
  public Vector mirrorAtXAxis() {
    return new RationalVector(this.x, this.y.negate(), this.z);
  }

  @Override
  Direction toNormalizedDirection() {
    BigInteger dx = x;
    BigInteger dy = y;
    BigInteger gcd = dx.gcd(y);
    dx = dx.divide(gcd);
    dy = dy.divide(gcd);
    if (dx.abs().compareTo(Limits.CRIT_INT_BIG) <= 0
        && dy.abs().compareTo(Limits.CRIT_INT_BIG) <= 0) {
      return new IntDirection(dx.intValue(), dy.intValue());
    }
    return new BigIntDirection(dx, dy);
  }

  @Override
  Point addTo(IntPoint point) {
    BigInteger newX = z.multiply(BigInteger.valueOf(point.x));
    newX = newX.add(x);
    BigInteger newY = z.multiply(BigInteger.valueOf(point.y));
    newY = newY.add(y);
    return new RationalPoint(newX, newY, z);
  }

  @Override
  Point addTo(RationalPoint point) {
    BigInteger[] v1 = new BigInteger[3];
    v1[0] = x;
    v1[1] = y;
    v1[2] = z;

    BigInteger[] v2 = new BigInteger[3];
    v2[0] = point.x;
    v2[1] = point.y;
    v2[2] = point.z;

    BigInteger[] result = BigIntAux.addRationalCoordinates(v1, v2);
    return new RationalPoint(result[0], result[1], result[2]);
  }
}
````
