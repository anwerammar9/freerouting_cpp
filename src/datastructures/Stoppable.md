# Java source for `Stoppable`
Reference Java file for `src/datastructures/Stoppable.h`, `src/datastructures/Stoppable.cpp`:

## `java/app/freerouting/datastructures/Stoppable.java`

````java
package app.freerouting.datastructures;

/** Interface for stoppable threads. */
public interface Stoppable {

  /** Requests this thread to be stopped. */
  void requestStop();

  /** Returns true, if this thread is requested to be stopped. */
  boolean isStopRequested();
}
````
