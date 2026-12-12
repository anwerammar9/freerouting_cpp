# Java source for `ViaInfo`
Reference Java files for `src/rules/ViaInfo.h`, `src/rules/ViaInfo.cpp`:

## `java/app/freerouting/rules/ViaInfo.java`

````java
package app.freerouting.rules;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.core.library.Padstack;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Locale;

/**
 * Information about a combination of a via padstack, via clearance class, and drill-to-SMD setting
 * used in interactive and automatic routing.
 */
public class ViaInfo implements Comparable<ViaInfo>, ItemInfoPrinter.Printable, Serializable {

  private final BoardRules boardRules;
  private String name;
  private Padstack padstack;
  private int clearanceClassIndex;
  private boolean attachSmdAllowed;

  /** Creates a via definition. */
  public ViaInfo(
      String name,
      Padstack padstack,
      int clearanceClassIndex,
      boolean drillToSmdAllowed,
      BoardRules boardRules) {
    this.name = name;
    this.padstack = padstack;
    this.clearanceClassIndex = clearanceClassIndex;
    this.attachSmdAllowed = drillToSmdAllowed;
    this.boardRules = boardRules;
  }

  /** Returns the name of this via definition. */
  public String getName() {
    return name;
  }

  /** Sets the name of this via definition. */
  public void setName(String name) {
    this.name = name;
  }

  @Override
  public String toString() {
    return this.name;
  }

  /** Returns the padstack used by this via definition. */
  public Padstack getPadstack() {
    return padstack;
  }

  /** Sets the padstack used by this via definition. */
  public void setPadstack(Padstack padstack) {
    this.padstack = padstack;
  }

  /** Returns the clearance class index used by this via definition. */
  public int getClearanceClassIndex() {
    return clearanceClassIndex;
  }

  /** Sets the clearance class index used by this via definition. */
  public void setClearanceClassIndex(int clearanceClassIndex) {
    this.clearanceClassIndex = clearanceClassIndex;
  }

  /** Returns whether this via may attach to an SMD pad. */
  public boolean attachSmdAllowed() {
    return attachSmdAllowed;
  }

  /** Sets whether this via may attach to an SMD pad. */
  public void setAttachSmdAllowed(boolean attachSmdAllowed) {
    this.attachSmdAllowed = attachSmdAllowed;
  }

  @Override
  public int compareTo(ViaInfo other) {
    return this.name.compareTo(other.name);
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("via") + " ");
    printer.appendBold(this.name);
    printer.appendBold(": ");
    printer.append(tm.getText("padstack") + " ");
    printer.append(this.padstack.name, tm.getText("padstack_info"), this.padstack);
    printer.append(", " + tm.getText("clearanceClass") + " ");
    String currentName = boardRules.clearanceMatrix.getName(this.clearanceClassIndex);
    printer.append(
        currentName,
        tm.getText("clearance_class_2"),
        boardRules.clearanceMatrix.getRow(this.clearanceClassIndex));
    printer.append(", " + tm.getText("attach_smd") + " ");
    if (attachSmdAllowed) {
      printer.append(" " + tm.getText("on"));
    } else {
      printer.append(" " + tm.getText("off"));
    }
    printer.newline();
  }
}
````

## `java/app/freerouting/rules/ViaInfos.java`

````java
package app.freerouting.rules;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.LinkedList;
import java.util.List;
import java.util.Locale;

/**
 * Contains the list of different via definitions that can be used in interactive and automatic
 * routing.
 */
public class ViaInfos implements Serializable, ItemInfoPrinter.Printable {

  private final List<ViaInfo> list = new LinkedList<>();

  /**
   * Adds a via definition consisting of a padstack, clearance class, and drill-to-SMD setting.
   * Returns false if the insertion failed, for example because the name already exists.
   */
  public boolean add(ViaInfo viaInfo) {
    if (nameExists(viaInfo.getName())) {
      return false;
    }
    this.list.add(viaInfo);
    return true;
  }

  /** Returns the number of different vias that can be used for routing. */
  public int count() {
    return this.list.size();
  }

  /** Returns the via at the given index. */
  public ViaInfo get(int index) {
    assert index >= 0 && index < this.list.size();
    return this.list.get(index);
  }

  /** Returns the via definition with the given name, or null if no such via exists. */
  public ViaInfo get(String name) {
    for (ViaInfo currentVia : this.list) {
      if (currentVia.getName().equals(name)) {
        return currentVia;
      }
    }
    return null;
  }

  /** Returns true if a via definition with the given name already exists. */
  public boolean nameExists(String name) {
    for (ViaInfo currentVia : this.list) {
      if (currentVia.getName().equals(name)) {
        return true;
      }
    }
    return false;
  }

  /** Removes {@code viaInfo} from this list. Returns false if it was not contained in the list. */
  public boolean remove(ViaInfo viaInfo) {
    return this.list.remove(viaInfo);
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("vias") + ": ");
    int counter = 0;
    boolean firstTime = true;
    final int maxViasPerRow = 5;
    for (ViaInfo currentVia : this.list) {
      if (firstTime) {
        firstTime = false;
      } else {
        printer.append(", ");
      }
      if (counter == 0) {
        printer.newline();
        printer.indent();
      }
      printer.append(currentVia.getName(), tm.getText("viaInfo"), currentVia);
      counter = (counter + 1) % maxViasPerRow;
    }
  }
}
````
