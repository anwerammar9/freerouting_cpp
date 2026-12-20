#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace freerouting::geometry::planar {
class Point;
} // namespace freerouting::geometry::planar

namespace freerouting::logger {

/**
 * Port of app.freerouting.logger.TraceEvent: one "interesting" trace message (FRLogger.trace with
 * impacted items that DebugControl selected), as handed to the TraceEventListener.
 */
class TraceEvent
{
public:
    using Points = std::vector<std::shared_ptr<const geometry::planar::Point>>;

    TraceEvent(std::string p_method, std::string p_operation, std::string p_message, std::string p_impacted_items,
        Points p_impacted_points, std::chrono::system_clock::time_point p_timestamp)
        : method_(std::move(p_method)), operation_(std::move(p_operation)), message_(std::move(p_message)),
          impacted_items_(std::move(p_impacted_items)), impacted_points_(std::move(p_impacted_points)),
          timestamp_(p_timestamp)
    {
    }

    const std::string& get_method() const { return method_; }
    const std::string& get_operation() const { return operation_; }
    const std::string& get_message() const { return message_; }
    /** Comma separated item descriptions ("Net #1,Trace #123"), the DebugControl filter key. */
    const std::string& get_impacted_items() const { return impacted_items_; }
    const Points& get_impacted_points() const { return impacted_points_; }
    std::chrono::system_clock::time_point get_timestamp() const { return timestamp_; }

private:
    std::string method_;
    std::string operation_;
    std::string message_;
    std::string impacted_items_;
    Points impacted_points_;
    std::chrono::system_clock::time_point timestamp_;
};

} // namespace freerouting::logger
