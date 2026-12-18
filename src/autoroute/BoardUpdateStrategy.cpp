#include "autoroute/BoardUpdateStrategy.h"

namespace freerouting {
namespace autoroute {

std::string to_string(BoardUpdateStrategy strategy)
{
    switch (strategy) {
        case BoardUpdateStrategy::GLOBAL_OPTIMAL:
            return "GLOBAL_OPTIMAL";
        default:
            return "GLOBAL_OPTIMAL";
    }
}

} // namespace autoroute
} // namespace freerouting
