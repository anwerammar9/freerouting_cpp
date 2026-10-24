#include "autoroute/Connection.h"
#include "board/Item.h"
#include "board/Trace.h"
#include "autoroute/ItemAutorouteInfo.h"
#include "geometry/planar/Point.h"
#include "geometry/planar/Vector.h"
#include <cmath>
#include <limits>

namespace freerouting::autoroute {

Connection::Connection(std::shared_ptr<geometry::planar::Point> p_start_point, int p_start_layer,
                       std::shared_ptr<geometry::planar::Point> p_end_point, int p_end_layer,
                       const board::ItemSet& p_item_list)
    : start_point(p_start_point), start_layer(p_start_layer),
      end_point(p_end_point), end_layer(p_end_layer),
      item_list(p_item_list) {
}

Connection* Connection::get(board::Item* p_item) {
    if (!p_item || !p_item->is_routable()) {
        return nullptr;
    }

    auto autoroute_info = p_item->get_autoroute_info();
    Connection* precalculated = autoroute_info->get_precalculated_connection();
    if (precalculated) {
        return precalculated;
    }

    // Port of Java Connection.get(): crawl the contacts until the next fork or non-route item.
    const std::vector<board::Item*> contacts = p_item->get_normal_contacts();
    board::ItemSet connection_items;
    connection_items.insert(p_item);

    std::shared_ptr<geometry::planar::Point> start_point;
    int start_layer = 0;
    std::shared_ptr<geometry::planar::Point> end_point;
    int end_layer = 0;

    auto copy_point = [](const geometry::planar::Point* p_point) {
        return std::shared_ptr<geometry::planar::Point>(
            p_point->translate_by(geometry::planar::IntVector::ZERO));
    };

    for (board::Item* current_item : contacts) {
        const geometry::planar::Point* prev_contact_point = p_item->normal_contact_point(current_item);
        if (prev_contact_point == nullptr) {
            // no unique contact point
            continue;
        }
        int prev_contact_layer = p_item->first_common_layer(current_item);
        bool fork_found = false;
        if (const auto* start_trace = dynamic_cast<const board::Trace*>(p_item)) {
            // Check, that there is only 1 contact at this location.
            // Only for pins and vias items of more than 1 connection are collected.
            const board::ItemSet check_contacts = start_trace->get_normal_contacts(*prev_contact_point, false);
            if (check_contacts.size() != 1) {
                fork_found = true;
            }
        }
        // Search from current_item along the contacts until the next fork or nonroute item.
        for (;;) {
            if (!current_item->is_routable() || fork_found) {
                // connection ends
                if (!start_point) {
                    start_point = copy_point(prev_contact_point);
                    start_layer = prev_contact_layer;
                } else if (!prev_contact_point->equals(start_point.get())) {
                    end_point = copy_point(prev_contact_point);
                    end_layer = prev_contact_layer;
                }
                break;
            }
            connection_items.insert(current_item);
            const std::vector<board::Item*> current_item_contacts = current_item->get_normal_contacts();
            // Filter the contacts at the previous contact point, because we were already there.
            // If then there is not exactly 1 new contact left, there is a stub or a fork.
            const geometry::planar::Point* next_contact_point = nullptr;
            int next_contact_layer = -1;
            board::Item* next_contact = nullptr;
            for (board::Item* tmp_contact : current_item_contacts) {
                const int tmp_contact_layer = current_item->first_common_layer(tmp_contact);
                if (tmp_contact_layer >= 0) {
                    const geometry::planar::Point* tmp_contact_point = current_item->normal_contact_point(tmp_contact);
                    if (tmp_contact_point == nullptr) {
                        // no unique contact point
                        fork_found = true;
                        break;
                    }
                    if (prev_contact_layer != tmp_contact_layer || !prev_contact_point->equals(tmp_contact_point)) {
                        next_contact_point = tmp_contact_point;
                        next_contact_layer = tmp_contact_layer;
                        if (next_contact != nullptr) {
                            // second new contact found
                            fork_found = true;
                            break;
                        }
                        next_contact = tmp_contact;
                    }
                }
            }
            if (next_contact == nullptr) {
                break;
            }
            current_item = next_contact;
            prev_contact_point = next_contact_point;
            prev_contact_layer = next_contact_layer;
        }
    }
    std::shared_ptr<Connection> result(
        new Connection(start_point, start_layer, end_point, end_layer, connection_items));
    for (board::Item* current_item : connection_items) {
        current_item->get_autoroute_info()->set_precalculated_connection(result);
    }
    return result.get();
}

double Connection::trace_length() const {
    double result = 0;
    for (auto* item : item_list) {
        if (item->is_trace()) {
            auto* trace = dynamic_cast<board::Trace*>(item);
            if (trace) {
                result += trace->get_length();
            }
        }
    }
    return result;
}

double Connection::get_detour() const {
    if (!start_point || !end_point) {
        return std::numeric_limits<int>::max();
    }
    const double min_trace_length = start_point->to_float().distance(end_point->to_float());
    return (trace_length() + DETOUR_ADD) / (min_trace_length + DETOUR_ADD)
           + DETOUR_ITEM_COST * (static_cast<double>(item_list.size()) - 1);
}

} // namespace freerouting::autoroute
