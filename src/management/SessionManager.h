#pragma once

#include <mutex>
#include <vector>

#include <string>
#include <string_view>
#include <unordered_map>
#include <memory>

#include "core/Session.h"

namespace freerouting {
namespace management {

class SessionManager
{
public:
    static SessionManager& instance();
    
    std::shared_ptr<core::Session> get_session(const std::string& session_id);
    std::shared_ptr<core::Session> get_session(const std::string& session_id, const std::string& user_id);
    std::shared_ptr<core::Session> create_session(const std::string& user_id, const std::string& host);
    void remove_session(const std::string& session_id);
    /**
     * Java getSessions(sessionId, userId): every session of p_user_id when p_session_id is empty (Java null),
     * else the one session with that id (Java returns {null} for an unknown id; C++ an empty list).
     */
    std::vector<std::shared_ptr<core::Session>> get_sessions(const std::string& p_session_id,
                                                             const std::string& p_user_id);
    
private:
    SessionManager() = default;
    
    std::unordered_map<std::string, std::shared_ptr<core::Session>> sessions_;
    // Java ConcurrentHashMap: the routing job scheduler reads the sessions from its own thread.
    mutable std::mutex mutex_;
};

} // namespace management
} // namespace freerouting