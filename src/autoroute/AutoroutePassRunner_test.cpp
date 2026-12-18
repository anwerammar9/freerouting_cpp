// Regression tests for the Java-faithful autoroute pass logging helpers
// (AutoroutePassRunner.cpp, port of Java AutoroutePassRunner.logIncompleteDetails /
// logTailRemoval and the failure message in runSingleThread). These pin the exact
// log text so tools/first_divergence.py can compare a Java and a C++ route log.

#include <memory>
#include <string>
#include <vector>

#include "autoroute/AutorouteAttemptState.h"
#include "autoroute/AutoroutePassRunner.h"
#include "board/Layer.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "drc/DesignRulesChecker.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/PolygonShape.h"
#include "gtest/gtest.h"
#include "logger/FRLogger.h"
#include "rules/BoardRules.h"
#include "settings/ProfileSettings.h"

namespace freerouting::autoroute {
namespace {

/**
 * A padstack that lives as long as the test program (T618b): pins and vias do not own their padstack, the board
 * library does (Java and the DSN path).
 */
freerouting::board::Padstack* new_test_padstack(const std::string& p_name)
{
    static std::vector<std::unique_ptr<freerouting::board::Padstack>> padstacks;
    return padstacks.emplace_back(std::make_unique<freerouting::board::Padstack>(p_name)).get();
}

namespace fr = freerouting;

std::shared_ptr<fr::board::RoutingBoard> make_routing_board()
{
    std::vector<std::shared_ptr<fr::board::Layer>> layers;
    layers.push_back(std::make_shared<fr::board::Layer>("Top", true));
    layers.push_back(std::make_shared<fr::board::Layer>("Bottom", true));
    fr::board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<fr::rules::BoardRules>(layer_structure, 10);
    board_rules->get_nets().add("net1", 1, false);
    board_rules->get_nets().add("net2", 1, false);
    return std::make_shared<fr::board::RoutingBoard>(
        fr::geometry::planar::IntBox(0, 0, 10000, 10000), layer_structure,
        std::move(board_rules), nullptr);
}

fr::board::Pin* insert_smd_pin(fr::board::RoutingBoard* p_board,
                               const fr::geometry::planar::IntPoint& p_center,
                               const std::vector<int>& p_nets, int p_pad_half_width)
{
    auto* pin = new fr::board::Pin(7, 1, p_nets, 1, p_board->generate_item_id(),
                                   fr::board::FixedState::NOT_FIXED, p_board);
    pin->set_center(p_center);
    auto* padstack = new_test_padstack("p1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    padstack->add_shape(0, std::make_unique<fr::geometry::planar::PolygonShape>(
        std::vector<fr::geometry::planar::IntPoint>{
            {-p_pad_half_width, -p_pad_half_width},
            {p_pad_half_width, -p_pad_half_width},
            {p_pad_half_width, p_pad_half_width},
            {-p_pad_half_width, p_pad_half_width}}));
    pin->set_padstack(padstack);
    pin->set_bounding_box(fr::geometry::planar::IntBox(
        p_center.x - p_pad_half_width, p_center.y - p_pad_half_width,
        p_center.x + p_pad_half_width, p_center.y + p_pad_half_width));
    p_board->get_search_tree_manager()->insert(pin);
    p_board->add_item(std::unique_ptr<fr::board::Pin>(pin));
    return pin;
}

/** Restores the logger to the default level/flag when the test ends. */
class ScopedTraceLogger
{
public:
    ScopedTraceLogger()
    {
        auto& log = fr::logger::FRLogger::instance();
        log.set_log_level(fr::logger::LogLevel::Trace);
        log.set_granular_trace_enabled(true);
        log.clear_entries();
    }
    ~ScopedTraceLogger()
    {
        auto& log = fr::logger::FRLogger::instance();
        log.set_log_level(fr::logger::LogLevel::Info);
        log.set_granular_trace_enabled(false);
        log.clear_entries();
    }
};

/** Restores the logger to the default DEBUG-scoped state when the test ends. */
class ScopedDebugLogger
{
public:
    ScopedDebugLogger()
    {
        auto& log = fr::logger::FRLogger::instance();
        log.set_log_level(fr::logger::LogLevel::Debug);
        log.clear_entries();
    }
    ~ScopedDebugLogger()
    {
        auto& log = fr::logger::FRLogger::instance();
        log.set_log_level(fr::logger::LogLevel::Info);
        log.clear_entries();
    }
};

} // namespace

TEST(AutoroutePassRunnerLogTest, FailedToRouteMessageMatchesJavaFormat)
{
    // Java AutoroutePassRunner.java:283-295:
    //   "Pass #<n>: Failed to route <SimpleName> on net '<name>' (<remaining> items
    //    remaining, <failures> failures). State: <state>"
    const std::string message = failed_to_route_message(
        /*pass_no=*/3, "Pin", "GND", /*items_remaining=*/2, /*failure_count=*/1,
        AutorouteAttemptState::FAILED);
    EXPECT_EQ(message,
              "Pass #3: Failed to route Pin on net 'GND' (2 items remaining, 1 failures). "
              "State: FAILED");
}

TEST(AutoroutePassRunnerLogTest, LogTailRemovalWritesJavaCompareTraceRecord)
{
    ScopedTraceLogger scoped;
    log_tail_removal(/*pass_no=*/5, /*incomplete_count=*/42, /*before=*/true);
    log_tail_removal(/*pass_no=*/5, /*incomplete_count=*/40, /*before=*/false);

    const auto& entries = fr::logger::FRLogger::instance().entries();
    ASSERT_EQ(entries.size(), 2u);
    // FRLogger.trace(method, operation, message, impacted) formats exactly
    // "[<method>] [<operation>] <message>: <impacted>" (Java FRLogger.java:410-436).
    EXPECT_EQ(entries[0].message,
              "[BatchAutorouter.autoroute_pass] [compare_trace_remove_tails] "
              "Incompletes before remove_tails=42: Autorouter pass #5");
    EXPECT_EQ(entries[1].message,
              "[BatchAutorouter.autoroute_pass] [compare_trace_remove_tails] "
              "Incompletes after remove_tails=40: Autorouter pass #5");
}

TEST(AutoroutePassRunnerLogTest, LogIncompleteDetailsWritesPassAndNetLines)
{
    auto board = make_routing_board();
    insert_smd_pin(board.get(), fr::geometry::planar::IntPoint(200, 200), {1}, 50);
    insert_smd_pin(board.get(), fr::geometry::planar::IntPoint(6000, 5000), {1}, 50);
    fr::drc::DesignRulesChecker drc(board.get(), fr::settings::DesignRulesCheckerSettings{});
    drc.calculate_all_incompletes();
    ASSERT_EQ(drc.get_incomplete_count(), 1);

    ScopedDebugLogger scoped;
    log_incomplete_details(/*pass_no=*/1, /*items_to_go_count=*/45, drc, board.get());

    const auto& entries = fr::logger::FRLogger::instance().entries();
    ASSERT_EQ(entries.size(), 2u);
    EXPECT_EQ(entries[0].message, "Pass #1: 1 incompletes across 45 items to route");
    EXPECT_EQ(entries[1].message, "  Net 'net1' has 1 incomplete(s)");
}

TEST(AutoroutePassRunnerLogTest, LogIncompleteDetailsIsSilentWhenNoIncompletes)
{
    // Java logIncompleteDetails returns immediately when the incomplete count is 0.
    auto board = make_routing_board();
    fr::drc::DesignRulesChecker drc(board.get(), fr::settings::DesignRulesCheckerSettings{});
    drc.calculate_all_incompletes();
    ASSERT_EQ(drc.get_incomplete_count(), 0);

    ScopedDebugLogger scoped;
    log_incomplete_details(/*pass_no=*/1, /*items_to_go_count=*/45, drc, board.get());
    EXPECT_TRUE(fr::logger::FRLogger::instance().entries().empty());
}

} // namespace freerouting::autoroute
