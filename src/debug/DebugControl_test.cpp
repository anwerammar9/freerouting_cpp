#include "debug/DebugControl.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

namespace freerouting::debug {
namespace {

using namespace std::chrono_literals;

class RecordingStateListener final : public DebugControl::DebugStateListener
{
public:
    void on_debug_state_changed(bool p_is_paused) override { states.push_back(p_is_paused); }
    std::vector<bool> states;
};

class RecordingTraceListener final : public logger::TraceEventListener
{
public:
    void on_trace_event(const logger::TraceEvent& p_event) override { operations.push_back(p_event.get_operation()); }
    std::vector<std::string> operations;
};

/** DebugControl is a process-wide singleton: every test starts from "running, no history". */
class DebugControlTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        control().set_settings(&settings_);
        control().resume();
        control().reset_debug_state();
        while (control().pop_last_step_net() != -1)
        {
        }
    }
    void TearDown() override
    {
        control().resume();
        control().reset_debug_state();
        control().set_settings(nullptr);
    }
    static DebugControl& control() { return DebugControl::instance(); }

    /** Waits until p_done or ~2 s, whichever first. */
    static bool wait_for(const std::atomic<bool>& p_done)
    {
        for (int i = 0; i < 200 && !p_done.load(); ++i)
        {
            std::this_thread::sleep_for(10ms);
        }
        return p_done.load();
    }

    settings::DebugSettings settings_;
};

TEST_F(DebugControlTest, GetNetNumberParsesTheFirstNetReference)
{
    EXPECT_EQ(DebugControl::get_net_number("Net #12,Trace #3"), 12);
    EXPECT_EQ(DebugControl::get_net_number("Trace #5"), -1);
    EXPECT_EQ(DebugControl::get_net_number("Net #x, Net #7"), 7);
    EXPECT_EQ(DebugControl::get_net_number(""), -1);
    EXPECT_EQ(DebugControl::get_net_number("Net #99999999999"), -1); // Integer.parseInt overflow
    EXPECT_EQ(DebugControl::get_net_number("Net #2147483647"), 2147483647);
}

TEST_F(DebugControlTest, CheckIsFalseUnlessSteppingOrDelayIsOn)
{
    EXPECT_FALSE(control().check("insert_trace", "Net #1"));
    EXPECT_FALSE(logger::FRLogger::instance().debug_checks_active());

    control().set_settings(nullptr);
    EXPECT_FALSE(control().check("insert_trace", "Net #1"));
}

TEST_F(DebugControlTest, CheckFiltersByOperationAndNet)
{
    settings_.trace_insertion_delay = 1;
    control().set_settings(&settings_);
    EXPECT_TRUE(logger::FRLogger::instance().debug_checks_active());

    EXPECT_TRUE(control().check("insert_trace", "Net #3,Trace #9"));
    EXPECT_TRUE(control().check("INSERT_VIA", "Net #3")); // equalsIgnoreCase
    EXPECT_FALSE(control().check("compare_trace_insert_segment", "Net #3"));
    EXPECT_FALSE(control().check("", "Net #3"));
    EXPECT_FALSE(control().check(std::nullopt, 3, std::nullopt));

    settings_.filter_by_net = {"5"};
    EXPECT_FALSE(control().check("insert_trace", "Net #3"));
    EXPECT_TRUE(control().check("insert_trace", "Net #5"));
    EXPECT_FALSE(control().is_interested("Net #3"));
    EXPECT_TRUE(control().is_interested("Net #5"));
    // check(String, String) filters net -1 too; check(int, String) only filters nets >= 0
    EXPECT_FALSE(control().check("insert_trace", "Trace #1"));
    EXPECT_TRUE(control().check(std::optional<std::string_view>("insert_trace"), -1, std::nullopt));
}

TEST_F(DebugControlTest, PausedCheckWaitsForNext)
{
    settings_.single_step_execution = true;
    control().set_settings(&settings_);
    // Java has no removeDebugStateListener: the listener outlives the test.
    static RecordingStateListener listener;
    static const bool registered = (control().add_debug_state_listener(&listener), true);
    (void)registered;
    listener.states.clear();
    control().reset(); // single stepping: starts paused
    EXPECT_TRUE(control().is_paused());

    std::atomic<bool> done{false};
    std::thread worker([&done] {
        EXPECT_TRUE(DebugControl::instance().check("insert_trace", "Net #4"));
        done.store(true);
    });
    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(done.load());
    control().next();
    EXPECT_TRUE(wait_for(done));
    worker.join();

    EXPECT_TRUE(control().is_paused()); // a step stays paused
    EXPECT_EQ(control().peek_last_step_net(), 4);
    EXPECT_TRUE(control().should_continue_rewind(4));
    EXPECT_EQ(control().pop_last_step_net(), 4);
    EXPECT_EQ(control().pop_last_step_net(), -1);

    control().resume();
    ASSERT_GE(listener.states.size(), 2u);
    EXPECT_TRUE(listener.states[listener.states.size() - 2]);
    EXPECT_FALSE(listener.states.back());
}

TEST_F(DebugControlTest, FastForwardStopsWhenTheNetChanges)
{
    settings_.single_step_execution = true;
    control().set_settings(&settings_);
    control().pause();
    control().convert_to_fast_forward();
    EXPECT_FALSE(control().is_paused());

    EXPECT_TRUE(control().check("insert_trace", "Net #7"));
    EXPECT_TRUE(control().check("remove_trace", "Net #7"));
    EXPECT_FALSE(control().is_paused());

    std::atomic<bool> done{false};
    std::thread worker([&done] {
        EXPECT_TRUE(DebugControl::instance().check("insert_trace", "Net #8"));
        done.store(true);
    });
    for (int i = 0; i < 200 && !control().is_paused(); ++i)
    {
        std::this_thread::sleep_for(10ms);
    }
    EXPECT_TRUE(control().is_paused());
    EXPECT_FALSE(done.load());
    control().next();
    EXPECT_TRUE(wait_for(done));
    worker.join();

    EXPECT_EQ(control().pop_last_step_net(), 8);
    EXPECT_EQ(control().pop_last_step_net(), 7);
    EXPECT_EQ(control().pop_last_step_net(), 7);
}

TEST_F(DebugControlTest, FrLoggerTracePublishesTheEventsDebugControlSelects)
{
    settings_.trace_insertion_delay = 1;
    control().set_settings(&settings_);
    RecordingTraceListener listener;
    auto& frlogger = logger::FRLogger::instance();
    frlogger.add_trace_event_listener(&listener);

    EXPECT_TRUE(frlogger.trace("FoundConnectionInserter", "insert_trace", "inserted", "Net #2"));
    EXPECT_FALSE(frlogger.trace("FoundConnectionInserter", "compare_trace_insert_segment", "x", "Net #2"));
    frlogger.remove_trace_event_listener(&listener);

    ASSERT_EQ(listener.operations.size(), 1u);
    EXPECT_EQ(listener.operations[0], "insert_trace");
}

} // namespace
} // namespace freerouting::debug
