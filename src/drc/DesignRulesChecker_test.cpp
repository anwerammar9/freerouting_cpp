#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "board/Layer.h"
#include "board/Padstack.h"
#include "board/Pin.h"
#include "board/PolylineTrace.h"
#include "board/RoutingBoard.h"
#include "board/ShapeSearchTree.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "drc/DesignRulesChecker.h"
#include "drc/DrcReport.h"
#include "drc/drc_json_internal.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/PolygonShape.h"
#include "geometry/planar/Polyline.h"
#include "geometry/planar/Simplex.h"
#include "gtest/gtest.h"
#include "rules/BoardRules.h"
#include "settings/ProfileSettings.h"

namespace freerouting::drc {
namespace {

/** A padstack owned by the test program: the board library of these tests does not own it. */
freerouting::board::Padstack* new_test_padstack(const std::string& p_name)
{
    static std::vector<std::unique_ptr<freerouting::board::Padstack>> padstacks;
    return padstacks.emplace_back(std::make_unique<freerouting::board::Padstack>(p_name)).get();
}

std::shared_ptr<board::RoutingBoard> make_routing_board(int p_default_clearance)
{
    std::vector<std::shared_ptr<board::Layer>> layers;
    layers.push_back(std::make_shared<board::Layer>("Top", true));
    layers.push_back(std::make_shared<board::Layer>("Bottom", true));
    board::LayerStructure layer_structure(layers);
    auto board_rules = std::make_unique<rules::BoardRules>(layer_structure, p_default_clearance);
    board_rules->get_nets().add("net1", 1, false);
    board_rules->get_nets().add("net2", 1, false);
    return std::make_shared<board::RoutingBoard>(
        geometry::planar::IntBox(0, 0, 10000, 10000),
        layer_structure, std::move(board_rules), nullptr);
}

board::PolylineTrace* insert_trace(board::RoutingBoard* p_board,
                                   const std::vector<geometry::planar::IntPoint>& p_corners,
                                   const std::vector<int>& p_nets)
{
    auto polyline = std::make_shared<geometry::planar::Polyline>(
        geometry::planar::Polyline::from_corners(p_corners));
    return p_board->insert_trace_without_cleaning(polyline, 0, 50, p_nets, 1,
                                                  board::FixedState::NOT_FIXED);
}

board::Via* insert_via(board::RoutingBoard* p_board,
                       const geometry::planar::IntPoint& p_center,
                       const std::vector<int>& p_nets, int p_pad_half_width)
{
    auto* padstack = new_test_padstack("v1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(1);
    padstack->add_shape(0, std::make_unique<geometry::planar::PolygonShape>(
        std::vector<geometry::planar::IntPoint>{
            {static_cast<int64_t>(-p_pad_half_width), static_cast<int64_t>(-p_pad_half_width)},
            {static_cast<int64_t>(p_pad_half_width), static_cast<int64_t>(-p_pad_half_width)},
            {static_cast<int64_t>(p_pad_half_width), static_cast<int64_t>(p_pad_half_width)},
            {static_cast<int64_t>(-p_pad_half_width), static_cast<int64_t>(p_pad_half_width)}}));
    auto* via = new board::Via(padstack, p_center, p_nets, 1,
                               p_board->generate_item_id(), 0,
                               board::FixedState::NOT_FIXED, true, p_board);
    via->set_bounding_box(geometry::planar::IntBox(
        p_center.x - p_pad_half_width, p_center.y - p_pad_half_width,
        p_center.x + p_pad_half_width, p_center.y + p_pad_half_width));
    p_board->get_search_tree_manager()->insert(via);
    p_board->add_item(std::unique_ptr<board::Via>(via));
    return via;
}

board::Pin* insert_smd_pin(board::RoutingBoard* p_board,
                           const geometry::planar::IntPoint& p_center,
                           const std::vector<int>& p_nets, int p_pad_half_width)
{
    auto* pin = new board::Pin(7, 1, p_nets, 1, p_board->generate_item_id(),
                               board::FixedState::NOT_FIXED, p_board);
    pin->set_center(p_center);
    auto* padstack = new_test_padstack("p1");
    padstack->set_from_layer(0);
    padstack->set_to_layer(0);
    padstack->add_shape(0, std::make_unique<geometry::planar::PolygonShape>(
        std::vector<geometry::planar::IntPoint>{
            {static_cast<int64_t>(-p_pad_half_width), static_cast<int64_t>(-p_pad_half_width)},
            {static_cast<int64_t>(p_pad_half_width), static_cast<int64_t>(-p_pad_half_width)},
            {static_cast<int64_t>(p_pad_half_width), static_cast<int64_t>(p_pad_half_width)},
            {static_cast<int64_t>(-p_pad_half_width), static_cast<int64_t>(p_pad_half_width)}}));
    pin->set_padstack(padstack);
    pin->set_bounding_box(geometry::planar::IntBox(
        p_center.x - p_pad_half_width, p_center.y - p_pad_half_width,
        p_center.x + p_pad_half_width, p_center.y + p_pad_half_width));
    p_board->get_search_tree_manager()->insert(pin);
    p_board->add_item(std::unique_ptr<board::Pin>(pin));
    return pin;
}

TEST(DesignRulesCheckerTest, DetectsClearanceViolationBetweenDifferentNets)
{
    // Default clearance 1000; two parallel traces on different nets separated
    // by 400 centre-to-centre (300 edge-to-edge) = a clearance violation.
    auto board = make_routing_board(1000);
    board::PolylineTrace* trace1 = insert_trace(
        board.get(), {geometry::planar::IntPoint(1000, 1000),
                      geometry::planar::IntPoint(3000, 1000)}, {1});
    board::PolylineTrace* trace2 = insert_trace(
        board.get(), {geometry::planar::IntPoint(1000, 1400),
                      geometry::planar::IntPoint(3000, 1400)}, {2});
    ASSERT_NE(trace1, nullptr);
    ASSERT_NE(trace2, nullptr);

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    auto violations = checker.get_all_clearance_violations();

    ASSERT_GE(violations.size(), 1u);
    const auto& v = violations[0];
    EXPECT_EQ(v->get_layer(), 0);
    EXPECT_NEAR(v->get_expected_clearance(), 1000.0, 1e-6);
    EXPECT_LT(v->get_actual_clearance(), v->get_expected_clearance());
    EXPECT_NE(v->get_shape(), nullptr);
    // Java parity: the DRC walks the item list newest first (descending item id), so the
    // later inserted trace (net 2) is the first item of the violation.
    EXPECT_EQ(v->get_first_item()->get_net_nos()[0], 2);
    EXPECT_EQ(v->get_second_item()->get_net_nos()[0], 1);
}

TEST(DesignRulesCheckerTest, ViaNearForeignTraceIsClassifiedAsHoleClearance)
{
    // Java parity (DesignRulesChecker 562-564): any violation involving a Via or Pin is "holeClearance".
    auto board = make_routing_board(1000);
    insert_via(board.get(), geometry::planar::IntPoint(2000, 1000), {1}, 50);
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1300),
                               geometry::planar::IntPoint(3000, 1300)}, {2});

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    std::string json = checker.generate_report_json("test.dsn", "mm");
    EXPECT_NE(json.find("\"type\": \"holeClearance\""), std::string::npos);
    EXPECT_NE(json.find("Hole clearance violation between"), std::string::npos);
    EXPECT_EQ(json.find("\"type\": \"clearance\""), std::string::npos);
}

TEST(DesignRulesCheckerTest, NoClearanceViolationForFarApartTraces)
{
    auto board = make_routing_board(100);
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1000),
                               geometry::planar::IntPoint(3000, 1000)}, {1});
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 4000),
                               geometry::planar::IntPoint(3000, 4000)}, {2});

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    auto violations = checker.get_all_clearance_violations();
    EXPECT_TRUE(violations.empty());
}

TEST(DesignRulesCheckerTest, ReportJsonMatchesKiCadSchemaShape)
{
    auto board = make_routing_board(1000);
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1000),
                               geometry::planar::IntPoint(3000, 1000)}, {1});
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1400),
                               geometry::planar::IntPoint(3000, 1400)}, {2});

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    std::string json = checker.generate_report_json("test.dsn", "mm");

    EXPECT_NE(json.find("\"$schema\""), std::string::npos);
    EXPECT_NE(json.find("\"coordinateUnits\": \"mm\""), std::string::npos);
    EXPECT_NE(json.find("\"kicadVersion\": \"N/A\""), std::string::npos);
    EXPECT_NE(json.find("\"source\": \"test.dsn\""), std::string::npos);
    EXPECT_NE(json.find("\"unconnectedItems\": ["), std::string::npos);
    EXPECT_NE(json.find("\"type\": \"clearance\""), std::string::npos);
    EXPECT_NE(json.find("\"severity\": \"error\""), std::string::npos);
    // Newest item first (Java item-list order), see DetectsClearanceViolationBetweenDifferentNets.
    EXPECT_NE(json.find("Clearance violation between Trace [net2] and Trace [net1]"),
              std::string::npos);
}

TEST(DesignRulesCheckerTest, DetectsIsolatedItemsOnSameNet)
{
    auto board = make_routing_board(10);
    board::Via* via1 = insert_via(board.get(), geometry::planar::IntPoint(200, 200), {1}, 50);
    board::Via* via2 = insert_via(board.get(), geometry::planar::IntPoint(6000, 5000), {1}, 50);
    ASSERT_NE(via1, nullptr);
    ASSERT_NE(via2, nullptr);

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    auto unconnected = checker.get_all_unconnected_items();

    bool found_group = false;
    for (const UnconnectedItems& u : unconnected)
    {
        if (u.get_type() == "unconnectedItems")
        {
            found_group = true;
            board::ItemSet items(u.get_all_items().begin(), u.get_all_items().end());
            EXPECT_TRUE(items.count(via1) > 0);
            EXPECT_TRUE(items.count(via2) > 0);
        }
    }
    EXPECT_TRUE(found_group);
}

TEST(DesignRulesCheckerTest, DetectsDanglingTrace)
{
    auto board = make_routing_board(10);
    board::Via* via1 = insert_via(board.get(), geometry::planar::IntPoint(200, 200), {1}, 50);
    board::PolylineTrace* tail_trace = insert_trace(
        board.get(), {geometry::planar::IntPoint(5000, 5000),
                      geometry::planar::IntPoint(6000, 4000)}, {2});
    ASSERT_NE(via1, nullptr);
    ASSERT_NE(tail_trace, nullptr);
    EXPECT_TRUE(tail_trace->is_tail());

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    auto unconnected = checker.get_all_unconnected_items();

    bool found_dangling = false;
    for (const UnconnectedItems& u : unconnected)
    {
        if (u.get_type() == "track_dangling" && u.get_first() == tail_trace)
        {
            found_dangling = true;
        }
    }
    EXPECT_TRUE(found_dangling);
}

TEST(DesignRulesCheckerTest, ComputesIncompletesAndAirlines)
{
    auto board = make_routing_board(10);
    board::Pin* pin1 = insert_smd_pin(board.get(), geometry::planar::IntPoint(200, 200), {1}, 50);
    board::Pin* pin2 = insert_smd_pin(board.get(), geometry::planar::IntPoint(6000, 5000), {1}, 50);
    ASSERT_NE(pin1, nullptr);
    ASSERT_NE(pin2, nullptr);

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    checker.calculate_all_incompletes();

    EXPECT_EQ(checker.get_incomplete_count(1), 1);
    EXPECT_EQ(checker.get_incomplete_count(2), 0);
    EXPECT_EQ(checker.get_incomplete_count(), 1);

    auto airlines = checker.get_all_airlines();
    ASSERT_EQ(airlines.size(), 1u);
    EXPECT_EQ(airlines[0]->from_item == pin1 || airlines[0]->from_item == pin2, true);

    EXPECT_EQ(checker.get_net_incompletes(42), nullptr);
}

TEST(DesignRulesCheckerTest, GeneratesSummary)
{
    auto board = make_routing_board(1000);
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1000),
                               geometry::planar::IntPoint(3000, 1000)}, {1});
    insert_trace(board.get(), {geometry::planar::IntPoint(1000, 1400),
                               geometry::planar::IntPoint(3000, 1400)}, {2});

    DesignRulesChecker checker(board.get(), settings::DesignRulesCheckerSettings());
    DrcSummaryResponse summary = checker.generate_summary();

    EXPECT_EQ(summary.clearance_violations_count, 1);
    EXPECT_GE(summary.violations.size(), 1u);
    EXPECT_EQ(summary.violations[0].type, "clearance");
    EXPECT_EQ(summary.violations[0].severity, "error");
    ASSERT_TRUE(summary.violations[0].expected_clearance_mm.has_value());
    ASSERT_TRUE(summary.violations[0].shortfall_mm.has_value());
    EXPECT_NEAR(summary.violations[0].shortfall_mm.value()
                    - (summary.violations[0].expected_clearance_mm.value()
                       - summary.violations[0].actual_clearance_mm.value()),
                0.0, 1e-6);
    EXPECT_FALSE(summary.hints.empty());

    std::string json = summary.to_json();
    EXPECT_NE(json.find("\"clearance_violations_count\":1"), std::string::npos);
}

// T701: Java writes the report with GsonProvider.GSON (pretty printing, doubles as "%.2f" BigDecimals).
TEST(DrcReportJsonTest, IsWrittenLikeGson)
{
    DrcReport report("mm", "board.dsn", "Freerouting 2.1.0");
    report.date = "2026-12-15T00:00:00Z";
    report.quality_score = 1000.0;
    report.optimizer_score = 606.606384277;
    EXPECT_EQ(report.to_json(),
              "{\n"
              "  \"$schema\": \"https://schemas.kicad.org/drc.v1.json\",\n"
              "  \"coordinateUnits\": \"mm\",\n"
              "  \"date\": \"2026-12-15T00:00:00Z\",\n"
              "  \"kicadVersion\": \"N/A\",\n"
              "  \"freeroutingVersion\": \"Freerouting 2.1.0\",\n"
              "  \"source\": \"board.dsn\",\n"
              "  \"unconnectedItems\": [],\n"
              "  \"violations\": [],\n"
              "  \"schematicParity\": [],\n"
              "  \"qualityScore\": 1000.00,\n"
              "  \"optimizerScore\": 606.61\n"
              "}");
}

TEST(DrcReportJsonTest, GsonDoublesAndNesting)
{
    std::string value;
    detail::json_append_gson_double(value, -0.001);
    EXPECT_EQ(value, "0.00");
    value.clear();
    detail::json_append_gson_double(value, 2.345);
    EXPECT_EQ(value, "2.35");
    // Java rounds the shortest decimal form HALF_UP; printf("%.2f") gives 103.50 and -119.60 here.
    EXPECT_EQ(detail::java_format_2f(103.505), "103.51");
    EXPECT_EQ(detail::java_format_2f(-119.605), "-119.61");
    EXPECT_EQ(detail::java_format_2f(9.995), "10.00");
    EXPECT_EQ(detail::java_format_2f(-0.004), "-0.00");
    EXPECT_EQ(detail::java_format_2f(1000.0), "1000.00");
    EXPECT_EQ(detail::java_format_2f(1e20), "100000000000000000000.00");
    value.clear();
    detail::json_append_gson_double(value, std::nan(""));
    EXPECT_EQ(value, "null");
    EXPECT_EQ(detail::gson_pretty(R"({"a":[{"b":"x,{y}:"},{}],"c":{"d":1}})"),
              "{\n  \"a\": [\n    {\n      \"b\": \"x,{y}:\"\n    },\n    {}\n  ],\n  \"c\": {\n    \"d\": 1\n  }\n}");
}

// T809: snapshot_incompletes / incomplete_count_since give get_incomplete_count(), recounting only the
// nets whose items changed since the snapshot.
TEST(DesignRulesCheckerTest, IncompleteCountSinceSnapshotRecountsChangedNets)
{
    auto board = make_routing_board(10);
    ASSERT_NE(insert_smd_pin(board.get(), geometry::planar::IntPoint(200, 200), {1}, 50), nullptr);
    ASSERT_NE(insert_smd_pin(board.get(), geometry::planar::IntPoint(6000, 5000), {1}, 50), nullptr);
    ASSERT_NE(insert_smd_pin(board.get(), geometry::planar::IntPoint(200, 7000), {2}, 50), nullptr);
    ASSERT_NE(insert_smd_pin(board.get(), geometry::planar::IntPoint(3000, 7000), {2}, 50), nullptr);

    const DesignRulesChecker before(board.get(), settings::DesignRulesCheckerSettings());
    const DesignRulesChecker::IncompleteSnapshot snapshot = before.snapshot_incompletes();
    ASSERT_GE(snapshot.net_count.size(), 2u);
    EXPECT_EQ(1, snapshot.net_count[0]);
    EXPECT_EQ(1, snapshot.net_count[1]);
    EXPECT_EQ(2, snapshot.total);
    // Nothing changed: the snapshot counts are reused.
    EXPECT_EQ(2, before.incomplete_count_since(snapshot));

    // Connect net 2: only that net changes.
    ASSERT_NE(insert_trace(board.get(), {geometry::planar::IntPoint(200, 7000),
                                         geometry::planar::IntPoint(3000, 7000)}, {2}),
              nullptr);
    const DesignRulesChecker after(board.get(), settings::DesignRulesCheckerSettings());
    DesignRulesChecker full(board.get(), settings::DesignRulesCheckerSettings());
    full.calculate_all_incompletes();
    EXPECT_EQ(1, full.get_incomplete_count());
    EXPECT_EQ(full.get_incomplete_count(), after.incomplete_count_since(snapshot));
    EXPECT_EQ(full.get_incomplete_count(), after.snapshot_incompletes().total);
}

} // namespace
} // namespace freerouting::drc
