#include "datastructures/Stoppable.h"

namespace freerouting {
namespace datastructures {

void Stoppable::request_stop()
{
    stop_request_state_ = StopRequestState::ALL;
}

bool Stoppable::is_stop_requested() const
{
    return stop_request_state_ == StopRequestState::ALL;
}

void Stoppable::request_stop_auto_router()
{
    StopRequestState expected = StopRequestState::NONE;
    stop_request_state_.compare_exchange_strong(expected, StopRequestState::AUTO_ROUTER_ONLY);
}

bool Stoppable::is_stop_auto_router_requested() const
{
    // is_stop_requested() is virtual: a TimeLimit past its limit counts as a full stop.
    return stop_request_state_ != StopRequestState::NONE || is_stop_requested();
}

} // namespace datastructures
} // namespace freerouting
