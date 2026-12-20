#pragma once

#include <climits>
#include <cstdint>

#include "datastructures/IdGenerator.h"

namespace freerouting::board {

/**
 * Port of app.freerouting.board.actions.ItemIdGenerator: creates the unique identification numbers
 * of the board items. At MAX_ID the counter wraps around to 1 with a warning (Java 2.1; ids of
 * deleted items may then be reused).
 */
class ItemIdGenerator : public datastructures::IdGenerator
{
public:
    /** Java MAX_ID = Integer.MAX_VALUE / 2. */
    static constexpr int MAX_ID = INT_MAX / 2;

    ItemIdGenerator() = default;

    int new_id() override;

    int max_generated_id() const override { return last_generated_id_; }

    /** Java wrapAroundCount: how often the counter wrapped (serialized with the board). */
    std::int64_t wrap_around_count() const { return wrap_around_count_; }

    /**
     * C++ only: continue from p_last_generated_id. Java copies the generator with the board
     * (Communication is serialized in RoutingBoard.deepCopy); the C++ board copy and tests use this.
     */
    void set_last_generated_id(int p_last_generated_id) { last_generated_id_ = p_last_generated_id; }

private:
    int last_generated_id_ = 0;
    std::int64_t wrap_around_count_ = 0;
};

} // namespace freerouting::board
