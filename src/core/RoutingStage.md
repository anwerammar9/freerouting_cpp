# Java source for `RoutingStage`
Reference Java file for `src/core/RoutingStage.h`, `src/core/RoutingStage.cpp`:

## `java/app/freerouting/core/RoutingStage.java`

````java
package app.freerouting.core;

/** The different stages a routing job can be in. */
public enum RoutingStage {
  IDLE, // The job hasn't started yet
  ROUTING, // The board is currently being processed by the auto-router
  OPTIMIZATION // The board is routed, and it is currently being optimized
}
````
