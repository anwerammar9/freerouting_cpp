# Java source for `ExpansionRoom`
Reference Java files for `src/autoroute/ExpansionRoom.h`, `src/autoroute/ExpansionRoom.cpp`:

## `java/app/freerouting/autoroute/expansion/CompleteExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.autoroute.AutorouteDiagnostic;
import app.freerouting.board.searchtree.SearchTreeObject;
import java.util.Collection;

/** Represents a complete expansion room containing target item doors and search tree objects. */
public interface CompleteExpansionRoom extends ExpansionRoom {

  /** Returns the list of doors to target items of this room. */
  Collection<TargetItemExpansionDoor> getTargetDoors();

  /** Returns the object of this complete_expansion_room. */
  SearchTreeObject getObject();

  /** Emits the shape of this room for an optional diagnostic consumer. */
  void emitDiagnostic(AutorouteDiagnostic.Sink sink, double intensity);
}
````

## `java/app/freerouting/autoroute/expansion/CompleteFreeSpaceExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.autoroute.AutorouteDiagnostic;
import app.freerouting.autoroute.maze.AutorouteEngine;
import app.freerouting.board.model.items.Connectable;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.searchtree.SearchTreeObject;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.datastructures.ShapeTree;
import app.freerouting.geometry.planar.TileShape;
import app.freerouting.logger.FRLogger;
import java.util.Collection;
import java.util.LinkedList;

/**
 * An expansion room, whose shape is completely calculated, so that it can be stored in a shape
 * tree.
 */
public class CompleteFreeSpaceExpansionRoom extends FreeSpaceExpansionRoom
    implements CompleteExpansionRoom, SearchTreeObject {

  /** Identification number for implementing the Comparable interface. */
  private final int id;

  /** The array of entries in the SearchTree. Consists of just one element. */
  private ShapeTree.Leaf[] treeEntries;

  /** The list of doors to items of the own net. */
  private Collection<TargetItemExpansionDoor> targetDoors;

  private boolean roomIsNetDependent;

  /** Creates a new instance of CompleteFreeSpaceExpansionRoom. */
  public CompleteFreeSpaceExpansionRoom(TileShape shape, int layer, int id) {
    super(shape, layer);
    targetDoors = new LinkedList<>();
    this.id = id;
  }

  @Override
  public void setSearchTreeEntries(ShapeTree.Leaf[] entries, ShapeTree tree) {
    treeEntries = entries;
  }

  @Override
  public int compareTo(Object other) {
    int result;
    if (other instanceof FreeSpaceExpansionRoom) {
      result = ((CompleteFreeSpaceExpansionRoom) other).id - this.id;
    } else {
      result = -1;
    }
    return result;
  }

  /** Removes the tree entries of this room from shapeTree. */
  public void removeFromTree(ShapeTree shapeTree) {
    shapeTree.remove(this.treeEntries);
  }

  @Override
  public int treeShapeCount(ShapeTree shapeTree) {
    return 1;
  }

  @Override
  public TileShape getTreeShape(ShapeTree shapeTree, int index) {
    return this.getShape();
  }

  @Override
  public int shapeLayer(int index) {
    return this.getLayer();
  }

  @Override
  public boolean isObstacle(int netNumber) {
    return true;
  }

  @Override
  public boolean isTraceObstacle(int netNumber) {
    return true;
  }

  /** Will be called when the room overlaps with net dependent objects. */
  public void setNetDependent() {
    this.roomIsNetDependent = true;
  }

  /**
   * Returns if the room overlaps with net dependent objects. In this case it cannot be retained
   * when the net number changes in autorouting.
   */
  public boolean isNetDependent() {
    return this.roomIsNetDependent;
  }

  @Override
  public int getId() {
    return id;
  }

  /** Returns the list doors to target items of this room. */
  @Override
  public Collection<TargetItemExpansionDoor> getTargetDoors() {
    return this.targetDoors;
  }

  /** Adds door to the list of target doors of this room. */
  public void addTargetDoor(TargetItemExpansionDoor door) {
    this.targetDoors.add(door);
  }

  @Override
  public boolean removeDoor(ExpandableObject door) {
    boolean result;
    if (door instanceof TargetItemExpansionDoor) {
      result = this.targetDoors.remove(door);
    } else {
      result = super.removeDoor(door);
    }
    return result;
  }

  @Override
  public SearchTreeObject getObject() {
    return this;
  }

  /** Calculates the doors to the start and destination items of the autoroute algorithm. */
  public void calculateTargetDoors(
      ShapeTree.TreeEntry ownNetObject, int netNumber, ShapeSearchTree autorouteSearchTree) {
    this.setNetDependent();

    if (ownNetObject.object instanceof Connectable currentObject) {
      if (currentObject.containsNet(netNumber)) {
        TileShape currentConnectionShape =
            currentObject.getTraceConnectionShape(
                autorouteSearchTree, ownNetObject.shapeIndexInObject);
        if (currentConnectionShape != null && this.getShape().intersects(currentConnectionShape)) {
          Item currentItem = (Item) currentObject;
          TargetItemExpansionDoor newTargetDoor =
              new TargetItemExpansionDoor(
                  currentItem, ownNetObject.shapeIndexInObject, this, autorouteSearchTree);
          this.addTargetDoor(newTargetDoor);
        }
      }
    }
  }

  /** Emits the shape of this room for an optional diagnostic consumer. */
  @Override
  public void emitDiagnostic(AutorouteDiagnostic.Sink sink, double intensity) {
    if (sink != null && intensity > 0) {
      sink.accept(
          new AutorouteDiagnostic(
              AutorouteDiagnostic.Kind.FREE_SPACE_ROOM,
              this.getShape(),
              this.getLayer(),
              intensity));
    }
  }

  /** Check if this FreeSpaceExpansionRoom is valid. */
  public boolean validate(AutorouteEngine autorouteEngine) {
    boolean result = true;
    Collection<ShapeTree.TreeEntry> overlappingObjects = new LinkedList<>();
    int[] netNumbers = new int[1];
    netNumbers[0] = autorouteEngine.getNetNumber();
    autorouteEngine.autorouteSearchTree.overlappingTreeEntries(
        this.getShape(), this.getLayer(), netNumbers, overlappingObjects);
    for (ShapeTree.TreeEntry currentEntry : overlappingObjects) {
      if (currentEntry.object == this) {
        continue;
      }
      SearchTreeObject currentObject = (SearchTreeObject) currentEntry.object;
      if (!currentObject.isTraceObstacle(autorouteEngine.getNetNumber())) {
        continue;
      }
      if (currentObject.shapeLayer(currentEntry.shapeIndexInObject) != getLayer()) {
        continue;
      }
      TileShape currentShape =
          currentObject.getTreeShape(
              autorouteEngine.autorouteSearchTree, currentEntry.shapeIndexInObject);
      TileShape intersection = this.getShape().intersection(currentShape);
      if (intersection.dimension() > 1) {
        FRLogger.warn("ExpansionRoom overlap conflict");
        result = false;
      }
    }
    return result;
  }

  /** Removes all doors and target doors from this room. */
  @Override
  public void clearDoors() {
    super.clearDoors();
    this.targetDoors = new LinkedList<>();
  }

  @Override
  public void resetDoors() {
    super.resetDoors();
    for (ExpandableObject currentDoor : this.targetDoors) {
      currentDoor.reset();
    }
  }
}
````

## `java/app/freerouting/autoroute/expansion/ExpansionDoor.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.autoroute.maze.AutorouteEngine;
import app.freerouting.autoroute.maze.MazeSearchElement;
import app.freerouting.geometry.planar.FloatLine;
import app.freerouting.geometry.planar.FloatPoint;
import app.freerouting.geometry.planar.Point;
import app.freerouting.geometry.planar.TileShape;

/** An ExpansionDoor is a common edge between two ExpansionRooms. */
public class ExpansionDoor implements ExpandableObject {

  /** The first room of this door. */
  public final ExpansionRoom firstRoom;

  /** The second room of this door. */
  public final ExpansionRoom secondRoom;

  /** The dimension of a door may be 1 or 2. */
  public final int dimension;

  /**
   * Each section of the following array can be expanded separately by the maze search algorithm.
   */
  public MazeSearchElement[] sectionArr;

  /** Creates a new instance of ExpansionDoor. */
  public ExpansionDoor(ExpansionRoom firstRoom, ExpansionRoom secondRoom, int dimension) {
    this.firstRoom = firstRoom;
    this.secondRoom = secondRoom;
    this.dimension = dimension;
  }

  /** Creates a new instance of ExpansionDoor. */
  public ExpansionDoor(ExpansionRoom firstRoom, ExpansionRoom secondRoom) {
    this.firstRoom = firstRoom;
    this.secondRoom = secondRoom;
    this.dimension = firstRoom.getShape().intersection(secondRoom.getShape()).dimension();
  }

  /** Calculates the intersection of the shapes of the 2 rooms belonging to this door. */
  @Override
  public TileShape getShape() {
    TileShape firstShape = firstRoom.getShape();
    TileShape secondShape = secondRoom.getShape();
    return firstShape.intersection(secondShape);
  }

  /**
   * The dimension of a door may be 1 or 2. 2-dimensional doors can only exist between
   * ObstacleExpansionRooms.
   */
  @Override
  public int getDimension() {
    return this.dimension;
  }

  /**
   * Returns the other room of this door, or null if room is neither equal to this.firstRoom nor to
   * this.secondRoom.
   */
  public ExpansionRoom otherRoom(ExpansionRoom room) {
    ExpansionRoom result;
    if (room == firstRoom) {
      result = secondRoom;
    } else if (room == secondRoom) {
      result = firstRoom;
    } else {
      result = null;
    }
    return result;
  }

  /**
   * Returns the other room of this door, or null if room is neither equal to this.firstRoom nor to
   * this.secondRoom, or if the other room is not a CompleteExpansionRoom.
   */
  @Override
  public CompleteExpansionRoom otherRoom(CompleteExpansionRoom room) {
    ExpansionRoom result;
    if (room == firstRoom) {
      result = secondRoom;
    } else if (room == secondRoom) {
      result = firstRoom;
    } else {
      result = null;
    }
    if (!(result instanceof CompleteExpansionRoom)) {
      result = null;
    }
    return (CompleteExpansionRoom) result;
  }

  @Override
  public int mazeSearchElementCount() {
    return this.sectionArr.length;
  }

  @Override
  public MazeSearchElement getMazeSearchElement(int index) {
    return this.sectionArr[index];
  }

  /** Calculates the Line segments of the sections of this door. */
  public FloatLine[] getSectionSegments(double offsetParam) {
    double offset = offsetParam + AutorouteEngine.TRACE_WIDTH_TOLERANCE;
    TileShape doorShape = this.getShape();
    {
      if (doorShape.isEmpty()) {
        return new FloatLine[0];
      }
    }
    FloatLine doorLineSegment;
    FloatLine shrinkedLineSegment;
    if (this.dimension == 1) {
      doorLineSegment = doorShape.diagonalCornerSegment();
      shrinkedLineSegment = doorLineSegment.shrinkSegment(offset);
    } else if (this.dimension == 2
        && this.firstRoom instanceof CompleteFreeSpaceExpansionRoom
        && this.secondRoom instanceof CompleteFreeSpaceExpansionRoom) {
      // Overlapping doors at a corner possible in case of 90- or 45-degree routing.
      // In case of freeangle routing the corners are cut off.
      doorLineSegment = calcDoorLineSegment(doorShape);
      if (doorLineSegment == null) {
        // CompleteFreeSpaceExpansionRoom inside other room
        return new FloatLine[0];
      }
      if (doorLineSegment.b.distanceSquare(doorLineSegment.a) < 4 * offset * offset) {
        // door is small, 2 dimensional small doors are not yet expanded.
        return new FloatLine[0];
      }
      shrinkedLineSegment = doorLineSegment.shrinkSegment(offset);
    } else {
      FloatPoint gravityPoint = doorShape.centreOfGravity();
      doorLineSegment = new FloatLine(gravityPoint, gravityPoint);
      shrinkedLineSegment = doorLineSegment;
    }
    final double maxDoorSectionWidth = 10 * offset;
    int sectionCount =
        (int) (doorLineSegment.b.distance(doorLineSegment.a) / maxDoorSectionWidth) + 1;
    this.allocateSections(sectionCount);
    return shrinkedLineSegment.divideSegmentIntoSections(sectionCount);
  }

  /**
   * Calculates a diagonal line of the 2-dimensional doorShape which represents the restraint line
   * between the shapes of this.firstRoom and this.secondRoom.
   */
  private FloatLine calcDoorLineSegment(TileShape doorShape) {
    TileShape firstRoomShape = this.firstRoom.getShape();
    TileShape secondRoomShape = this.secondRoom.getShape();
    Point firstCorner = null;
    Point secondCorner = null;
    int cornerCount = doorShape.borderLineCount();
    for (int i = 0; i < cornerCount; i++) {
      Point currentCorner = doorShape.corner(i);
      if (!firstRoomShape.containsInside(currentCorner)
          && !secondRoomShape.containsInside(currentCorner)) {
        // currentCorner is on the border of both room shapes.
        if (firstCorner == null) {
          firstCorner = currentCorner;
        } else if (!firstCorner.equals(currentCorner)) {
          secondCorner = currentCorner;
          break;
        }
      }
    }
    if (firstCorner == null || secondCorner == null) {
      return null;
    }
    return new FloatLine(firstCorner.toFloat(), secondCorner.toFloat());
  }

  /** Resets this ExpandableObject for autorouting the next connection. */
  @Override
  public void reset() {
    if (sectionArr != null) {
      for (MazeSearchElement currentSection : sectionArr) {
        currentSection.reset();
      }
    }
  }

  @Override
  public int getId() {
    int id1 = firstRoom.getId();
    int id2 = secondRoom.getId();
    // Use a stable combination of room IDs. Note: min/max ensures order-independence.
    return Math.min(id1, id2) * 31 + Math.max(id1, id2);
  }

  /** Allocates and initialises sectionCount sections. */
  void allocateSections(int sectionCount) {
    if (sectionArr != null && sectionArr.length == sectionCount) {
      return; // already allocated
    }
    sectionArr = new MazeSearchElement[sectionCount];
    for (int i = 0; i < sectionArr.length; i++) {
      sectionArr[i] = new MazeSearchElement();
    }
  }
}
````

## `java/app/freerouting/autoroute/expansion/ExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.geometry.planar.TileShape;
import java.util.List;

/** Interface representing a room in the expansion tree during maze routing. */
public interface ExpansionRoom {

  /** Adds door to the list of doors of this room. */
  void addDoor(ExpansionDoor door);

  /** Returns the list of doors of this room to neighbour expansion rooms. */
  List<ExpansionDoor> getDoors();

  /** Removes all doors from this room. */
  void clearDoors();

  /** Clears the autorouting info of all doors for routing the next connection. */
  void resetDoors();

  /** Checks if this room already has a door to other. */
  boolean doorExists(ExpansionRoom other);

  /** Removes door from this room. Returns false if this room did not contain door. */
  boolean removeDoor(ExpandableObject door);

  /** Gets the shape of this room. */
  TileShape getShape();

  /** Returns the layer of this expansion room. */
  int getLayer();

  /** Returns a unique identification number for this expansion room. */
  int getId();
}
````

## `java/app/freerouting/autoroute/expansion/FreeSpaceExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.geometry.planar.TileShape;
import java.util.ArrayList;
import java.util.List;

/** Expansion Areas used by the maze search algorithm. */
public abstract class FreeSpaceExpansionRoom implements ExpansionRoom {

  /** The layer of this room. */
  private final int layer;

  /** The shape of this room. */
  private TileShape shape;

  /**
   * The list of doors to neighbour expansion rooms. Using ArrayList for better cache locality and
   * O(1) indexed access.
   */
  private List<ExpansionDoor> doors;

  /**
   * Creates a new instance of FreeSpaceExpansionRoom. The shape is normally unbounded at
   * construction time of this room. The final (completed) shape will be a subshape of the start
   * shape, which does not overlap with any obstacle, and is as big as possible.
   */
  protected FreeSpaceExpansionRoom(TileShape shape, int layer) {
    this.shape = shape;
    this.layer = layer;
    doors = new ArrayList<>(); // ArrayList for better performance
  }

  /** Adds door to the list of doors of this room. */
  @Override
  public void addDoor(ExpansionDoor door) {
    this.doors.add(door);
  }

  /** Returns the list of doors of this room to neighbour expansion rooms. */
  @Override
  public List<ExpansionDoor> getDoors() {
    return this.doors;
  }

  /** Removes all doors from this room. */
  @Override
  public void clearDoors() {
    this.doors = new ArrayList<>(); // ArrayList for better performance
  }

  @Override
  public void resetDoors() {
    for (ExpandableObject currentDoor : this.doors) {
      currentDoor.reset();
    }
  }

  @Override
  public boolean removeDoor(ExpandableObject door) {
    return this.doors.remove(door);
  }

  /** Gets the shape of this room. */
  @Override
  public TileShape getShape() {
    return this.shape;
  }

  /** Sets the shape of this room. */
  public void setShape(TileShape shape) {
    this.shape = shape;
  }

  @Override
  public int getLayer() {
    return this.layer;
  }

  /** Checks if this room already has a door to other. */
  @Override
  public boolean doorExists(ExpansionRoom other) {
    if (doors == null) {
      return false;
    }
    for (ExpansionDoor currentDoor : doors) {
      if (currentDoor.firstRoom == other || currentDoor.secondRoom == other) {
        return true;
      }
    }
    return false;
  }
}
````

## `java/app/freerouting/autoroute/expansion/IncompleteFreeSpaceExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.geometry.planar.TileShape;
import java.util.Collection;
import java.util.Collections;

/** An expansion room, whose shape is not yet completely calculated. */
public class IncompleteFreeSpaceExpansionRoom extends FreeSpaceExpansionRoom {

  /** A shape which should be contained in the completed shape. */
  private TileShape containedShape;

  /**
   * Creates a new instance of IncompleteFreeSpaceExpansionRoom. If shape == null, it means shape is
   * the whole plane.
   */
  public IncompleteFreeSpaceExpansionRoom(TileShape shape, int layer, TileShape containedShape) {
    super(shape, layer);
    this.containedShape = containedShape;
  }

  /** Gets the shape that is contained within this room. */
  public TileShape getContainedShape() {
    return this.containedShape;
  }

  /** Sets the contained shape for this room. */
  public void setContainedShape(TileShape shape) {
    this.containedShape = shape;
  }

  /** Returns an empty list of target doors for incomplete rooms. */
  public Collection<TargetItemExpansionDoor> getTargetDoors() {
    return Collections.emptyList();
  }

  @Override
  public int getId() {
    // Stable hash of shape and layer
    return 31 * getShape().getId() + getLayer();
  }
}
````

## `java/app/freerouting/autoroute/expansion/ObstacleExpansionRoom.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.autoroute.AutorouteDiagnostic;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.searchtree.SearchTreeObject;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.board.trace.PolylineTrace;
import app.freerouting.geometry.planar.TileShape;
import java.util.ArrayList;
import java.util.Collection;
import java.util.List;

/** Expansion Room used for pushing and ripping obstacles in the autoroute algorithm. */
public class ObstacleExpansionRoom implements CompleteExpansionRoom {

  private final Item item;
  private final int indexInItem;
  private final TileShape shape;

  /** The list of doors to neighbour expansion rooms. */
  private List<ExpansionDoor> doors;

  private boolean doorsCalculated;

  /** Creates a new instance of ObstacleExpansionRoom. */
  public ObstacleExpansionRoom(Item item, int indexInItem, ShapeSearchTree shapeTree) {
    this.item = item;
    this.indexInItem = indexInItem;
    this.shape = item.getTreeShape(shapeTree, indexInItem);
    this.doors = new ArrayList<>();
  }

  /** Returns the index of this shape within the item. */
  public int getIndexInItem() {
    return this.indexInItem;
  }

  @Override
  public int getLayer() {
    return this.item.shapeLayer(this.indexInItem);
  }

  @Override
  public TileShape getShape() {
    return this.shape;
  }

  @Override
  public int getId() {
    return (this.item.getId() << 10) | this.indexInItem;
  }

  /** Checks if this room already has a 1-dimensional door to other. */
  @Override
  public boolean doorExists(ExpansionRoom other) {
    if (doors != null) {
      for (ExpansionDoor currentDoor : this.doors) {
        if (currentDoor.firstRoom == other || currentDoor.secondRoom == other) {
          return true;
        }
      }
    }
    return false;
  }

  /** Adds a door to the door list of this room. */
  @Override
  public void addDoor(ExpansionDoor door) {
    this.doors.add(door);
  }

  /**
   * Creates a 2-dim door with the other obstacle room if that is useful for the autoroute
   * algorithm. It is assumed that this room and other have a 2-dimensional overlap. Returns false
   * if no door was created.
   */
  public boolean createOverlapDoor(ObstacleExpansionRoom other) {
    if (this.doorExists(other)) {
      return false;
    }
    if (!(this.item.isRoutable() && other.item.isRoutable())) {
      return false;
    }
    if (!this.item.sharesNet(other.item)) {
      return false;
    }
    if (this.item == other.item) {
      if (!(this.item instanceof PolylineTrace)) {
        return false;
      }
      // create only doors between consecutive trace segments
      if (this.indexInItem != other.indexInItem + 1 && this.indexInItem != other.indexInItem - 1) {
        return false;
      }
    }
    ExpansionDoor newDoor = new ExpansionDoor(this, other, 2);
    this.addDoor(newDoor);
    other.addDoor(newDoor);
    return true;
  }

  /** Returns the list of doors of this room to neighbour expansion rooms. */
  @Override
  public List<ExpansionDoor> getDoors() {
    return this.doors;
  }

  /** Removes all doors from this room. */
  @Override
  public void clearDoors() {
    this.doors = new ArrayList<>();
  }

  @Override
  public void resetDoors() {
    for (ExpandableObject currentDoor : this.doors) {
      currentDoor.reset();
    }
  }

  @Override
  public Collection<TargetItemExpansionDoor> getTargetDoors() {
    return new ArrayList<>();
  }

  /** Returns the item associated with this obstacle room. */
  public Item getItem() {
    return this.item;
  }

  @Override
  public SearchTreeObject getObject() {
    return this.item;
  }

  @Override
  public boolean removeDoor(ExpandableObject door) {
    return this.doors.remove(door);
  }

  /** Returns if all doors to the neighbour rooms are calculated. */
  public boolean allDoorsCalculated() {
    return this.doorsCalculated;
  }

  public void setDoorsCalculated(boolean value) {
    this.doorsCalculated = value;
  }

  /** Emits the shape of this room for an optional diagnostic consumer. */
  @Override
  public void emitDiagnostic(AutorouteDiagnostic.Sink sink, double intensity) {
    if (sink != null && intensity > 0) {
      sink.accept(
          new AutorouteDiagnostic(
              AutorouteDiagnostic.Kind.OBSTACLE_ROOM, this.getShape(), this.getLayer(), intensity));
    }
  }
}
````

## `java/app/freerouting/autoroute/expansion/TargetItemExpansionDoor.java`

````java
package app.freerouting.autoroute.expansion;

import app.freerouting.autoroute.ItemAutorouteInfo;
import app.freerouting.autoroute.maze.MazeSearchElement;
import app.freerouting.board.model.items.Item;
import app.freerouting.board.searchtree.ShapeSearchTree;
import app.freerouting.geometry.planar.Simplex;
import app.freerouting.geometry.planar.TileShape;

/** An expansion door leading to a start or destination item of the autoroute algorithm. */
public class TargetItemExpansionDoor implements ExpandableObject {

  public final Item item;
  public final int treeEntryNo;
  public final CompleteExpansionRoom room;
  private final TileShape shape;
  private final MazeSearchElement mazeSearchInfo;

  /** Creates a new instance of ItemExpansionInfo. */
  public TargetItemExpansionDoor(
      Item item, int treeEntryNo, CompleteExpansionRoom room, ShapeSearchTree searchTree) {
    this.item = item;
    this.treeEntryNo = treeEntryNo;
    this.room = room;
    if (room == null) {
      this.shape = Simplex.EMPTY;
    } else {
      TileShape itemShape = item.getTreeShape(searchTree, treeEntryNo);
      this.shape = itemShape.intersection(room.getShape());
    }
    mazeSearchInfo = new MazeSearchElement();
  }

  @Override
  public TileShape getShape() {
    return this.shape;
  }

  @Override
  public int getDimension() {
    return 2;
  }

  /** Returns true if this door leads to a destination item rather than a start item. */
  public boolean isDestinationDoor() {
    ItemAutorouteInfo itemInfo = this.item.getAutorouteInfo();
    return !itemInfo.isStartInfo();
  }

  @Override
  public CompleteExpansionRoom otherRoom(CompleteExpansionRoom room) {
    return null;
  }

  @Override
  public MazeSearchElement getMazeSearchElement(int index) {
    return mazeSearchInfo;
  }

  @Override
  public int mazeSearchElementCount() {
    return 1;
  }

  @Override
  public void reset() {
    mazeSearchInfo.reset();
  }

  @Override
  public int getId() {
    // Unique ID for a target door: hash of target item ID and room ID.
    return 31 * item.getId() + (room != null ? room.getId() : 0);
  }
}
````
