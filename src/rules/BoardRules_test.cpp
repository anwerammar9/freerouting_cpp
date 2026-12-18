// Tests for the port of Java rules.BoardRules / NetClasses.

#include "rules/BoardRules.h"

#include <gtest/gtest.h>

#include <memory>

#include "board/Padstack.h"
#include "geometry/planar/ConvexTileShape.h"
#include "geometry/planar/IntBox.h"

namespace freerouting::rules {
namespace {

board::LayerStructure two_layers()
{
    return board::LayerStructure(
        { std::make_shared<board::Layer>("F.Cu", true), std::make_shared<board::Layer>("B.Cu", true) });
}

TEST(BoardRulesTest, JavaDefaults)
{
    BoardRules rules(two_layers(), ClearanceMatrix::get_default_instance(two_layers(), 0));
    EXPECT_EQ(100000, rules.get_min_trace_half_width());
    EXPECT_EQ(100, rules.get_max_trace_half_width());
    EXPECT_EQ(AngleRestriction::FORTY_FIVE, rules.get_trace_angle_restriction());
    EXPECT_EQ(nullptr, rules.get_default_via_rule());
}

TEST(BoardRulesTest, DefaultNetClassIsCreatedOnDemandAndUsedForNewNets)
{
    BoardRules rules(two_layers(), 200);
    Net* net = rules.get_nets().add("GND", 1, false);
    ASSERT_NE(nullptr, net->get_net_class());
    EXPECT_EQ("default", net->get_net_class()->get_name());
    EXPECT_EQ(1500, net->get_net_class()->get_trace_half_width(0));
    EXPECT_EQ(1, net->get_net_class()->get_trace_clearance_class());
    EXPECT_EQ(1500, rules.get_trace_half_width(net->get_net_no(), 1));
}

TEST(BoardRulesTest, DefaultTraceWidthsUpdateMinAndMax)
{
    BoardRules rules(two_layers(), 200);
    rules.set_default_trace_half_widths(125);
    EXPECT_EQ(125, rules.get_min_trace_half_width());
    EXPECT_EQ(125, rules.get_max_trace_half_width());
    rules.set_default_trace_half_width(1, 300);
    EXPECT_EQ(300, rules.get_default_trace_half_width(1));
    EXPECT_EQ(300, rules.get_max_trace_half_width());
    Net* net = rules.get_nets().add("N1", 1, false);
    EXPECT_TRUE(rules.trace_widths_are_layer_dependent(net->get_net_no()));
}

TEST(BoardRulesTest, AppendNetClassReturnsTheExistingClassAndCopiesTheDefaults)
{
    BoardRules rules(two_layers(), 200);
    rules.set_default_trace_half_widths(150);
    NetClass* power = rules.append_net_class("power");
    EXPECT_EQ(power, rules.append_net_class("power"));
    EXPECT_EQ(150, power->get_trace_half_width(0));
    NetClass* generated = rules.get_new_net_class();
    EXPECT_EQ("class1", generated->get_name());
    EXPECT_EQ(3, rules.get_net_classes().count());
}

TEST(BoardRulesTest, DefaultViaRuleTakesTheSmallestViaPerLayerRange)
{
    BoardRules rules(two_layers(), 200);
    auto make_padstack = [](const std::string& p_name, int p_half) {
        std::vector<std::unique_ptr<geometry::planar::Shape>> shapes;
        for (int i = 0; i < 2; ++i)
        {
            shapes.push_back(std::make_unique<geometry::planar::ConvexTileShape>(
                std::make_unique<geometry::planar::IntBox>(-p_half, -p_half, p_half, p_half)));
        }
        return std::make_unique<board::Padstack>(p_name, 1, std::move(shapes), true, false);
    };
    auto big = make_padstack("big", 400);
    auto small = make_padstack("small", 300);
    rules.get_via_infos().add(std::make_shared<ViaInfo>("big", big.get(), 1, false, &rules));
    rules.get_via_infos().add(std::make_shared<ViaInfo>("small", small.get(), 1, false, &rules));
    NetClass* default_class = rules.get_default_net_class();
    rules.create_default_via_rule(default_class, "default");
    ViaRule* rule = rules.get_default_via_rule();
    ASSERT_NE(nullptr, rule);
    EXPECT_EQ(rule, default_class->get_via_rule());
    EXPECT_EQ(rule, rules.get_via_rule("default"));
    ASSERT_EQ(1, rule->via_count());
    EXPECT_EQ("small", rule->get_via(0)->get_name());
    EXPECT_DOUBLE_EQ(600.0, rules.get_default_via_diameter());
}

// Java RoutingBoard.deepCopy serializes the rules with the board; the optimizer workers route on
// such copies at once, so a copy must not share (or point into) the rules of its source.
TEST(BoardRulesTest, DeepCopyIsIndependentAndRemapsItsReferences)
{
    BoardRules rules(two_layers(), 200);
    std::vector<std::unique_ptr<geometry::planar::Shape>> shapes;
    for (int i = 0; i < 2; ++i)
    {
        shapes.push_back(std::make_unique<geometry::planar::ConvexTileShape>(
            std::make_unique<geometry::planar::IntBox>(-300, -300, 300, 300)));
    }
    auto padstack = std::make_unique<board::Padstack>("via", 1, std::move(shapes), true, false);
    rules.get_via_infos().add(std::make_shared<ViaInfo>("via", padstack.get(), 1, false, &rules));
    NetClass* default_class = rules.get_default_net_class();
    rules.create_default_via_rule(default_class, "default");
    NetClass* power = rules.append_net_class("power");
    power->set_trace_half_width(1, 700);
    rules.get_nets().add("GND", 1, false)->set_net_class(power);
    rules.get_nets().add("N1", 1, true);
    rules.set_pin_edge_to_turn_dist(250.0);
    rules.set_ignore_conduction(false);
    rules.set_hole_clearance(40);
    rules.set_default_trace_half_widths(125);

    std::unique_ptr<BoardRules> copy = rules.deep_copy();
    ASSERT_NE(nullptr, copy);
    EXPECT_NE(&rules.get_clearance_matrix(), &copy->get_clearance_matrix());
    EXPECT_EQ(rules.get_clearance_matrix().get_value(1, 1, 0), copy->get_clearance_matrix().get_value(1, 1, 0));
    EXPECT_EQ(250.0, copy->get_pin_edge_to_turn_dist());
    EXPECT_FALSE(copy->is_ignore_conduction());
    EXPECT_EQ(40, copy->get_hole_clearance());
    EXPECT_EQ(rules.get_min_trace_half_width(), copy->get_min_trace_half_width());
    EXPECT_EQ(rules.get_max_trace_half_width(), copy->get_max_trace_half_width());

    ASSERT_EQ(2, copy->get_net_classes().count());
    NetClass* copied_power = copy->get_net_classes().get("power");
    ASSERT_NE(nullptr, copied_power);
    EXPECT_NE(power, copied_power);
    EXPECT_EQ(700, copied_power->get_trace_half_width(1));
    EXPECT_EQ(&copy->get_clearance_matrix(), &copied_power->get_clearance_matrix());

    ViaRule* copied_rule = copy->get_via_rule("default");
    ASSERT_NE(nullptr, copied_rule);
    EXPECT_NE(rules.get_via_rule("default"), copied_rule);
    EXPECT_EQ(copied_rule, copied_power->get_via_rule());
    EXPECT_EQ(copied_rule, copy->get_default_net_class()->get_via_rule());
    ASSERT_EQ(1, copied_rule->via_count());
    EXPECT_EQ(copy->get_via_infos().get(0), copied_rule->get_via(0));
    EXPECT_NE(rules.get_via_infos().get(0), copied_rule->get_via(0));
    EXPECT_EQ(padstack.get(), copied_rule->get_via(0)->get_padstack());

    ASSERT_EQ(2, copy->get_nets().max_net_no());
    Net* copied_gnd = copy->get_nets().get(1);
    ASSERT_NE(nullptr, copied_gnd);
    EXPECT_NE(rules.get_nets().get(1), copied_gnd);
    EXPECT_EQ("GND", copied_gnd->get_name());
    EXPECT_EQ(copied_power, copied_gnd->get_net_class());
    EXPECT_TRUE(copy->get_nets().get(2)->contains_plane());
    EXPECT_EQ(copy->get_default_net_class(), copy->get_nets().get(2)->get_net_class());

    copy->set_pin_edge_to_turn_dist(-1);
    copied_power->set_trace_half_width(1, 900);
    EXPECT_EQ(250.0, rules.get_pin_edge_to_turn_dist());
    EXPECT_EQ(700, power->get_trace_half_width(1));
    // New nets of the copy get the copy's default class.
    EXPECT_EQ(copy->get_default_net_class(), copy->get_nets().add("N3", 1, false)->get_net_class());
}

} // namespace
} // namespace freerouting::rules
