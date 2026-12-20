#include "core/Session.h"
#include "core/RoutingJob.h"
#include "core/RandomUuid.h"

#include <sstream>
#include <iomanip>

namespace freerouting {
namespace core {

Session::Session(const std::string& user_id, const std::string& host)
    : user_id_(user_id), host_(host)
{
    // Java Session: id = UUID.randomUUID()
    id_ = random_uuid();
}

void Session::add_job(std::shared_ptr<RoutingJob> job)
{
    jobs_.push_back(job);
}

} // namespace core
} // namespace freerouting