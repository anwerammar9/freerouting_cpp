#include "autoroute/ItemSelectionStrategy.h"

namespace freerouting {
namespace autoroute {

std::string to_string(ItemSelectionStrategy strategy)
{
    switch (strategy) {
        case ItemSelectionStrategy::SEQUENTIAL:
            return "SEQUENTIAL";
        case ItemSelectionStrategy::PRIORITIZED:
            return "PRIORITIZED";
        default:
            return "SEQUENTIAL";
    }
}

} // namespace autoroute
} // namespace freerouting
