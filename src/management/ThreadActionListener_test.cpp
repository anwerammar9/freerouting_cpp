#include "management/ThreadActionListener.h"

#include <gtest/gtest.h>

#include <string>

namespace freerouting::management {
namespace {

class RecordingListener : public ThreadActionListener
{
public:
    void autorouter_started() override { events += "started;"; }
    void autorouter_aborted() override { events += "aborted;"; }
    void autorouter_finished() override { events += "finished;"; }
    std::string events;
};

TEST(ThreadActionListenerTest, ReceivesTheThreeAutorouterEvents)
{
    RecordingListener recording;
    ThreadActionListener& listener = recording;
    listener.autorouter_started();
    listener.autorouter_aborted();
    listener.autorouter_finished();
    EXPECT_EQ("started;aborted;finished;", recording.events);
}

} // namespace
} // namespace freerouting::management
