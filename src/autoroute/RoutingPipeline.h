#pragma once

// Port of Java autoroute/pipeline/RoutingPipeline.java: the routing stage (the batch loop of the
// autorouter, which includes the fanout pre-pass, or a fanout-only run with max_passes 0) followed
// by the optimization stage, on the board of a routing job.

#include <memory>

namespace freerouting::core {
class RoutingJob;
} // namespace freerouting::core

namespace freerouting::datastructures {
class Stoppable;
} // namespace freerouting::datastructures

namespace freerouting::autoroute {

class BatchAutorouter;
class BatchOptimizer;

class RoutingPipeline
{
public:
    /** Java RoutingPipeline.createForHeadless(job). p_thread may be null (no stop requests). */
    static std::unique_ptr<RoutingPipeline> create_for_headless(core::RoutingJob& p_job,
                                                               datastructures::Stoppable* p_thread = nullptr);

    ~RoutingPipeline();

    /** Java run(): routing stage, optimization stage, then job.stage = IDLE. */
    void run();

    BatchAutorouter& get_autorouter() { return *autorouter_; }
    /** The optimizer of the last run (nullptr when the optimizer is disabled or did not run). */
    BatchOptimizer* get_optimizer() { return optimizer_.get(); }

    /** Java normalizeRouterAlgorithm: an unsupported autorouter.algorithm falls back to the current one. */
    static void normalize_router_algorithm(core::RoutingJob& p_job);

private:
    RoutingPipeline(core::RoutingJob& p_job, datastructures::Stoppable* p_thread);

    void run_routing_stage();
    void run_optimization_stage();
    bool is_stop_requested() const;
    bool is_stop_auto_router_requested() const;

    core::RoutingJob& job_;
    datastructures::Stoppable* thread_;
    std::unique_ptr<BatchAutorouter> autorouter_;
    std::unique_ptr<BatchOptimizer> optimizer_;
    bool run_optimizer_ = false;
};

} // namespace freerouting::autoroute
