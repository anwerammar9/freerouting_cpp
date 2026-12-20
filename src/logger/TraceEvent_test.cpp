#include "logger/TraceEvent.h"

#include <gtest/gtest.h>

#include <memory>

#include "geometry/planar/Point.h"
#include "logger/TraceEventListener.h"

namespace freerouting::logger {
namespace {

class RecordingListener : public TraceEventListener
{
public:
    void on_trace_event(const TraceEvent& p_event) override { last_operation = p_event.get_operation(); }
    std::string last_operation;
};

TEST(TraceEventTest, KeepsWhatItWasGivenAndReachesAListener)
{
    const auto timestamp = std::chrono::system_clock::now();
    TraceEvent::Points points;
    points.push_back(std::make_shared<geometry::planar::IntPoint>(10, 20));
    const TraceEvent event("MazeSearchAlgo.find_connection", "expand", "door 3", "Net #1,Trace #123",
        std::move(points), timestamp);
    EXPECT_EQ("MazeSearchAlgo.find_connection", event.get_method());
    EXPECT_EQ("expand", event.get_operation());
    EXPECT_EQ("door 3", event.get_message());
    EXPECT_EQ("Net #1,Trace #123", event.get_impacted_items());
    ASSERT_EQ(1u, event.get_impacted_points().size());
    EXPECT_EQ(timestamp, event.get_timestamp());

    RecordingListener recording;
    TraceEventListener& listener = recording;
    listener.on_trace_event(event);
    EXPECT_EQ("expand", recording.last_operation);
}

} // namespace
} // namespace freerouting::logger
