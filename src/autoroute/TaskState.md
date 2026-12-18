# Java source for `TaskState`
Reference Java file for `src/autoroute/TaskState.h`, `src/autoroute/TaskState.cpp`:

## `java/app/freerouting/autoroute/pipeline/TaskState.java`

````java
package app.freerouting.autoroute.pipeline;

/** Represents the execution state of an autorouting task. */
public enum TaskState {
  IDLE,
  STARTED,
  RUNNING,
  FINISHED,
  CANCELLED,
  TIMED_OUT
}
````
