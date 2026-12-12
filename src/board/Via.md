# Java source for `Via`
Reference Java files for `src/board/Via.h`, `src/board/Via.cpp`:

## `java/app/freerouting/board/model/items/DrillItem.java`

````java
package app.freerouting.board.model.items;

import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.model.structure.AngleRestriction;
import app.freerouting.board.model.structure.FixedState;
import app.freerouting.board.searchtree.SearchTreeObject;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.core.library.Padstack;
import app.freerouting.geometry.planar.FloatPoint;
import app.freerouting.geometry.planar.IntBox;
import app.freerouting.geometry.planar.IntPoint;
import app.freerouting.geometry.planar.Point;
import app.freerouting.geometry.planar.Shape;
import app.freerouting.geometry.planar.TileShape;
import app.freerouting.geometry.planar.Vector;
import app.freerouting.logger.FRLogger;
import java.io.Serializable;
import java.util.Collection;
import java.util.Iterator;
import java.util.LinkedList;
import java.util.Set;
import java.util.TreeSet;

/** Common superclass for Pins and Vias. */
public abstract class DrillItem extends Item implements Connectable, Serializable {

  /** The center point of the drillitem. */
  private Point center;

  /**
   * Contains the precalculated minimal width of the shapes of this DrillItem on all layers. If
   * {@literal <} 0, the value is not yet calculated
   */
  private double precalculatedMinWidth = -1;

  /**
   * Contains the precalculated first layer, where this DrillItem contains a pad shape. If {@literal
   * <} 0, the value is not yet calculated
   */
  private int precalculatedFirstLayer = -1;

  /**
   * Contains the precalculated last layer, where this DrillItem contains a pad shape. If {@literal
   * <} 0, the value is not yet calculated
   */
  private int precalculatedLastLayer = -1;

  /** DrillItem. */
  protected DrillItem(
      Point center,
      int[] netNumbers,
      int clearanceClassIndex,
      int id,
      int groupId,
      FixedState fixedState,
      BasicBoard board) {
    super(netNumbers, clearanceClassIndex, id, groupId, fixedState, board);
    this.center = center;
  }

  /** Works only for symmetric DrillItems. */
  @Override
  public void translateBy(Vector vector) {
    if (center != null) {
      center = center.translateBy(vector);
    }
    this.clearDerivedData();
  }

  @Override
  public void turn90Degree(int factor, IntPoint pole) {
    if (center != null) {
      center = center.turn90Degree(factor, pole);
    }
    this.clearDerivedData();
  }

  @Override
  public void rotateApprox(double angleInDegree, FloatPoint pole) {
    if (center != null) {
      FloatPoint newCenter = center.toFloat().rotate(Math.toRadians(angleInDegree), pole);
      this.center = newCenter.round();
    }
    this.clearDerivedData();
  }

  @Override
  public void changePlacementSide(IntPoint pole) {
    if (center != null) {
      center = center.mirrorVertical(pole);
    }
    this.clearDerivedData();
  }

  @Override
  public void moveBy(Vector vector) {
    Point oldCenter = this.getCenter();
    // remember the contact situation of this drillitem to traces on each layer
    Set<TraceInfo> contactTraceInfo = new TreeSet<>();
    Collection<Item> contacts = this.getNormalContacts();
    for (Item currentContact : contacts) {
      if (currentContact instanceof Trace currentTrace) {
        TraceInfo currentTraceInfo =
            new TraceInfo(
                currentTrace.getLayer(),
                currentTrace.getHalfWidth(),
                currentTrace.clearanceClassIndex());
        contactTraceInfo.add(currentTraceInfo);
      }
    }
    super.moveBy(vector);

    // Insert a Trace from the old center to the new center, on all layers, where
    // this DrillItem was connected to a Trace.
    Collection<Point> connectPointList = new LinkedList<>();
    connectPointList.add(oldCenter);
    Point newCenter = this.getCenter();
    IntPoint addCorner = null;
    if (oldCenter instanceof IntPoint point && newCenter instanceof IntPoint point1) {
      // Make sure, that the traces will remain 90- or 45-degree.
      if (board.rules.getTraceAngleRestriction() == AngleRestriction.NINETY_DEGREE) {
        addCorner = point.ninetyDegreeCorner(point1, true);
      } else if (board.rules.getTraceAngleRestriction() == AngleRestriction.FORTYFIVE_DEGREE) {
        addCorner = point.fortyfiveDegreeCorner(point1, true);
      }
    }
    if (addCorner != null) {
      connectPointList.add(addCorner);
    }
    connectPointList.add(newCenter);
    Point[] connectPoints = new Point[connectPointList.size()];
    Iterator<Point> it3 = connectPointList.iterator();
    for (int i = 0; i < connectPoints.length; i++) {
      connectPoints[i] = it3.next();
    }
    for (TraceInfo currentTraceInfo : contactTraceInfo) {
      board.insertTrace(
          connectPoints,
          currentTraceInfo.layer,
          currentTraceInfo.halfWidth,
          this.netNumbers,
          currentTraceInfo.clearanceClassIndex,
          FixedState.UNFIXED);
    }
  }

  @Override
  public int shapeLayer(int index) {
    index = Math.max(index, 0);
    int fromLayer = firstLayer();
    int toLayer = lastLayer();
    index = Math.min(index, toLayer - fromLayer);
    return fromLayer + index;
  }

  @Override
  public boolean isOnLayer(int layer) {
    return layer >= firstLayer() && layer <= lastLayer();
  }

  @Override
  public int firstLayer() {
    if (this.precalculatedFirstLayer < 0) {
      Padstack padstack = getPadstack();
      if (this.isPlacedOnFront() || padstack.placedAbsolute) {
        this.precalculatedFirstLayer = padstack.fromLayer();
      } else {
        this.precalculatedFirstLayer = padstack.boardLayerCount() - padstack.toLayer() - 1;
      }
    }
    return this.precalculatedFirstLayer;
  }

  @Override
  public int lastLayer() {
    if (this.precalculatedLastLayer < 0) {
      Padstack padstack = getPadstack();
      if (this.isPlacedOnFront() || padstack.placedAbsolute) {
        this.precalculatedLastLayer = padstack.toLayer();
      } else {
        this.precalculatedLastLayer = padstack.boardLayerCount() - padstack.fromLayer() - 1;
      }
    }
    return this.precalculatedLastLayer;
  }

  /** Get shape. */
  public abstract Shape getShape(int index);

  @Override
  public IntBox boundingBox() {
    IntBox result = IntBox.EMPTY;
    for (int i = 0; i < tileShapeCount(); i++) {
      Shape currentShape = this.getShape(i);
      if (currentShape != null) {
        result = result.union(currentShape.boundingBox());
      }
    }
    return result;
  }

  @Override
  public int tileShapeCount() {
    Padstack padstack = getPadstack();
    int fromLayer = padstack.fromLayer();
    int toLayer = padstack.toLayer();
    return toLayer - fromLayer + 1;
  }

  @Override
  protected TileShape[] calculateTreeShapes(ShapeSearchTree searchTree) {
    return searchTree.calculateTreeShapes(this);
  }

  /** Returns the smallest distance from the center to the border of the shape on any layer. */
  public double smallestRadius() {
    double result = Double.MAX_VALUE;
    FloatPoint c = getCenter().toFloat();
    for (int i = 0; i < tileShapeCount(); i++) {
      Shape currentShape = getShape(i);
      if (currentShape != null) {
        result = Math.min(result, currentShape.borderDistance(c));
      }
    }
    return result;
  }

  /** Returns the center point of this DrillItem. */
  public Point getCenter() {
    return center;
  }

  protected void setCenter(Point center) {
    this.center = center;
  }

  /** Returns the padstack of this drillitem. */
  public abstract Padstack getPadstack();

  /** Get tree shape on layer. */
  public TileShape getTreeShapeOnLayer(ShapeSearchTree tree, int layer) {
    int fromLayer = firstLayer();
    int toLayer = lastLayer();
    if (layer < fromLayer || layer > toLayer) {
      FRLogger.warn("DrillItem.get_tree_shape_on_layer: layer out of range");
      return null;
    }
    return getTreeShape(tree, layer - fromLayer);
  }

  /** Returns the tile shape on the given layer. */
  public TileShape getTileShapeOnLayer(int layer) {
    int fromLayer = firstLayer();
    int toLayer = lastLayer();
    if (layer < fromLayer || layer > toLayer) {
      FRLogger.warn("DrillItem.get_tile_shape_on_layer: layer out of range");
      return null;
    }
    return getTileShape(layer - fromLayer);
  }

  /** Returns the shape on the given layer. */
  public Shape getShapeOnLayer(int layer) {
    int fromLayer = firstLayer();
    int toLayer = lastLayer();
    if (layer < fromLayer || layer > toLayer) {
      FRLogger.warn("DrillItem.get_shape_on_layer: layer out of range");
      return null;
    }
    return getShape(layer - fromLayer);
  }

  @Override
  public Set<Item> getNormalContacts() {
    Point drillCenter = this.getCenter();
    TileShape searchShape = TileShape.getInstance(drillCenter);
    Set<SearchTreeObject> overlaps = board.overlappingObjects(searchShape, -1);
    Set<Item> result = new TreeSet<>();
    for (SearchTreeObject currentObject : overlaps) {
      if (!(currentObject instanceof Item currentItem)) {
        continue;
      }
      if (currentItem != this && currentItem.sharesNet(this) && currentItem.sharesLayer(this)) {
        if (currentItem instanceof Trace currentTrace) {
          // Use exact matching to match trace endpoints to pin/via center.
          // Tolerance-based matching causes false cycle detection during trace normalization
          // when nearby trace endpoints (but not at pin center) are incorrectly treated as
          // contacts.
          if (drillCenter.equals(currentTrace.firstCorner())
              || drillCenter.equals(currentTrace.lastCorner())) {
            result.add(currentItem);
          }
        } else if (currentItem instanceof DrillItem currentDrillItem) {
          if (drillCenter.equals(currentDrillItem.getCenter())) {
            result.add(currentItem);
          }
        } else if (currentItem instanceof ConductionArea currentArea) {
          if (currentArea.getArea().contains(drillCenter)) {
            result.add(currentItem);
          }
        }
      }
    }
    return result;
  }

  /**
   * Checks if two points are within the specified tolerance distance. Uses Manhattan distance for
   * efficiency.
   */
  private boolean isWithinTolerance(Point p1, Point p2, int tolerance) {
    if (p1 == null || p2 == null) {
      return false;
    }
    // Convert to FloatPoint for distance calculation
    FloatPoint fp1 = p1.toFloat();
    FloatPoint fp2 = p2.toFloat();

    // Use Manhattan distance (|x1-x2| + |y1-y2|) which is faster than Euclidean
    // and sufficient for connectivity detection
    double dx = Math.abs(fp1.x - fp2.x);
    double dy = Math.abs(fp1.y - fp2.y);
    return (dx + dy) <= tolerance;
  }

  @Override
  public Point normalContactPoint(Item other) {
    return other.normalContactPoint(this);
  }

  @Override
  Point normalContactPoint(DrillItem other) {
    if (this.sharesLayer(other) && this.getCenter().equals(other.getCenter())) {
      return this.getCenter();
    }
    return null;
  }

  @Override
  Point normalContactPoint(Trace trace) {
    if (!this.sharesLayer(trace)) {
      return null;
    }
    Point drillCenter = this.getCenter();
    if (drillCenter.equals(trace.firstCorner()) || drillCenter.equals(trace.lastCorner())) {
      return drillCenter;
    }
    return null;
  }

  @Override
  public Point[] getRatsnestCorners() {
    Point[] result = new Point[1];
    result[0] = this.getCenter();
    return result;
  }

  @Override
  public TileShape getTraceConnectionShape(ShapeSearchTree searchTree, int index) {
    return TileShape.getInstance(this.getCenter());
  }

  /** False, if this drillitem is places on the back side of the board. */
  public boolean isPlacedOnFront() {
    return true;
  }

  /** Return the minimal width of the shapes of this DrillItem on all signal layers. */
  public double minWidth() {
    if (this.precalculatedMinWidth < 0) {
      double minWidth = Integer.MAX_VALUE;
      int beginLayer = this.firstLayer();
      int endLayer = this.lastLayer();
      for (int currentLayer = beginLayer; currentLayer <= endLayer; currentLayer++) {
        if (this.board != null && !this.board.layerStructure.layers[currentLayer].isSignal) {
          continue;
        }
        Shape currentShape = this.getShapeOnLayer(currentLayer);
        if (currentShape != null) {
          IntBox currentBoundingBox = currentShape.boundingBox();
          minWidth = Math.min(minWidth, currentBoundingBox.width());
          minWidth = Math.min(minWidth, currentBoundingBox.height());
        }
      }
      this.precalculatedMinWidth = minWidth;
    }
    return this.precalculatedMinWidth;
  }

  @Override
  public void clearDerivedData() {
    super.clearDerivedData();
    this.precalculatedFirstLayer = -1;
    this.precalculatedLastLayer = -1;
  }

  /** Auxiliary class used in the method move_by. */
  private static class TraceInfo implements Comparable<TraceInfo> {

    int layer;
    int halfWidth;
    int clearanceClassIndex;

    TraceInfo(int layer, int halfWidth, int clearanceClassIndex) {
      this.layer = layer;
      this.halfWidth = halfWidth;
      this.clearanceClassIndex = clearanceClassIndex;
    }

    /** Implements the comparable interface. */
    @Override
    public int compareTo(TraceInfo other) {
      return other.layer - this.layer;
    }
  }
}
````

## `java/app/freerouting/board/model/items/Via.java`

````java
package app.freerouting.board.model.items;

import app.freerouting.autoroute.ItemAutorouteInfo;
import app.freerouting.autoroute.drill.ExpansionDrill;
import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.board.actions.ItemSelectionFilter;
import app.freerouting.board.facade.BasicBoard;
import app.freerouting.board.model.structure.FixedState;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.core.library.Padstack;
import app.freerouting.geometry.planar.IntPoint;
import app.freerouting.geometry.planar.Point;
import app.freerouting.geometry.planar.Shape;
import app.freerouting.geometry.planar.TileShape;
import app.freerouting.geometry.planar.Vector;
import app.freerouting.logger.FRLogger;
import app.freerouting.util.TextManager;
import java.io.IOException;
import java.io.ObjectOutputStream;
import java.io.Serializable;
import java.util.Collection;
import java.util.Iterator;
import java.util.Locale;

/**
 * Class describing the functionality of an electrical Item on the board, which may have a shape on
 * several layer, whose geometry is described by a padstack.
 */
public class Via extends DrillItem implements Serializable {

  /** True, if coppersharing of this via with smd pins of the same net is allowed. */
  public final boolean attachAllowed;

  /**
   * True if this is an escape via inserted by the escalation fanout phase to provide a layer
   * transition point from an SMD pin that could not be escaped on its primary layer. Escape vias
   * use SMD-to-SMD clearance rules on their SMD layer rather than normal conductor-to-conductor
   * clearance, because they sit inside the SMD pad copper footprint.
   */
  public boolean isEscapeVia;

  /**
   * The SMD layer (primary layer) on which this escape via connects to an SMD pin. Only relevant
   * when isEscapeVia is true. -1 if not an escape via.
   */
  public int escapeViaSmdLayer = -1;

  private Padstack padstack;
  private transient Shape[] precalculatedShapes;

  /** Temporary data used in the autoroute algorithm. */
  private transient ExpansionDrill autorouteDrillInfo;

  /** Creates a new instance of Via with the input parameters. */
  public Via(
      Padstack padstack,
      Point center,
      int[] netNumbers,
      int clearanceClassIndex,
      int id,
      int groupId,
      FixedState fixedState,
      boolean attachAllowed,
      BasicBoard board) {
    super(center, netNumbers, clearanceClassIndex, id, groupId, fixedState, board);
    this.padstack = padstack;
    this.attachAllowed = attachAllowed;
  }

  @Override
  public Item copy(int id) {
    Via copy =
        new Via(
            padstack,
            getCenter(),
            netNumbers,
            clearanceClassIndex(),
            id,
            getComponentId(),
            getFixedState(),
            attachAllowed,
            board);
    copy.isEscapeVia = this.isEscapeVia;
    copy.escapeViaSmdLayer = this.escapeViaSmdLayer;
    return copy;
  }

  @Override
  public java.util.Collection<app.freerouting.drc.ClearanceViolation> clearanceViolations() {
    java.util.Collection<app.freerouting.drc.ClearanceViolation> rawViolations =
        super.clearanceViolations();
    if (!this.isEscapeVia || this.escapeViaSmdLayer < 0) {
      return rawViolations;
    }
    java.util.Collection<app.freerouting.drc.ClearanceViolation> filteredViolations =
        new java.util.LinkedList<>();
    for (app.freerouting.drc.ClearanceViolation violation : rawViolations) {
      if (violation.layer == this.escapeViaSmdLayer) {
        Item other = null;
        if (violation.firstItem == this) {
          other = violation.secondItem;
        } else if (violation.secondItem == this) {
          other = violation.firstItem;
        }
        if (other != null && other.sharesNet(this)) {
          continue;
        }
      }
      filteredViolations.add(violation);
    }
    return filteredViolations;
  }

  @Override
  public Shape getShape(int index) {
    if (padstack == null) {
      FRLogger.warn("Via.get_shape: padstack is null");
      return null;
    }
    if (this.precalculatedShapes == null) {
      this.precalculatedShapes = new Shape[padstack.toLayer() - padstack.fromLayer() + 1];
      for (int i = 0; i < this.precalculatedShapes.length; i++) {
        int padstackLayer = i + this.firstLayer();
        Vector translateVector = getCenter().differenceBy(Point.ZERO);
        Shape currentShape = padstack.getShape(padstackLayer);

        if (currentShape == null) {
          this.precalculatedShapes[i] = null;
        } else {
          this.precalculatedShapes[i] = (Shape) currentShape.translateBy(translateVector);
        }
      }
    }
    return this.precalculatedShapes[index];
  }

  @Override
  public Padstack getPadstack() {
    return padstack;
  }

  public void setPadstack(Padstack padstack) {
    this.padstack = padstack;
  }

  @Override
  public boolean isRoutable() {
    return !isUserFixed() && (this.netCount() > 0);
  }

  @Override
  public boolean isObstacle(Item other) {
    if (other == this || other instanceof ComponentObstacleArea) {
      return false;
    }
    if ((other instanceof ConductionArea area) && !area.getIsObstacle()) {
      return false;
    }
    if (!other.sharesNet(this)) {
      return true;
    }
    if (other instanceof Trace) {
      return false;
    }
    return !this.attachAllowed || !(other instanceof Pin) || !((Pin) other).drillAllowed();
  }

  /** Checks, if the Via has contacts on at most 1 layer. */
  @Override
  public boolean isTail() {
    Collection<Item> contactList = this.getNormalContacts();
    if (contactList.size() <= 1) {
      return true;
    }
    Iterator<Item> it = contactList.iterator();
    Item currentContactItem = it.next();
    int firstContactFirstLayer = currentContactItem.firstLayer();
    int firstContactLastLayer = currentContactItem.lastLayer();
    while (it.hasNext()) {
      currentContactItem = it.next();
      if (currentContactItem.firstLayer() != firstContactFirstLayer
          || currentContactItem.lastLayer() != firstContactLastLayer) {
        return false;
      }
    }
    return true;
  }

  @Override
  public void changePlacementSide(IntPoint pole) {
    if (this.board == null) {
      return;
    }
    Padstack newPadstack = this.board.library.getMirroredViaPadstack(this.padstack);
    if (newPadstack == null) {
      return;
    }
    this.padstack = newPadstack;
    super.changePlacementSide(pole);
    clearDerivedData();
  }

  /** GetAutorouteDrillInfo. */
  public ExpansionDrill getAutorouteDrillInfo(ShapeSearchTree autorouteTree) {
    if (this.autorouteDrillInfo == null) {
      ItemAutorouteInfo viaAutorouteInfo = this.getAutorouteInfo();
      TileShape currentDrillShape = TileShape.getInstance(this.getCenter());
      this.autorouteDrillInfo =
          new ExpansionDrill(
              currentDrillShape, this.getCenter(), this.firstLayer(), this.lastLayer());
      int viaLayerCount = this.lastLayer() - this.firstLayer() + 1;
      for (int i = 0; i < viaLayerCount; i++) {
        this.autorouteDrillInfo.roomArr[i] = viaAutorouteInfo.getExpansionRoom(i, autorouteTree);
      }
    }
    return this.autorouteDrillInfo;
  }

  @Override
  public void clearDerivedData() {
    super.clearDerivedData();
    this.precalculatedShapes = null;
    this.autorouteDrillInfo = null;
  }

  @Override
  public void clearAutorouteInfo() {
    super.clearAutorouteInfo();
    this.autorouteDrillInfo = null;
  }

  @Override
  public boolean isSelectedByFilter(ItemSelectionFilter filter) {
    if (!this.isSelectedByFixedFilter(filter)) {
      return false;
    }
    return filter.isSelected(ItemSelectionFilter.SelectableChoices.VIAS);
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("via"));
    printer.append(" " + tm.getText("at") + " ");
    printer.append(this.getCenter().toFloat());
    printer.append(", " + tm.getText("padstack"));
    printer.append(padstack.name, tm.getText("padstack_info"), padstack);
    this.printConnectableItemInfo(printer, locale);
    printer.newline();
  }

  @Override
  public String getHoverInfo(Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    String fromLayer = this.board.layerStructure.layers[this.firstLayer()].name;
    String toLayer = this.board.layerStructure.layers[this.lastLayer()].name;
    String padstackName = padstack.name;
    String connInfo = this.getConnectableItemHoverInfo(locale);

    return tm.getText("via_hover_info", padstackName, fromLayer, toLayer, connInfo);
  }

  @Override
  public boolean write(ObjectOutputStream stream) {
    try {
      stream.writeObject(this);
    } catch (IOException _) {
      return false;
    }
    return true;
  }
}
````
