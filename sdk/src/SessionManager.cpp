#include "../include/SessionManager.h"
#include "../include/util/myLog.h"
#include <iomanip>
#include <sstream>
#include <algorithm>

namespace ai_chat_sdk {

SessionManager::SessionManager(const std::string& dbName)
    : _dataManager(dbName) {
    // 启动时从数据库加载所有会话到内存缓存
    auto sessions = _dataManager.getAllSessions();
    for (auto& session : sessions) {
        _sessions[session->_sessionId] = session;
    }
}

std::string SessionManager::generateSessionId() {
    _sessionCounter.fetch_add(1);
    std::time_t now = std::time(nullptr);

    std::ostringstream os;
    os << "session_" << now << "_"
       << std::setw(8) << std::setfill('0') << _sessionCounter.load();
    return os.str();
}

std::string SessionManager::generateMessageId(size_t messageCounter) {
    ++messageCounter;
    std::time_t now = std::time(nullptr);

    std::ostringstream os;
    os << "msg_" << now << "_"
       << std::setw(8) << std::setfill('0') << messageCounter;
    return os.str();
}

std::string SessionManager::createSession(const std::string& modelName) {
    std::string sessionId = generateSessionId();

    auto session = std::make_shared<Session>(modelName);
    session->_sessionId = sessionId;
    session->_createdAt = std::time(nullptr);
    session->_updatedAt = session->_createdAt;

    {
        std::lock_guard<std::mutex> lock(_mutex);
        _sessions[sessionId] = session;
    }

    _dataManager.insertSession(*session);
    INFO("SessionManager: created session '{}' for model '{}'", sessionId, modelName);
    return sessionId;
}

std::shared_ptr<Session> SessionManager::getSession(const std::string& sessionId) {
    // 优先查内存
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end()) {
            // 同时加载消息
            it->second->_messages = _dataManager.getSessionMessages(sessionId);
            return it->second;
        }
    }

    // 内存 miss，查数据库并回填缓存
    auto session = _dataManager.getSession(sessionId);
    if (session) {
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (_sessions.find(sessionId) == _sessions.end()) {
                _sessions[sessionId] = session;
            }
        }
        return session;
    }

    WARN("SessionManager: session '{}' not found", sessionId);
    return nullptr;
}

bool SessionManager::addMessage(const std::string& sessionId, const Message& message) {
    std::shared_ptr<Session> session;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it == _sessions.end()) {
            ERR("SessionManager::addMessage: session '{}' not found in cache", sessionId);
            return false;
        }
        session = it->second;
    }

    // 构造消息对象
    Message msg(message._role, message._content);
    msg._messageId = generateMessageId(session->_messages.size());
    msg._timestamp = std::time(nullptr);

    {
        std::lock_guard<std::mutex> lock(_mutex);
        session->_messages.push_back(msg);
        session->_updatedAt = msg._timestamp;
    }

    // 持久化
    _dataManager.insertMessage(sessionId, msg);
    return true;
}

std::vector<Message> SessionManager::getHistoryMessages(const std::string& sessionId) const {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end()) {
            return it->second->_messages;
        }
    }
    return _dataManager.getSessionMessages(sessionId);
}

void SessionManager::updateSessionTimestamp(const std::string& sessionId) {
    std::time_t now = std::time(nullptr);
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(sessionId);
        if (it != _sessions.end()) {
            it->second->_updatedAt = now;
        }
    }
    _dataManager.updateSessionTimestamp(sessionId, now);
}

std::vector<std::string> SessionManager::getSessionLists() const {
    // 从数据库获取所有会话（按更新时间降序）
    auto allSessions = _dataManager.getAllSessions();

    std::vector<std::string> ids;
    ids.reserve(allSessions.size());
    for (const auto& s : allSessions) {
        ids.push_back(s->_sessionId);
    }
    return ids;
}

bool SessionManager::deleteSession(const std::string& sessionId) {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _sessions.erase(sessionId);
    }
    bool ret = _dataManager.deleteSession(sessionId);
    if (ret) {
        INFO("SessionManager: deleted session '{}'", sessionId);
    }
    return ret;
}

void SessionManager::clearAllSessions() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _sessions.clear();
    }
    _dataManager.clearAllSessions();
}

size_t SessionManager::getSessionCount() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _sessions.size();
}

} // namespace ai_chat_sdk
