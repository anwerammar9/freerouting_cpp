#include "management/SessionManager.h"

namespace freerouting {
namespace management {

SessionManager& SessionManager::instance()
{
    static SessionManager inst;
    return inst;
}

std::shared_ptr<core::Session> SessionManager::get_session(const std::string& session_id)
{
    std::lock_guard<std::mutex> guard(mutex_);
    auto it = sessions_.find(session_id);
    if (it != sessions_.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<core::Session> SessionManager::get_session(const std::string& session_id, const std::string& user_id)
{
    auto session = get_session(session_id);
    if (!session) {
        return nullptr;
    }
    if (session->get_user_id() != user_id) {
        return nullptr;
    }
    return session;
}

std::shared_ptr<core::Session> SessionManager::create_session(const std::string& user_id, const std::string& host)
{
    auto session = std::make_shared<core::Session>(user_id, host);
    std::lock_guard<std::mutex> guard(mutex_);
    sessions_[session->get_id()] = session;
    // TODO: Increment statistics
    return session;
}

void SessionManager::remove_session(const std::string& session_id)
{
    std::lock_guard<std::mutex> guard(mutex_);
    sessions_.erase(session_id);
}

std::vector<std::shared_ptr<core::Session>> SessionManager::get_sessions(const std::string& p_session_id,
                                                                         const std::string& p_user_id)
{
    std::lock_guard<std::mutex> guard(mutex_);
    std::vector<std::shared_ptr<core::Session>> result;
    if (p_session_id.empty())
    {
        for (const auto& [id, session] : sessions_)
        {
            if (session->get_user_id() == p_user_id)
            {
                result.push_back(session);
            }
        }
    }
    else if (auto it = sessions_.find(p_session_id); it != sessions_.end())
    {
        result.push_back(it->second);
    }
    return result;
}

} // namespace management
} // namespace freerouting