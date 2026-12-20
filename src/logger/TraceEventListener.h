#pragma once

#include "logger/TraceEvent.h"

namespace freerouting::logger {

/** Port of app.freerouting.logger.TraceEventListener (a functional interface). */
class TraceEventListener
{
public:
    virtual ~TraceEventListener() = default;

    virtual void on_trace_event(const TraceEvent& p_event) = 0;
};

} // namespace freerouting::logger
