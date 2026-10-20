#include "autoroute/DestinationDistance.h"
#include "geometry/planar/Limits.h"
#include <limits>
#include <algorithm>

namespace freerouting::autoroute {

namespace {

using geometry::planar::IntBox;
using geometry::planar::Limits;

/** Java IntBox.EMPTY. */
IntBox java_empty_box()
{
    return IntBox(Limits::CRIT_INT, Limits::CRIT_INT, -Limits::CRIT_INT, -Limits::CRIT_INT);
}

/** Java IntBox.union(IntBox): plain min/max, no special case for an empty box. */
IntBox java_union(const IntBox& p_first, const IntBox& p_second)
{
    return IntBox(std::min(p_first.ll.x, p_second.ll.x), std::min(p_first.ll.y, p_second.ll.y),
                  std::max(p_first.ur.x, p_second.ur.x), std::max(p_first.ur.y, p_second.ur.y));
}

/** The x/y distances of p_box to p_other used by Java DestinationDistance.calculate. */
std::pair<double, double> box_deltas(const IntBox& p_box, const IntBox& p_other)
{
    double delta_x;
    if (p_box.ll.x > p_other.ur.x)
        delta_x = static_cast<double>(p_box.ll.x - p_other.ur.x);
    else if (p_box.ur.x < p_other.ll.x)
        delta_x = static_cast<double>(p_other.ll.x - p_box.ur.x);
    else
        delta_x = 0;

    double delta_y;
    if (p_box.ll.y > p_other.ur.y)
        delta_y = static_cast<double>(p_box.ll.y - p_other.ur.y);
    else if (p_box.ur.y < p_other.ll.y)
        delta_y = static_cast<double>(p_other.ll.y - p_box.ur.y);
    else
        delta_y = 0;
    return {delta_x, delta_y};
}

constexpr double kJavaIntegerMaxValue = static_cast<double>(std::numeric_limits<int>::max());

} // namespace

DestinationDistance::DestinationDistance(const std::vector<ExpansionCostFactor>& p_trace_costs,
                                         const std::vector<bool>& p_layer_active,
                                         double p_min_normal_via_cost,
                                         double p_min_cheap_via_cost)
    : trace_costs_(p_trace_costs),
      layer_active_(p_layer_active),
      min_cheap_via_cost_(p_min_cheap_via_cost),
      min_normal_via_cost_(p_min_normal_via_cost),
      component_side_box_(java_empty_box()),
      solder_side_box_(java_empty_box()),
      inner_side_box_(java_empty_box())
{
    layer_count_ = static_cast<int>(layer_active_.size());
    active_layer_count_ = 0;
    for (int i = 0; i < layer_count_; ++i)
    {
        if (layer_active_[i])
        {
            active_layer_count_++;
        }
    }

    if (layer_count_ > 0 && layer_active_[0])
    {
        if (trace_costs_[0].horizontal < trace_costs_[0].vertical)
        {
            min_component_side_trace_cost_ = trace_costs_[0].horizontal;
            max_component_side_trace_cost_ = trace_costs_[0].vertical;
        }
        else
        {
            min_component_side_trace_cost_ = trace_costs_[0].vertical;
            max_component_side_trace_cost_ = trace_costs_[0].horizontal;
        }
    }

    if (layer_count_ > 0 && layer_active_[layer_count_ - 1])
    {
        const auto& curr_trace_cost = trace_costs_[layer_count_ - 1];
        if (curr_trace_cost.horizontal < curr_trace_cost.vertical)
        {
            min_solder_side_trace_cost_ = curr_trace_cost.horizontal;
            max_solder_side_trace_cost_ = curr_trace_cost.vertical;
        }
        else
        {
            min_solder_side_trace_cost_ = curr_trace_cost.vertical;
            max_solder_side_trace_cost_ = curr_trace_cost.horizontal;
        }
    }

    max_inner_side_trace_cost_ = std::min(max_component_side_trace_cost_, max_solder_side_trace_cost_);
    for (int i = 1; i < layer_count_ - 1; ++i)
    {
        if (!layer_active_[i])
            continue;
        
        double curr_max_cost = std::max(trace_costs_[i].horizontal, trace_costs_[i].vertical);
        max_inner_side_trace_cost_ = std::min(max_inner_side_trace_cost_, curr_max_cost);
    }

    min_component_inner_trace_cost_ = std::min(min_component_side_trace_cost_, max_inner_side_trace_cost_);
    min_solder_inner_trace_cost_ = std::min(min_solder_side_trace_cost_, max_inner_side_trace_cost_);
    min_component_solder_inner_trace_cost_ = std::min(min_component_inner_trace_cost_, min_solder_inner_trace_cost_);
}

void DestinationDistance::join(const geometry::planar::IntBox& p_box, int p_layer)
{
    if (p_layer == 0)
    {
        component_side_box_ = java_union(component_side_box_, p_box);
        component_side_box_is_empty_ = false;
    }
    else if (p_layer == layer_count_ - 1)
    {
        solder_side_box_ = java_union(solder_side_box_, p_box);
        solder_side_box_is_empty_ = false;
    }
    else
    {
        inner_side_box_ = java_union(inner_side_box_, p_box);
        inner_side_box_is_empty_ = false;
    }
    box_is_empty_ = false;
}

double DestinationDistance::calculate(const geometry::planar::FloatPoint& p_point, int p_layer) const
{
    return calculate(p_point.surrounding_box(), p_layer);
}

double DestinationDistance::calculate(const geometry::planar::IntBox& p_box, int p_layer) const
{
    // Port of Java DestinationDistance.calculate(IntBox, int).
    if (box_is_empty_)
        return kJavaIntegerMaxValue;

    const auto [comp_dx, comp_dy] = box_deltas(p_box, component_side_box_);
    const auto [sold_dx, sold_dy] = box_deltas(p_box, solder_side_box_);
    const auto [inner_dx, inner_dy] = box_deltas(p_box, inner_side_box_);

    double comp_max_d, comp_min_d;
    if (comp_dx > comp_dy) { comp_max_d = comp_dx; comp_min_d = comp_dy; }
    else { comp_max_d = comp_dy; comp_min_d = comp_dx; }

    double sold_max_d, sold_min_d;
    if (sold_dx > sold_dy) { sold_max_d = sold_dx; sold_min_d = sold_dy; }
    else { sold_max_d = sold_dy; sold_min_d = sold_dx; }

    double inner_max_d, inner_min_d;
    if (inner_dx > inner_dy) { inner_max_d = inner_dx; inner_min_d = inner_dy; }
    else { inner_max_d = inner_dy; inner_min_d = inner_dx; }

    double result = kJavaIntegerMaxValue;

    if (p_layer == 0)
    {
        // calculate shortest distance to component side box
        if (!component_side_box_is_empty_)
            result = p_box.weighted_distance(component_side_box_, trace_costs_[0].horizontal, trace_costs_[0].vertical);

        if (active_layer_count_ <= 1) return result;

        // calculate two layer distance on component and solder side
        double tmp = min_solder_side_trace_cost_ < min_component_side_trace_cost_ ?
            min_solder_side_trace_cost_ * sold_max_d + min_component_side_trace_cost_ * sold_min_d + min_normal_via_cost_ :
            min_component_side_trace_cost_ * sold_max_d + min_solder_side_trace_cost_ * sold_min_d + min_normal_via_cost_;
        result = std::min(result, tmp);

        // calculate two layer distance on component and solder side with two vias
        tmp = comp_max_d + comp_min_d * min_component_inner_trace_cost_ + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        if (active_layer_count_ == 2) return result;

        // calculate two layer distance on component side and an inner side
        tmp = inner_max_d + inner_min_d * min_component_inner_trace_cost_ + min_normal_via_cost_;
        result = std::min(result, tmp);

        // calculate three layer distance
        tmp = sold_max_d + min_component_solder_inner_trace_cost_ * sold_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        tmp = comp_max_d + comp_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        if (active_layer_count_ == 3) return result;

        tmp = inner_max_d + inner_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        // calculate four layer distance
        tmp = sold_max_d + sold_min_d + 3 * min_normal_via_cost_;
        return std::min(result, tmp);
    }

    if (p_layer == layer_count_ - 1)
    {
        // calculate the shortest distance to solder side box
        if (!solder_side_box_is_empty_)
            result = p_box.weighted_distance(solder_side_box_, trace_costs_[p_layer].horizontal,
                                             trace_costs_[p_layer].vertical);

        // calculate two layer distance
        double tmp = min_component_side_trace_cost_ < min_solder_side_trace_cost_ ?
            min_component_side_trace_cost_ * comp_max_d + min_solder_side_trace_cost_ * comp_min_d + min_normal_via_cost_ :
            min_solder_side_trace_cost_ * comp_max_d + min_component_side_trace_cost_ * comp_min_d + min_normal_via_cost_;
        result = std::min(result, tmp);

        tmp = sold_max_d + sold_min_d * min_solder_inner_trace_cost_ + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        if (active_layer_count_ <= 2) return result;

        tmp = inner_min_d * min_solder_inner_trace_cost_ + inner_max_d + min_normal_via_cost_;
        result = std::min(result, tmp);

        // calculate three layer distance
        tmp = comp_max_d + min_component_solder_inner_trace_cost_ * comp_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        tmp = sold_max_d + sold_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        if (active_layer_count_ == 3) return result;

        tmp = inner_max_d + inner_min_d + 2 * min_normal_via_cost_;
        result = std::min(result, tmp);

        // calculate four layer distance
        tmp = comp_max_d + comp_min_d + 3 * min_normal_via_cost_;
        return std::min(result, tmp);
    }

    // calculate distance to inner layer box
    if (!inner_side_box_is_empty_)
        result = p_box.weighted_distance(inner_side_box_, trace_costs_[p_layer].horizontal,
                                         trace_costs_[p_layer].vertical);

    // calculate two layer distance
    double tmp = inner_max_d + inner_min_d + min_normal_via_cost_;
    result = std::min(result, tmp);

    tmp = comp_max_d + comp_min_d * min_component_inner_trace_cost_ + min_normal_via_cost_;
    result = std::min(result, tmp);

    tmp = sold_max_d + sold_min_d * min_solder_inner_trace_cost_ + min_normal_via_cost_;
    result = std::min(result, tmp);

    // calculate three layer distance
    tmp = comp_max_d + comp_min_d + 2 * min_normal_via_cost_;
    result = std::min(result, tmp);

    tmp = sold_max_d + sold_min_d + 2 * min_normal_via_cost_;
    return std::min(result, tmp);
}

double DestinationDistance::calculate_cheap_distance(const geometry::planar::IntBox& p_box, int p_layer)
{
    double saved = min_normal_via_cost_;
    min_normal_via_cost_ = min_cheap_via_cost_;
    double result = calculate(p_box, p_layer);
    min_normal_via_cost_ = saved;
    return result;
}

} // namespace freerouting::autoroute
