# Java source for `RoutingJobLogEntryAddedEventListener`
Reference Java file for `src/core/events/RoutingJobLogEntryAddedEventListener.h`:

## `java/app/freerouting/core/events/RoutingJobLogEntryAddedEventListener.java`

````java
package app.freerouting.core.events;

/** Receives events when routing jobs receive log entries. */
public interface RoutingJobLogEntryAddedEventListener {

  /** Handles a newly added routing job log entry. */
  void onLogEntryAdded(RoutingJobLogEntryAddedEvent event);
}
````
