#include "../include/DataManager.h"
#include "../include/util/myLog.h"
#include <memory>
#include <mutex>
#include <vector>
#include <cstring>

namespace ai_chat_sdk {

DataManager::DataManager(const std::string& dbName)
    : _dbName(dbName), _db(nullptr) {
    int rc = sqlite3_open(dbName.c_str(), &_db);
    if (rc != SQLITE_OK) {
        ERR("DataManager: open DB failed: {}", sqlite3_errmsg(_db));
        return;
    }
    INFO("DataManager: opened DB '{}'", dbName);

    if (!initDataBase()) {
        sqlite3_close(_db);
        _db = nullptr;
        ERR("DataManager: init database tables failed");
    }
}

DataManager::~DataManager() {
    if (_db) {
        sqlite3_close(_db);
    }
}

bool DataManager::initDataBase() {
    const std::string createSessions = R"(
        CREATE TABLE IF NOT EXISTS sessions (
            session_id TEXT PRIMARY KEY,
            model_name TEXT NOT NULL,
            create_time INTEGER NOT NULL,
            update_time INTEGER NOT NULL
        );
    )";
    if (!executeSQL(createSessions)) return false;

    const std::string createMessages = R"(
        CREATE TABLE IF NOT EXISTS messages (
            message_id TEXT PRIMARY KEY,
            session_id TEXT NOT NULL,
            role TEXT NOT NULL,
            content TEXT NOT NULL,
            timestamp INTEGER NOT NULL,
            FOREIGN KEY (session_id) REFERENCES sessions(session_id) ON DELETE CASCADE
        );
    )";
    if (!executeSQL(createMessages)) return false;

    return true;
}

bool DataManager::executeSQL(const std::string& sql) {
    if (!_db) {
        ERR("DataManager: DB not initialized");
        return false;
    }
    char* errMsg = nullptr;
    int rc = sqlite3_exec(_db, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        ERR("DataManager::executeSQL failed: {}", errMsg);
        sqlite3_free(errMsg);
        return false;
    }
    return true;
}

// ====================== Session 操作 ======================

bool DataManager::insertSession(const Session& session) {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        INSERT INTO sessions (session_id, model_name, create_time, update_time)
        VALUES (?, ?, ?, ?);
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("insertSession prepare: {}", sqlite3_errmsg(_db));
        return false;
    }

    sqlite3_bind_text(stmt, 1, session._sessionId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, session._modelName.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(session._createdAt));
    sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(session._updatedAt));

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        ERR("insertSession step: {}", sqlite3_errmsg(_db));
        return false;
    }
    return true;
}

std::shared_ptr<Session> DataManager::getSession(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(_mutex);

    const std::string sql = R"(
        SELECT model_name, create_time, update_time FROM sessions WHERE session_id = ?;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("getSession prepare: {}", sqlite3_errmsg(_db));
        return nullptr;
    }

    sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    // 【修复】SELECT 查询应检查 SQLITE_ROW（有数据行），而非 SQLITE_DONE
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        // 没有找到该会话，这不是错误
        WARN("getSession: session '{}' not found", sessionId);
        sqlite3_finalize(stmt);
        return nullptr;
    }

    std::string modelName = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    int64_t createTime = sqlite3_column_int64(stmt, 1);
    int64_t updateTime = sqlite3_column_int64(stmt, 2);

    auto session = std::make_shared<Session>(modelName);
    session->_sessionId = sessionId;
    session->_createdAt = static_cast<std::time_t>(createTime);
    session->_updatedAt = static_cast<std::time_t>(updateTime);

    sqlite3_finalize(stmt);

    // 同时获取该会话的消息
    session->_messages = getSessionMessages(sessionId);
    return session;
}

bool DataManager::updateSessionTimestamp(const std::string& sessionId, std::time_t timestamp) {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        UPDATE sessions SET update_time = ? WHERE session_id = ?;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("updateSessionTimestamp prepare: {}", sqlite3_errmsg(_db));
        return false;
    }

    sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(timestamp));
    sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        ERR("updateSessionTimestamp step: {}", sqlite3_errmsg(_db));
        return false;
    }
    return true;
}

bool DataManager::deleteSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        DELETE FROM sessions WHERE session_id = ?;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("deleteSession prepare: {}", sqlite3_errmsg(_db));
        return false;
    }

    sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        ERR("deleteSession step: {}", sqlite3_errmsg(_db));
        return false;
    }
    return true;
}

std::vector<std::string> DataManager::getAllSessionIds() const {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        SELECT session_id FROM sessions ORDER BY update_time DESC;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("getAllSessionIds prepare: {}", sqlite3_errmsg(_db));
        return {};
    }

    std::vector<std::string> ids;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        ids.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)));
    }
    sqlite3_finalize(stmt);
    return ids;
}

std::vector<std::shared_ptr<Session>> DataManager::getAllSessions() const {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        SELECT session_id, model_name, create_time, update_time
        FROM sessions ORDER BY update_time DESC;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("getAllSessions prepare: {}", sqlite3_errmsg(_db));
        return {};
    }

    std::vector<std::shared_ptr<Session>> sessions;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        std::string sid  = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        std::string mname = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        int64_t ct = sqlite3_column_int64(stmt, 2);
        int64_t ut = sqlite3_column_int64(stmt, 3);

        auto s = std::make_shared<Session>(mname);
        s->_sessionId = sid;
        s->_createdAt = static_cast<std::time_t>(ct);
        s->_updatedAt = static_cast<std::time_t>(ut);
        sessions.push_back(s);
    }
    sqlite3_finalize(stmt);
    return sessions;
}

bool DataManager::clearAllSessions() {
    std::lock_guard<std::mutex> lock(_mutex);
    return executeSQL("DELETE FROM sessions;");
}

size_t DataManager::getSessionCount() const {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = "SELECT COUNT(*) FROM sessions;";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("getSessionCount prepare: {}", sqlite3_errmsg(_db));
        return 0;
    }

    size_t count = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = static_cast<size_t>(sqlite3_column_int64(stmt, 0));
    }
    sqlite3_finalize(stmt);
    return count;
}

// ====================== Message 操作 ======================

bool DataManager::insertMessage(const std::string& sessionId, const Message& message) {
    std::lock_guard<std::mutex> lock(_mutex);

    const std::string sql = R"(
        INSERT INTO messages (message_id, session_id, role, content, timestamp)
        VALUES (?, ?, ?, ?, ?);
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("insertMessage prepare: {}", sqlite3_errmsg(_db));
        return false;
    }

    sqlite3_bind_text(stmt, 1, message._messageId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, message._role.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, message._content.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(message._timestamp));

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        ERR("insertMessage step: {}", sqlite3_errmsg(_db));
        return false;
    }

    // 同时更新 session 的 update_time
    return updateSessionTimestamp(sessionId, message._timestamp);
}

std::vector<Message> DataManager::getSessionMessages(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(_mutex);

    const std::string sql = R"(
        SELECT message_id, role, content, timestamp
        FROM messages WHERE session_id = ?;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("getSessionMessages prepare: {}", sqlite3_errmsg(_db));
        return {};
    }

    sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    std::vector<Message> messages;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        Message msg;
        msg._messageId = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        msg._role       = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        msg._content    = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        msg._timestamp  = static_cast<std::time_t>(sqlite3_column_int64(stmt, 3));
        messages.push_back(msg);
    }
    sqlite3_finalize(stmt);
    return messages;
}

bool DataManager::deleteSessionMessages(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(_mutex);
    const std::string sql = R"(
        DELETE FROM messages WHERE session_id = ?;
    )";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(_db, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        ERR("deleteSessionMessages prepare: {}", sqlite3_errmsg(_db));
        return false;
    }

    sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        ERR("deleteSessionMessages step: {}", sqlite3_errmsg(_db));
        return false;
    }
    return true;
}

} // namespace ai_chat_sdk
