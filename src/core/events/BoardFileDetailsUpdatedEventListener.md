# Java source for `BoardFileDetailsUpdatedEventListener`
Reference Java file for `src/core/events/BoardFileDetailsUpdatedEventListener.h`:

## `java/app/freerouting/core/events/BoardFileDetailsUpdatedEventListener.java`

````java
package app.freerouting.core.events;

/** Receives events when board file details change. */
public interface BoardFileDetailsUpdatedEventListener {

  /** Handles a board file details update. */
  void onBoardFileDetailsUpdated(BoardFileDetailsUpdatedEvent event);
}
````
