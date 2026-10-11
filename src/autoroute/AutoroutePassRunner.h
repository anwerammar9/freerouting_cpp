#pragma once

namespace freerouting::autoroute {

class BatchAutorouter;

/**
 * Executes one single-threaded autoroute pass over all board items.
 * Port of Java app.freerouting.autoroute.pipeline.AutoroutePassRunner.runSingleThread
 * (lines 160-345).
 */
class AutoroutePassRunner {
public:
    explicit AutoroutePassRunner(BatchAutorouter* router);

    /**
     * Runs one ripup pass. Returns true if any item was routed or failed (progress was made),
     * false if the item list was empty (nothing to do).
     * Port of Java AutoroutePassRunner.runSingleThread (lines 160-345).
     */
    bool run_single_thread(int pass_no);

private:
    BatchAutorouter* router_;
};

} // namespace freerouting::autoroute
