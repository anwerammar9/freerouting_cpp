#include "autoroute/RoutingPipeline.h"

#include "autoroute/AutorouteBatchLoop.h"
#include "autoroute/BatchAutorouter.h"
#include "autoroute/BatchOptimizer.h"
#include "board/RoutingBoard.h"
#include "core/RoutingJob.h"
#include "datastructures/Stoppable.h"
#include "logger/FRLogger.h"
#include "settings/RouterSettings.h"

namespace freerouting::autoroute {

std::unique_ptr<RoutingPipeline> RoutingPipeline::create_for_headless(core::RoutingJob& p_job,
                                                                      datastructures::Stoppable* p_thread)
{
    return std::unique_ptr<RoutingPipeline>(new RoutingPipeline(p_job, p_thread));
}

RoutingPipeline::RoutingPipeline(core::RoutingJob& p_job, datastructures::Stoppable* p_thread)
    : job_(p_job)
    , thread_(p_thread)
{
    normalize_router_algorithm(job_);
    // Java new BatchAutorouter(job): the job's board and router settings, the job thread.
    autorouter_ = std::make_unique<BatchAutorouter>();
    autorouter_->set_board(job_.board.get());
    autorouter_->set_settings(job_.router_settings);
    autorouter_->set_thread(thread_);
    autorouter_->set_job(&job_);
    autorouter_->apply_job_settings();
    // Java creates the optimizer here when getRunOptimizer(); its runBatchLoop() re-reads job.board,
    // so the C++ optimizer is created on the (possibly replaced) board when its stage starts.
    run_optimizer_ = job_.router_settings.get_run_optimizer();
}

RoutingPipeline::~RoutingPipeline() = default;

void RoutingPipeline::normalize_router_algorithm(core::RoutingJob& p_job)
{
    const std::optional<std::string>& algorithm = p_job.router_settings.autorouter.algorithm;
    if (!algorithm || *algorithm != settings::RouterSettings::ALGORITHM_CURRENT)
    {
        logger::FRLogger::instance().warn("The algorithm '" + algorithm.value_or("null")
                                          + "' is not supported. The default algorithm '"
                                          + settings::RouterSettings::ALGORITHM_CURRENT
                                          + "' will be used instead.");
        p_job.router_settings.autorouter.algorithm = std::string(settings::RouterSettings::ALGORITHM_CURRENT);
    }
}

bool RoutingPipeline::is_stop_requested() const
{
    return thread_ != nullptr && thread_->is_stop_requested();
}

bool RoutingPipeline::is_stop_auto_router_requested() const
{
    return thread_ != nullptr && thread_->is_stop_auto_router_requested();
}

void RoutingPipeline::run()
{
    run_routing_stage();
    run_optimization_stage();
    job_.stage = core::RoutingStage::IDLE;
}

void RoutingPipeline::run_routing_stage()
{
    // The autorouter works on its own copy of the settings (Java shares job.routerSettings).
    settings::RouterSettings& router_settings = *autorouter_->get_settings();
    const bool router_enabled = router_settings.get_run_router()
        && (!router_settings.autorouter.max_passes || *router_settings.autorouter.max_passes >= 0);

    if (router_enabled || router_settings.is_fanout_enabled())
    {
        job_.stage = core::RoutingStage::ROUTING;
    }

    std::unique_ptr<board::RoutingBoard> restored_board;
    // Java isStopAutoRouterRequested for the routing stage (RoutingPipeline 108/111), isStopRequested for the
    // optimization stage (128).
    if (router_enabled && !is_stop_auto_router_requested())
    {
        AutorouteBatchLoop batch_loop(autorouter_.get());
        batch_loop.run();
        restored_board = batch_loop.release_restored_board();
    }
    else if (router_settings.is_fanout_enabled() && !is_stop_auto_router_requested())
    {
        // Fanout only: the batch loop with max_passes temporarily 0 (Java 108-115).
        const std::optional<int> original_max_passes = router_settings.autorouter.max_passes;
        router_settings.autorouter.max_passes = 0;
        AutorouteBatchLoop batch_loop(autorouter_.get());
        batch_loop.run();
        restored_board = batch_loop.release_restored_board();
        router_settings.autorouter.max_passes = original_max_passes;
    }
    // Java AutorouteBatchLoop: job.board = router.board.
    if (restored_board != nullptr)
    {
        job_.board = std::shared_ptr<board::RoutingBoard>(std::move(restored_board));
        autorouter_->set_board_ptr(job_.board.get());
    }

    if (job_.board != nullptr)
    {
        job_.board->finish_autoroute();
    }
}

void RoutingPipeline::run_optimization_stage()
{
    if (!run_optimizer_ || is_stop_requested() || job_.board == nullptr)
    {
        return;
    }
    job_.stage = core::RoutingStage::OPTIMIZATION;
    optimizer_ = BatchOptimizer::create_for_headless(job_.board.get(), job_.router_settings);
    // Java BatchOptimizer(job): super(job.thread, ...).
    optimizer_->set_thread(thread_);
    optimizer_->set_job(&job_);
    optimizer_->run_batch_loop();
    // Java BatchOptimizer: this.job.board = this.board.
    if (std::unique_ptr<board::RoutingBoard> optimized_board = optimizer_->release_owned_board())
    {
        job_.board = std::shared_ptr<board::RoutingBoard>(std::move(optimized_board));
    }
}

} // namespace freerouting::autoroute
