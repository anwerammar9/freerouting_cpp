#pragma once

#include <atomic>

namespace freerouting {
namespace datastructures {

/**
 * Java `Stoppable` plus the two stop levels of Java `StoppableThread` (StopRequestState NONE / AUTO_ROUTER_ONLY /
 * ALL). The routing stage (batch loop, pass runner, fanout) stops on request_stop_auto_router() and checks
 * is_stop_auto_router_requested(); everything else (maze search, pull-tight, optimizer) reacts only to a full
 * request_stop(). The state is atomic: the job timeout monitor requests the stop from its own thread.
 */
class Stoppable
{
public:
    Stoppable() = default;
    virtual ~Stoppable() = default;

    /** Java requestStop(): StopRequestState.ALL. */
    virtual void request_stop();
    /** Java isStopRequested(): StopRequestState.ALL. */
    virtual bool is_stop_requested() const;

    /** Java StoppableThread.requestStopAutoRouter(): AUTO_ROUTER_ONLY, unless a stop is already requested. */
    void request_stop_auto_router();
    /** Java StoppableThread.isStopAutoRouterRequested(): any stop request (also a full one). */
    bool is_stop_auto_router_requested() const;

protected:
    enum class StopRequestState
    {
        NONE,
        AUTO_ROUTER_ONLY,
        ALL
    };
    std::atomic<StopRequestState> stop_request_state_{StopRequestState::NONE};
};

} // namespace datastructures
} // namespace freerouting
