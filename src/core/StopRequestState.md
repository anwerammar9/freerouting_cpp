# Java source for `StopRequestState`
Reference Java file for `src/core/StopRequestState.h`, `src/core/StopRequestState.cpp`:

## `java/app/freerouting/core/StopRequestState.java`

````java
package app.freerouting.core;

/** Defines the stop state of a StoppableThread. */
public enum StopRequestState {
  /** No stop is requested. */
  NONE,
  /** Only the auto-router is requested to stop. */
  AUTO_ROUTER_ONLY,
  /** The entire thread is requested to stop. */
  ALL
}
````
