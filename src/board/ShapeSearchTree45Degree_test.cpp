// Tests for ShapeSearchTree45Degree (Java board.searchtree.ShapeSearchTree45Degree, T506a).
// The golden rooms in tests/data/expected/Issue026-J2_reference.dsn.tree45.txt were produced by a
// throwaway Java program calling completeShape on the Java autoroute tree of the same board
// (see docs/migration/MIGRATION_board.md, T506a).

#include "board/ShapeSearchTree.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include "board/ConductionArea.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/SearchTreeManager.h"
#include "designforms/specctra/DsnReader.h"
#include "geometry/planar/IntBox.h"
#include "geometry/planar/IntOctagon.h"

namespace freerouting::board {
namespace {

namespace fp = geometry::planar;

std::unique_ptr<RoutingBoard> load_board(const std::string& p_dsn)
{
    std::ifstream input(std::string(FREEROUTING_TEST_DATA_DIR) + "/" + p_dsn, std::ios::binary);
    designforms::specctra::BoardReadResult result = designforms::specctra::DsnReader::read_board(input, p_dsn);
    auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&result);
    return success != nullptr ? std::move(success->board) : nullptr;
}

std::string octagon_text(const fp::IntOctagon& p_oct)
{
    std::ostringstream out;
    out << p_oct.left << ' ' << p_oct.bottom << ' ' << p_oct.right << ' ' << p_oct.top << ' ' << p_oct.left_top << ' '
        << p_oct.right_bottom << ' ' << p_oct.left_bottom << ' ' << p_oct.right_top;
    return out.str();
}

TEST(ShapeSearchTree45DegreeTest, RestrainedShapesCutTheRoomAtAnObstacleLine)
{
    const fp::IntOctagon room = fp::IntBox(0, 0, 100, 100).bounding_octagon();
    const fp::IntOctagon obstacle = fp::IntBox(40, 40, 60, 60).bounding_octagon();
    // Outside of the left border line (line 6): x <= 40; inside: x >= 40.
    const fp::IntOctagon outside = ShapeSearchTree45Degree::calc_outside_restrained_shape(obstacle, 6, room);
    EXPECT_EQ(0, outside.left);
    EXPECT_EQ(40, outside.right);
    const fp::IntOctagon inside = ShapeSearchTree45Degree::calc_inside_restrained_shape(obstacle, 6, room);
    EXPECT_EQ(40, inside.left);
    EXPECT_EQ(100, inside.right);
    // Outside of the upper border line (line 4): y >= 60.
    const fp::IntOctagon above = ShapeSearchTree45Degree::calc_outside_restrained_shape(obstacle, 4, room);
    EXPECT_EQ(60, above.bottom);
    EXPECT_EQ(100, above.top);
}

TEST(ShapeSearchTree45DegreeTest, AutorouteTreeOfA45DegreeBoardIsThe45DegreeTree)
{
    std::unique_ptr<RoutingBoard> board = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, board);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_autoroute_tree(1);
    EXPECT_NE(nullptr, dynamic_cast<ShapeSearchTree45Degree*>(tree));
}

TEST(ShapeSearchTree45DegreeTest, CompleteShapeMatchesJavaOnIssue026)
{
    std::unique_ptr<RoutingBoard> board = load_board("Issue026-J2_reference.dsn");
    ASSERT_NE(nullptr, board);
    ShapeSearchTree* tree = board->get_search_tree_manager()->get_autoroute_tree(1);

    std::ifstream golden(std::string(FREEROUTING_TEST_DATA_DIR) + "/expected/Issue026-J2_reference.dsn.tree45.txt");
    ASSERT_TRUE(golden.good());
    std::string first_line;
    std::getline(golden, first_line);
    std::istringstream query_stream(first_line.substr(std::string("QUERIES ").size()));
    std::vector<int64_t> queries;
    for (int64_t value; query_stream >> value;)
    {
        queries.push_back(value);
    }
    std::vector<std::string> expected;
    for (std::string line; std::getline(golden, line);)
    {
        expected.push_back(line);
    }

    std::vector<std::string> actual;
    for (int layer = 0; layer <= 1; ++layer)
    {
        actual.push_back("LAYER " + std::to_string(layer));
        for (std::size_t k = 0; k + 3 < queries.size(); k += 4)
        {
            const fp::IntBox contained(queries[k], queries[k + 1], queries[k + 2], queries[k + 3]);
            ShapeSearchTree::CompleteShapeInput input;
            input.contained_shape = &contained;
            input.layer = layer;
            input.net_no = 1;
            std::vector<ShapeSearchTree::CompleteShapePiece> rooms = tree->complete_shape(input);
            std::ostringstream header;
            header << "QUERY " << queries[k] << ',' << queries[k + 1] << ',' << queries[k + 2] << ',' << queries[k + 3]
                   << " rooms=" << rooms.size();
            actual.push_back(header.str());
            for (const ShapeSearchTree::CompleteShapePiece& room : rooms)
            {
                const fp::IntOctagon contained_oct = room.contained_shape->bounding_octagon();
                // Java prints IntOctagon.EMPTY with its sentinel coordinates.
                const std::string contained_text = contained_oct == fp::IntOctagon::EMPTY
                    ? std::string("33554432 33554432 -33554432 -33554432")
                    : std::to_string(contained_oct.left) + ' ' + std::to_string(contained_oct.bottom) + ' '
                        + std::to_string(contained_oct.right) + ' ' + std::to_string(contained_oct.top);
                actual.push_back("  ROOM " + octagon_text(room.shape->bounding_octagon()) + " | " + contained_text);
            }
        }
    }
    if (const char* dump = std::getenv("FREEROUTING_DUMP_TREE45"))
    {
        std::ofstream out(dump);
        for (const std::string& line : actual)
        {
            out << line << "\n";
        }
    }
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_EQ(expected[i], actual[i]) << "line " << i;
    }
}

// T610a: Java divides large areas into tree sections, and ObstacleArea.tileShapeCount() counts these sections. The C++
// counted the undivided shapes, so a copper area had contacts only in its first section (Issue153: 1 of 120). The
// expected files come from a throwaway Java program on the 2.1 jar (all pins and conduction areas after loading).
class AreaContactsTest : public ::testing::TestWithParam<const char*>
{
};

TEST_P(AreaContactsTest, ContactsAndConnectedSetsMatchJava)
{
    const std::string name = GetParam();
    const std::unique_ptr<RoutingBoard> board = load_board(name + ".dsn");
    ASSERT_NE(nullptr, board);
    std::map<int, std::string> lines;
    for (Item* item : board->get_items())
    {
        const auto* area = dynamic_cast<const ConductionArea*>(item);
        if (area == nullptr && dynamic_cast<const Pin*>(item) == nullptr)
        {
            continue;
        }
        const int net = item->net_count() > 0 ? item->get_net_no(0) : 0;
        std::ostringstream out;
        out << (area != nullptr ? "area" : "pin") << " id=" << item->get_id() << " net=" << net
            << " layer=" << item->first_layer() << " contacts=" << item->get_normal_contacts().size()
            << " conn=" << item->get_connected_set(net).size()
            << " unconn=" << (net > 0 ? static_cast<int>(item->get_unconnected_set(net).size()) : -1);
        if (area != nullptr)
        {
            out << " tiles=" << area->tile_shape_count();
        }
        lines[item->get_id()] = out.str();
    }
    std::ifstream expected(std::string(FREEROUTING_TEST_DATA_DIR) + "/expected/area_contacts/" + name + ".txt");
    ASSERT_TRUE(expected.is_open());
    auto actual = lines.begin();
    for (std::string line; std::getline(expected, line); ++actual)
    {
        ASSERT_NE(lines.end(), actual);
        EXPECT_EQ(line, actual->second);
    }
    EXPECT_EQ(lines.end(), actual);
}

INSTANTIATE_TEST_SUITE_P(Boards, AreaContactsTest,
                         ::testing::Values("Issue153-wavefolder", "Issue367-Charger", "Issue163-pic_programmer"));

} // namespace
} // namespace freerouting::board
