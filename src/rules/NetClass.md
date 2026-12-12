# Java source for `NetClass`
Reference Java files for `src/rules/NetClass.h`, `src/rules/NetClass.cpp`:

## `java/app/freerouting/io/specctra/parser/NetClass.java`

````java
package app.freerouting.io.specctra.parser;

import app.freerouting.logger.FRLogger;
import java.io.IOException;
import java.util.Arrays;
import java.util.Collection;
import java.util.LinkedList;
import java.util.List;

/** Contains the information of a Specctra Class scope. */
@SuppressWarnings({"checkstyle:MissingJavadocMethod", "checkstyle:MissingJavadocType"})
public class NetClass {

  public final String name;
  public final String traceClearanceClass;
  public final Collection<String> netList;
  public final Collection<Rule> rules;
  public final Collection<Rule.LayerRule> layerRules;
  public final Collection<String> useVia;
  public final Collection<String> useLayer;
  public final String viaRule;
  public final boolean shoveFixed;
  public final boolean pullTight;
  public double minTraceLength;
  public double maxTraceLength;

  /** Creates a new instance of NetClass. */
  public NetClass(
      String name,
      String traceClearanceClass,
      Collection<String> netList,
      Collection<Rule> rules,
      Collection<Rule.LayerRule> layerRules,
      Collection<String> useVia,
      Collection<String> useLayer,
      String viaRule,
      boolean shoveFixed,
      boolean pullTight,
      double minTraceLength,
      double maxTraceLength) {
    this.name = name;
    this.traceClearanceClass = traceClearanceClass;
    this.netList = netList;
    this.rules = rules;
    this.layerRules = layerRules;
    this.useVia = useVia;
    this.useLayer = useLayer;
    this.viaRule = viaRule;
    this.shoveFixed = shoveFixed;
    this.pullTight = pullTight;
    this.minTraceLength = minTraceLength;
    this.maxTraceLength = maxTraceLength;
  }

  public static NetClass readScope(IJFlexScanner scanner) {

    try {
      // read the class name
      scanner.yybegin(SpecctraDsnStreamReader.NAME);
      String className = scanner.nextString();

      Collection<String> netList = new LinkedList<>();
      boolean rulesMissing = false;
      // read the nets belonging to the class
      String[] netsInTheClass = scanner.nextStringList();
      netList.addAll(List.of(netsInTheClass));

      Collection<Rule> rules = new LinkedList<>();
      Collection<Rule.LayerRule> layerRules = new LinkedList<>();
      Collection<String> useVia = new LinkedList<>();
      Collection<String> useLayer = new LinkedList<>();
      String viaRule = null;
      String traceClearanceClass = null;
      boolean pullTight = true;
      boolean shoveFixed = false;
      double minTraceLength = 0;
      double maxTraceLength = 0;

      Object nextToken = scanner.nextToken();
      if (!rulesMissing) {
        Object prevToken = nextToken;
        for (; ; ) {
          nextToken = scanner.nextToken();
          if (nextToken == null) {
            FRLogger.warn(
                "NetClass.read_scope: unexpected end of file at '"
                    + scanner.getScopeIdentifier()
                    + "'");
            return null;
          }
          if (nextToken == Keyword.CLOSED_BRACKET) {
            // end of scope
            break;
          }
          if (prevToken == Keyword.OPEN_BRACKET) {
            if (nextToken == Keyword.RULE) {
              rules.addAll(Rule.readScope(scanner));
            } else if (nextToken == Keyword.LAYER_RULE) {
              layerRules.add(Rule.readLayerRuleScope(scanner));
            } else if (nextToken == Keyword.VIA_RULE) {
              viaRule = DsnFile.readStringScope(scanner);
            } else if (nextToken == Keyword.CIRCUIT) {
              Circuit.ReadScopeResult currentRule = Circuit.readScope(scanner);
              if (currentRule != null) {
                maxTraceLength = currentRule.maxLength;
                minTraceLength = currentRule.minLength;
                useVia.addAll(currentRule.useVia);
                useLayer.addAll(currentRule.useLayer);
              }
            } else if (nextToken == Keyword.CLEARANCE_CLASS) {
              traceClearanceClass = DsnFile.readStringScope(scanner);
              if (traceClearanceClass == null) {
                return null;
              }
            } else if (nextToken == Keyword.SHOVE_FIXED) {
              shoveFixed = DsnFile.readOnOffScope(scanner);
            } else if (nextToken == Keyword.PULL_TIGHT) {
              pullTight = DsnFile.readOnOffScope(scanner);
            } else {
              ScopeKeyword.skipScope(scanner);
            }
          }
          prevToken = nextToken;
        }
      }
      return new NetClass(
          className,
          traceClearanceClass,
          netList,
          rules,
          layerRules,
          useVia,
          useLayer,
          viaRule,
          shoveFixed,
          pullTight,
          minTraceLength,
          maxTraceLength);
    } catch (IOException e) {
      FRLogger.error("NetClass.read_scope: IO error while scanning file", e);
      return null;
    }
  }

  public static ClassClass readClassClassScope(IJFlexScanner scanner) {
    try {
      Collection<String> classes = new LinkedList<>();
      Collection<Rule> rules = new LinkedList<>();
      Collection<Rule.LayerRule> layerRules = new LinkedList<>();
      Object prevToken = null;
      for (; ; ) {
        Object nextToken = scanner.nextToken();
        if (nextToken == null) {
          FRLogger.warn(
              "ClassClass.read_scope: unexpected end of file at '"
                  + scanner.getScopeIdentifier()
                  + "'");
          return null;
        }
        if (nextToken == Keyword.CLOSED_BRACKET) {
          // end of scope
          break;
        }
        if (prevToken == Keyword.OPEN_BRACKET) {
          if (nextToken == Keyword.CLASSES) {
            classes.addAll(Arrays.stream(DsnFile.readStringListScope(scanner)).toList());
          } else if (nextToken == Keyword.RULE) {
            rules.addAll(Rule.readScope(scanner));
          } else if (nextToken == Keyword.LAYER_RULE) {
            layerRules.add(Rule.readLayerRuleScope(scanner));
          }
        }
        prevToken = nextToken;
      }
      return new ClassClass(classes, rules, layerRules);
    } catch (IOException e) {
      FRLogger.error("NetClass.read_scope: IO error while scanning file", e);
      return null;
    }
  }

  public static class ClassClass {

    public final Collection<String> classNames;
    public final Collection<Rule> rules;
    public final Collection<Rule.LayerRule> layerRules;

    public ClassClass(
        Collection<String> classNames,
        Collection<Rule> rules,
        Collection<Rule.LayerRule> layerRules) {
      this.classNames = classNames;
      this.rules = rules;
      this.layerRules = layerRules;
    }
  }
}
````

## `java/app/freerouting/rules/NetClass.java`

````java
package app.freerouting.rules;

import app.freerouting.board.actions.ItemInfoPrinter;
import app.freerouting.board.model.structure.LayerStructure;
import app.freerouting.logger.FRLogger;
import app.freerouting.util.TextManager;
import java.io.Serializable;
import java.util.Arrays;
import java.util.Locale;

/** Describes routing rules for individual nets. */
public class NetClass implements Serializable, ItemInfoPrinter.Printable {

  private final ClearanceMatrix clearanceMatrix;
  private final LayerStructure boardLayerStructure;
  private final int[] traceHalfWidthArr;
  private final boolean[] activeRoutingLayerArr;

  /**
   * The clearance classes of the item types if this net class comes from a class in a Specctra DSN
   * file. Should eventually be moved to {@code NetClass} and used only when reading a DSN file.
   */
  public DefaultItemClearanceClasses defaultItemClearanceClasses =
      new DefaultItemClearanceClasses();

  public boolean isIgnoredByAutorouter;
  private String name;
  private ViaRule viaRule;
  private int traceClearanceClass;

  /** If null, all signal layers may be used for routing. */
  private boolean shoveFixed;

  private boolean pullTight = true;
  private boolean ignoreCyclesWithAreas;
  private double minimumTraceLength = 0;
  private double maximumTraceLength = 0;

  /** Creates a new instance of {@code NetClass}. */
  public NetClass(
      String name,
      LayerStructure layerStructure,
      ClearanceMatrix clearanceMatrix,
      boolean ignoredByAutorouter) {
    this.name = name;
    this.boardLayerStructure = layerStructure;
    this.clearanceMatrix = clearanceMatrix;
    this.traceHalfWidthArr = new int[layerStructure.layers.length];
    this.activeRoutingLayerArr = new boolean[layerStructure.layers.length];
    for (int i = 0; i < layerStructure.layers.length; i++) {
      this.activeRoutingLayerArr[i] = layerStructure.layers[i].isSignal;
    }
    this.isIgnoredByAutorouter = ignoredByAutorouter;
  }

  @Override
  public String toString() {
    return this.name;
  }

  /** Gets the name of this net class. */
  public String getName() {
    return this.name;
  }

  /** Changes the name of this net class. */
  public void setName(String name) {
    this.name = name;
  }

  /** Sets the trace half-width used for routing to {@code value} on all layers. */
  public void setTraceHalfWidth(int value) {
    Arrays.fill(traceHalfWidthArr, value);
  }

  /** Sets the trace half-width used for routing to {@code value} on the input layer. */
  public void setTraceHalfWidth(int layer, int value) {
    traceHalfWidthArr[layer] = value;
  }

  /** Sets the trace half-width used for routing to {@code value} on all inner layers. */
  public void setTraceHalfWidthOnInner(int value) {
    for (int i = 1; i < traceHalfWidthArr.length - 1; i++) {
      traceHalfWidthArr[i] = value;
    }
  }

  /** Returns the number of layers in this net class. */
  public int layerCount() {
    return traceHalfWidthArr.length;
  }

  /** Gets the trace half-width used for routing on the input layer. */
  public int getTraceHalfWidth(int layer) {
    if (layer < 0 || layer >= traceHalfWidthArr.length) {
      FRLogger.warn(" NetClass.get_trace_half_width: layer out of range");
      return 0;
    }
    return traceHalfWidthArr[layer];
  }

  /** Gets the clearance class used for routing traces with this net class. */
  public int getTraceClearanceClass() {
    return this.traceClearanceClass;
  }

  /** Sets the clearance class used for routing traces with this net class. */
  public void setTraceClearanceClass(int clearanceClass) {
    this.traceClearanceClass = clearanceClass;
  }

  /** Gets the via rule of this net class. */
  public ViaRule getViaRule() {
    return this.viaRule;
  }

  /** Sets the via rule of this net class. */
  public void setViaRule(ViaRule viaRule) {
    this.viaRule = viaRule;
  }

  /** Returns whether traces and vias of this net class can be pushed. */
  public boolean isShoveFixed() {
    return this.shoveFixed;
  }

  /** Sets whether traces and vias of this net class can be pushed. */
  public void setShoveFixed(boolean value) {
    this.shoveFixed = value;
  }

  /** Returns whether traces of this net class are pulled tight. */
  public boolean getPullTight() {
    return this.pullTight;
  }

  /** Sets whether traces of this net class are pulled tight. */
  public void setPullTight(boolean value) {
    this.pullTight = value;
  }

  /** Returns whether the cycle removal algorithm ignores cycles involving conduction areas. */
  public boolean getIgnoreCyclesWithAreas() {
    return this.ignoreCyclesWithAreas;
  }

  /** Sets whether the cycle removal algorithm ignores cycles involving conduction areas. */
  public void setIgnoreCyclesWithAreas(boolean value) {
    this.ignoreCyclesWithAreas = value;
  }

  /**
   * Returns the minimum trace length of this net class. If the result is {@literal <}= 0, there is
   * no minimal trace length restriction.
   */
  public double getMinimumTraceLength() {
    return minimumTraceLength;
  }

  /**
   * Sets the minimum trace length of this net class to {@code value}. If {@code value} is {@literal
   * <}= 0, there is no minimal trace length restriction.
   */
  public void setMinimumTraceLength(double value) {
    minimumTraceLength = value;
  }

  /**
   * Returns the maximum trace length of this net class. If the result is {@literal <}= 0, there is
   * no maximal trace length restriction.
   */
  public double getMaximumTraceLength() {
    return maximumTraceLength;
  }

  /**
   * Sets the maximum trace length of this net class to {@code value}. If {@code value} is {@literal
   * <}= 0, there is no maximal trace length restriction.
   */
  public void setMaximumTraceLength(double value) {
    maximumTraceLength = value;
  }

  /** Returns whether the layer with the given index is active for routing. */
  public boolean isActiveRoutingLayer(int layerNumber) {
    if (layerNumber < 0 || layerNumber >= this.activeRoutingLayerArr.length) {
      return false;
    }
    return this.activeRoutingLayerArr[layerNumber];
  }

  /** Sets whether the layer with the given index is active for routing. */
  public void setActiveRoutingLayer(int layerNumber, boolean active) {
    if (layerNumber < 0 || layerNumber >= this.activeRoutingLayerArr.length) {
      return;
    }
    this.activeRoutingLayerArr[layerNumber] = active;
  }

  /** Activates or deactivates all layers for routing. */
  public void setAllLayersActive(boolean value) {
    Arrays.fill(this.activeRoutingLayerArr, value);
  }

  /** Activates or deactivates all inner layers for routing. */
  public void setAllInnerLayersActive(boolean value) {
    for (int i = 1; i < traceHalfWidthArr.length - 1; i++) {
      activeRoutingLayerArr[i] = value;
    }
  }

  @Override
  public void printInfo(ItemInfoPrinter printer, Locale locale) {
    TextManager tm = new TextManager(this.getClass(), locale);

    printer.appendBold(tm.getText("net_class_2") + " ");
    printer.appendBold(this.name);
    printer.appendBold(":");
    printer.append(" " + tm.getText("traceClearanceClass") + " ");
    String clearanceName = clearanceMatrix.getName(this.traceClearanceClass);
    printer.append(
        clearanceName,
        tm.getText("trace_clearance_class_2"),
        clearanceMatrix.getRow(this.traceClearanceClass));
    if (this.shoveFixed) {
      printer.append(", " + tm.getText("shoveFixed"));
    }
    printer.append(", " + tm.getText("viaRule") + " ");
    printer.append(viaRule.name, tm.getText("via_rule_2"), viaRule);
    if (traceWidthIsLayerDependent()) {
      for (int i = 0; i < traceHalfWidthArr.length; i++) {
        printer.newline();
        printer.indent();
        printer.append(tm.getText("traceWidth") + " ");
        printer.append(2 * traceHalfWidthArr[i]);
        printer.append(" " + tm.getText("on_layer") + " ");
        printer.append(this.boardLayerStructure.layers[i].name);
      }
    } else {
      printer.append(", " + tm.getText("traceWidth") + " ");
      printer.append(2 * traceHalfWidthArr[0]);
    }
    printer.newline();
  }

  /** Returns true if the trace width of this class is not equal on all layers. */
  public boolean traceWidthIsLayerDependent() {
    int compareValue = traceHalfWidthArr[0];
    for (int i = 1; i < traceHalfWidthArr.length; i++) {
      if (this.boardLayerStructure.layers[i].isSignal) {
        if (traceHalfWidthArr[i] != compareValue) {
          return true;
        }
      }
    }
    return false;
  }

  /** Returns true if the trace width of this class is not equal on all inner layers. */
  public boolean traceWidthIsInnerLayerDependent() {

    if (traceHalfWidthArr.length <= 3) {
      return false;
    }
    int firstInnerLayerNo = 1;
    while (!this.boardLayerStructure.layers[firstInnerLayerNo].isSignal) {
      ++firstInnerLayerNo;
    }
    if (firstInnerLayerNo >= traceHalfWidthArr.length - 1) {
      return false;
    }
    int compareWidth = traceHalfWidthArr[firstInnerLayerNo];
    for (int i = firstInnerLayerNo + 1; i < traceHalfWidthArr.length - 1; i++) {
      if (this.boardLayerStructure.layers[i].isSignal) {
        if (traceHalfWidthArr[i] != compareWidth) {
          return true;
        }
      }
    }
    return false;
  }
}
````
