#include "autoroute/BatchAutorouter.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "board/Layer.h"
#include "board/RoutingBoard.h"
#include "geometry/planar/IntBox.h"
#include "rules/BoardRules.h"
#include "settings/RouterSettings.h"
#include "settings/sources/DefaultSettings.h"

namespace freerouting::autoroute {
namespace {

std::shared_ptr<board::RoutingBoard> make_board(int p_width, int p_height)
{
    std::vector<std::shared_ptr<board::Layer>> layers = {
        std::make_shared<board::Layer>("top", true),
        std::make_shared<board::Layer>("bottom", true),
    };
    board::LayerStructure layer_structure(layers);
    auto rules = std::make_unique<rules::BoardRules>(layer_structure, 10);
    return std::make_shared<board::RoutingBoard>(geometry::planar::IntBox(0, 0, p_width, p_height),
                                                 layer_structure, std::move(rules));
}

settings::RouterSettings board_settings(const board::RoutingBoard& p_board)
{
    settings::RouterSettings settings = settings::sources::DefaultSettings::create_settings();
    settings.set_layer_count(p_board.get_layer_count());
    settings.apply_board_specific_optimizations(p_board);
    return settings;
}

// Java BatchAutorouter(RoutingJob): the trace costs carry the preferred directions.
TEST(BatchAutorouterTest, ApplyJobSettingsTakesTheTraceCostsFromTheSettings)
{
    auto board = make_board(300000, 200000);
    settings::RouterSettings settings = board_settings(*board);

    BatchAutorouter router;
    router.set_board(board.get());
    router.set_settings(settings);
    router.apply_job_settings();

    // 300 x 200: layer 0 prefers horizontal (undesired surcharge 1.5), layer 1 vertical (0.7).
    ASSERT_EQ(router.get_trace_costs().size(), 2u);
    EXPECT_EQ(router.get_trace_costs()[0].horizontal, 1.0);
    EXPECT_EQ(router.get_trace_costs()[0].vertical, 1.0 + 0.1 * 15.0);
    EXPECT_EQ(router.get_trace_costs()[1].horizontal, 1.0 + 0.1 * 7.0);
    EXPECT_EQ(router.get_trace_costs()[1].vertical, 1.0);

    EXPECT_EQ(router.get_start_ripup_costs(), settings.get_start_ripup_costs());
    EXPECT_EQ(router.get_trace_pull_tight_accuracy(), settings.trace_pull_tight_accuracy.value_or(500));
    // DefaultSettings enables the fanout pre-pass, so Java keeps the unconnected vias.
    EXPECT_FALSE(router.is_remove_unconnected_vias());
}

TEST(BatchAutorouterTest, ApplyJobSettingsRemovesUnconnectedViasWhenFanoutIsDisabled)
{
    auto board = make_board(300000, 200000);
    settings::RouterSettings settings = board_settings(*board);
    settings.fanout.enabled = false;

    BatchAutorouter router;
    router.set_board(board.get());
    router.set_settings(settings);
    router.apply_job_settings();
    EXPECT_TRUE(router.is_remove_unconnected_vias());
}

// Java: without preferred directions every layer costs (preferred, preferred).
TEST(BatchAutorouterTest, TraceCostsWithoutPreferredDirections)
{
    auto board = make_board(300000, 200000);
    settings::RouterSettings settings = board_settings(*board);
    (*settings.scoring.preferred_direction_trace_cost)[1] = 1.25;

    BatchAutorouter router;
    router.set_board(board.get());
    router.set_settings(settings);
    router.init_trace_costs(false);

    ASSERT_EQ(router.get_trace_costs().size(), 2u);
    EXPECT_EQ(router.get_trace_costs()[0].horizontal, 1.0);
    EXPECT_EQ(router.get_trace_costs()[0].vertical, 1.0);
    EXPECT_EQ(router.get_trace_costs()[1].horizontal, 1.25);
    EXPECT_EQ(router.get_trace_costs()[1].vertical, 1.25);
}

} // namespace
} // namespace freerouting::autoroute
