# Java source for `ProgressThrottler.java`
Reference Java file for `src/core/ProgressThrottler.h`, `src/core/ProgressThrottler.cpp`:

## `java/app/freerouting/core/ProgressThrottler.java`

````java
package app.freerouting.core;

/** Utility to throttle progress updates and notifications. */
public class ProgressThrottler {
  private final long intervalMs;
  private long lastUpdateMs;

  /** Creates a throttler with the specified minimum update interval. */
  public ProgressThrottler(long intervalMs) {
    this.intervalMs = intervalMs;
    this.lastUpdateMs = 0;
  }

  /** Returns true if the throttled action should run. */
  public boolean shouldUpdate() {
    long now = System.currentTimeMillis();
    if (lastUpdateMs == 0) {
      lastUpdateMs = now;
      return true;
    }
    if (now - lastUpdateMs >= intervalMs) {
      lastUpdateMs = now;
      return true;
    }
    return false;
  }

  /** Resets the throttler timer. */
  public void reset() {
    this.lastUpdateMs = 0;
  }
}
````
