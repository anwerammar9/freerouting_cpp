# Java source for `RoutingJobUpdatedEventListener`
Reference Java file for `src/core/events/RoutingJobUpdatedEventListener.h`:

## `java/app/freerouting/core/events/RoutingJobUpdatedEventListener.java`

````java
package app.freerouting.core.events;

/** Receives events when routing jobs change. */
public interface RoutingJobUpdatedEventListener {

  /** Handles a routing job update. */
  void onRoutingJobUpdated(RoutingJobUpdatedEvent event);
}
````
