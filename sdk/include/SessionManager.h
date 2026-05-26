#pragma once
#include <atomic>
#include <unordered_map>
#include <mutex>
#include <memory>
#include <string>
#include <vector>
#include "DataManager.h"
#include "common.h"

namespace ai_chat_sdk {

// 会话管理器 —— 内存缓存 + SQLite 持久化的双缓存策略
class SessionManager {
public:
    explicit SessionManager(const std::string& dbName = "chatDB.db");

    // 创建新会话，返回 sessionId
    std::string createSession(const std::string& modelName);

    // 获取指定会话
    std::shared_ptr<Session> getSession(const std::string& sessionId);

    // 往会话中添加消息（自动生成 messageId）
    bool addMessage(const std::string& sessionId, const Message& message);

    // 获取会话的历史消息
    std::vector<Message> getHistoryMessages(const std::string& sessionId) const;

    // 更新会话的最后更新时间
    void updateSessionTimestamp(const std::string& sessionId);

    // 获取所有会话 ID 列表（按更新时间降序）
    std::vector<std::string> getSessionLists() const;

    // 删除指定会话
    bool deleteSession(const std::string& sessionId);

    // 清空所有会话
    void clearAllSessions();

    // 获取会话总数
    size_t getSessionCount() const;

private:
    std::string generateSessionId();
    std::string generateMessageId(size_t messageCounter);

    std::unordered_map<std::string, std::shared_ptr<Session>> _sessions;
    mutable std::mutex _mutex;
    std::atomic<int64_t> _sessionCounter{0};
    DataManager _dataManager;
};

} // namespace ai_chat_sdk
