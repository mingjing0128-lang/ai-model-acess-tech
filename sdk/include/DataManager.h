#pragma once
#include <memory>
#include <sqlite3.h>
#include <string>
#include <mutex>
#include <vector>
#include "common.h"

namespace ai_chat_sdk {

// 数据持久层 —— 基于 SQLite3 的会话和消息存取
class DataManager {
public:
    explicit DataManager(const std::string& dbName);
    ~DataManager();

    // ========== Session 相关 ==========
    bool insertSession(const Session& session);
    std::shared_ptr<Session> getSession(const std::string& sessionId) const;
    bool updateSessionTimestamp(const std::string& sessionId, std::time_t timestamp);
    bool deleteSession(const std::string& sessionId);
    std::vector<std::string> getAllSessionIds() const;
    std::vector<std::shared_ptr<Session>> getAllSessions() const;
    bool clearAllSessions();
    size_t getSessionCount() const;

    // ========== Message 相关 ==========
    bool insertMessage(const std::string& sessionId, const Message& message);
    std::vector<Message> getSessionMessages(const std::string& sessionId) const;
    bool deleteSessionMessages(const std::string& sessionId);

private:
    bool initDataBase();
    bool executeSQL(const std::string& sql);

    sqlite3* _db = nullptr;
    std::string _dbName;
    mutable std::mutex _mutex;
};

} // namespace ai_chat_sdk
