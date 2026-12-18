#include "autoroute/RoutingFailureLog.h"
#include "board/Item.h"
#include <algorithm>
#include <sstream>

namespace freerouting {
namespace autoroute {

// ItemFailureInfo implementation
RoutingFailureLog::ItemFailureInfo::ItemFailureInfo(const Item* p_item)
    : item(p_item)
    , net_no(item && !item->get_net_nos().empty() ? item->get_net_nos().front() : -1)
    , failure_count(0)
    , last_failure_state(AutorouteAttemptState::UNKNOWN)
    , last_failure_reason("")
    , last_attempt_pass(0)
    , item_class_name_(item ? item->simple_class_name() : "")
{
}

RoutingFailureLog::ItemFailureInfo::ItemFailureInfo(const ItemFailureInfo& p_other, const Item* p_item)
    : item(p_item)
    , net_no(p_other.net_no)
    , failure_count(p_other.get_failure_count())
    , last_failure_state(p_other.last_failure_state)
    , last_failure_reason(p_other.last_failure_reason)
    , last_attempt_pass(p_other.last_attempt_pass)
    , item_class_name_(p_other.item_class_name_)
{
}

void RoutingFailureLog::ItemFailureInfo::record_failure(long pass_no, 
                                                      AutorouteAttemptState state, 
                                                      const std::string& reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    failure_count++;
    last_attempt_pass = pass_no;
    last_failure_state = state;
    last_failure_reason = reason;
}

bool RoutingFailureLog::ItemFailureInfo::should_give_up() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return failure_count >= FAILURE_THRESHOLD;
}

std::string RoutingFailureLog::ItemFailureInfo::to_string() const {
    std::lock_guard<std::mutex> lock(mutex_);
    // Java: item.getClass().getSimpleName() + " (net #" + netNumber + ", " + failureCount + " failures)"
    std::ostringstream oss;
    oss << item_class_name_ << " (net #" << net_no << ", " << failure_count << " failures)";
    return oss.str();
}

// RoutingFailureLog implementation
RoutingFailureLog::RoutingFailureLog() {
}

RoutingFailureLog::RoutingFailureLog(const RoutingFailureLog& p_other,
                                     const std::function<const Item*(int)>& p_item_by_id) {
    std::lock_guard<std::mutex> lock(p_other.mutex_);
    for (const auto& [item_id, info] : p_other.failures_) {
        failures_.emplace(item_id, std::make_shared<ItemFailureInfo>(*info, p_item_by_id(item_id)));
    }
}

void RoutingFailureLog::record_failure(const Item* item, int pass_no, 
                                       AutorouteAttemptState state, 
                                       const std::string& reason) {
    if (!item) {
        return;
    }

    auto failure_info = get_or_create_failure_info(item);
    failure_info->record_failure(pass_no, state, reason);
}

bool RoutingFailureLog::should_skip(const Item* item) const {
    if (!item) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = failures_.find(item->get_id());
    if (it != failures_.end()) {
        return it->second->should_give_up();
    }
    return false;
}

std::vector<std::shared_ptr<RoutingFailureLog::ItemFailureInfo>> 
RoutingFailureLog::get_unroutable_items() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<std::shared_ptr<ItemFailureInfo>> unroutable;
    for (const auto& pair : failures_) {
        if (pair.second->should_give_up()) {
            unroutable.push_back(pair.second);
        }
    }
    
    return unroutable;
}

bool RoutingFailureLog::has_unroutable_items() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    for (const auto& pair : failures_) {
        if (pair.second->should_give_up()) {
            return true;
        }
    }
    
    return false;
}

int RoutingFailureLog::get_failure_count(const Item* item) const {
    if (!item) {
        return 0;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = failures_.find(item->get_id());
    if (it != failures_.end()) {
        return it->second->get_failure_count();
    }
    return 0;
}

void RoutingFailureLog::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    failures_.clear();
}

size_t RoutingFailureLog::get_item_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return failures_.size();
}

std::pair<size_t, size_t> RoutingFailureLog::get_statistics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    size_t total_items = failures_.size();
    size_t unroutable_items = 0;
    
    for (const auto& pair : failures_) {
        if (pair.second->should_give_up()) {
            ++unroutable_items;
        }
    }
    
    return std::make_pair(total_items, unroutable_items);
}

std::shared_ptr<RoutingFailureLog::ItemFailureInfo> 
RoutingFailureLog::get_or_create_failure_info(const Item* item) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = failures_.find(item->get_id());
    if (it == failures_.end()) {
        auto failure_info = std::make_shared<ItemFailureInfo>(item);
        failures_[item->get_id()] = failure_info;
        return failure_info;
    }
    
    return it->second;
}

} // namespace autoroute
} // namespace freerouting
