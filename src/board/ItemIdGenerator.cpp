#include "board/ItemIdGenerator.h"

#include <string>

#include "logger/FRLogger.h"

namespace freerouting::board {

int ItemIdGenerator::new_id()
{
    if (last_generated_id_ >= MAX_ID)
    {
        ++wrap_around_count_;
        logger::FRLogger::instance().warn(
            "IdGenerator: ID counter reached " + std::to_string(MAX_ID) + " and wrapped around to 1 (wrap #"
            + std::to_string(wrap_around_count_) + ")."
            + " IDs that were previously assigned to now-deleted items may be assigned again to newly created items."
            + " Consider restarting the router to regenerate IDs from scratch.");
        last_generated_id_ = 0;
    }
    ++last_generated_id_;
    return last_generated_id_;
}

} // namespace freerouting::board
