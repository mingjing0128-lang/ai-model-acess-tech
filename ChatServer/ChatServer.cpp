#include "ChatServer.h"
#include <ai_chat_sdk/util/myLog.h>
#include <httplib.h>
#include <jsoncpp/json/reader.h>
#include <jsoncpp/json/value.h>
#include <jsoncpp/json/writer.h>
#include <thread>

namespace ai_chat_server {

ChatServer::ChatServer(const ServerConfig& config) : _config(config) {
    // 初始化 ChatSDK
    _chatSDK = std::make_shared<ai_chat_sdk::ChatSDK>();

    // ── DeepSeek ──
    auto dsConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    dsConfig->_modelName = "deepseek-chat";
    dsConfig->_apiKey = config.deepseekAPIKey;
    dsConfig->_temperature = config.temperature;
    dsConfig->_maxTokens = config.maxTokens;
    if (!config.proxyHost.empty()) {
        dsConfig->_proxyHost = config.proxyHost;
        dsConfig->_proxyPort = config.proxyPort;
    }

    // ── GPT-4o-mini ──
    auto gptConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    gptConfig->_modelName = "gpt-4o-mini";
    gptConfig->_apiKey = config.chatGPTAPIKey;
    gptConfig->_temperature = config.temperature;
    gptConfig->_maxTokens = config.maxTokens;
    if (!config.proxyHost.empty()) {
        gptConfig->_proxyHost = config.proxyHost;
        gptConfig->_proxyPort = config.proxyPort;
    }

    // ── Gemini ──
    auto gmConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    gmConfig->_modelName = "gemini-2.0-flash";
    gmConfig->_apiKey = config.geminiAPIKey;
    gmConfig->_temperature = config.temperature;
    gmConfig->_maxTokens = config.maxTokens;
    if (!config.proxyHost.empty()) {
        gmConfig->_proxyHost = config.proxyHost;
        gmConfig->_proxyPort = config.proxyPort;
    }

    // ── Ollama ──
    auto olConfig = std::make_shared<ai_chat_sdk::OllamaConfig>();
    olConfig->_modelName = config.ollamaModelName;
    olConfig->_modelDesc = config.ollamaModelDesc;
    olConfig->_endpoint = config.ollamaEndpoint;
    olConfig->_temperature = config.temperature;
    olConfig->_maxTokens = config.maxTokens;

    std::vector<std::shared_ptr<ai_chat_sdk::Config>> modelCfgs = {
        dsConfig, gptConfig, gmConfig, olConfig
    };

    if (!_chatSDK->initModels(modelCfgs)) {
        ERR("ChatServer: ChatSDK init failed!");
    } else {
        INFO("ChatServer: ChatSDK init success");
    }

    // 创建 HTTP 服务器
    _httpServer = std::make_unique<httplib::Server>();
}

bool ChatServer::start() {
    if (_running.load()) {
        WARN("ChatServer: already running");
        return false;
    }

    setHttpRoutes();

    // 挂载前端静态文件
    _httpServer->set_mount_point("/", "./www");

    // 在独立线程中启动
    std::thread t([this]() {
        INFO("ChatServer: listening on {}:{}", _config.host, _config.port);
        _httpServer->listen(_config.host, _config.port);
    });
    t.detach();

    _running.store(true);
    INFO("ChatServer: started successfully");
    return true;
}

void ChatServer::stop() {
    if (!_running.load()) return;
    if (_httpServer) _httpServer->stop();
    _running.store(false);
    INFO("ChatServer: stopped");
}

bool ChatServer::isRunning() const {
    return _running.load();
}

// ====================== 工具 ======================

std::string ChatServer::buildResponse(const std::string& message, bool success) {
    Json::Value json;
    json["success"] = success;
    json["message"] = message;
    Json::StreamWriterBuilder w;
    return Json::writeString(w, json);
}

// ====================== 路由处理器 ======================

void ChatServer::handleCreateSession(const httplib::Request& req, httplib::Response& res) {
    Json::Value reqJson;
    Json::Reader reader;
    if (!reader.parse(req.body, reqJson)) {
        res.status = 400;
        res.set_content(buildResponse("invalid JSON"), "application/json");
        return;
    }

    std::string modelName = reqJson.get("model", "deepseek-chat").asString();
    std::string sessionId = _chatSDK->createSession(modelName);

    if (sessionId.empty()) {
        res.status = 500;
        res.set_content(buildResponse("create session failed"), "application/json");
        return;
    }

    Json::Value data;
    data["session_id"] = sessionId;
    data["model"] = modelName;

    Json::Value rspJson;
    rspJson["success"] = true;
    rspJson["message"] = "create session success";
    rspJson["data"] = data;

    Json::StreamWriterBuilder w;
    res.status = 200;
    res.set_content(Json::writeString(w, rspJson), "application/json");
}

void ChatServer::handleGetSessionLists(const httplib::Request& /*req*/, httplib::Response& res) {
    auto ids = _chatSDK->getSessionLists();

    Json::Value arr(Json::arrayValue);
    for (const auto& id : ids) {
        auto session = _chatSDK->getSession(id);
        if (!session) continue;

        Json::Value obj;
        obj["id"] = session->_sessionId;
        obj["model"] = session->_modelName;
        obj["created_at"] = static_cast<int64_t>(session->_createdAt);
        obj["updated_at"] = static_cast<int64_t>(session->_updatedAt);
        obj["message_count"] = static_cast<int>(session->_messages.size());
        if (!session->_messages.empty()) {
            obj["first_user_message"] = session->_messages.front()._content;
        }
        arr.append(obj);
    }

    Json::Value rspJson;
    rspJson["success"] = true;
    rspJson["message"] = "get session lists success";
    rspJson["data"] = arr;

    Json::StreamWriterBuilder w;
    res.status = 200;
    res.set_content(Json::writeString(w, rspJson), "application/json");
}

void ChatServer::handleGetModelLists(const httplib::Request& /*req*/, httplib::Response& res) {
    auto models = _chatSDK->getAvailableModels();

    Json::Value arr(Json::arrayValue);
    for (const auto& m : models) {
        Json::Value obj;
        obj["name"] = m._modelName;
        obj["desc"] = m._modelDesc;
        arr.append(obj);
    }

    Json::Value rspJson;
    rspJson["success"] = true;
    rspJson["message"] = "get model lists success";
    rspJson["data"] = arr;

    Json::StreamWriterBuilder w;
    res.status = 200;
    res.set_content(Json::writeString(w, rspJson), "application/json");
}

void ChatServer::handleDeleteSession(const httplib::Request& req, httplib::Response& res) {
    std::string sessionId = req.matches[1];

    if (_chatSDK->deleteSession(sessionId)) {
        res.status = 200;
        res.set_content(buildResponse("delete session success", true), "application/json");
    } else {
        res.status = 404;
        res.set_content(buildResponse("session not found"), "application/json");
    }
}

void ChatServer::handleGetHistoryMessages(const httplib::Request& req, httplib::Response& res) {
    std::string sessionId = req.matches[1];

    auto session = _chatSDK->getSession(sessionId);
    if (!session) {
        res.status = 404;
        res.set_content(buildResponse("session not found"), "application/json");
        return;
    }

    Json::Value arr(Json::arrayValue);
    for (const auto& msg : session->_messages) {
        Json::Value obj;
        obj["id"] = msg._messageId;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        obj["timestamp"] = static_cast<int64_t>(msg._timestamp);
        arr.append(obj);
    }

    Json::Value rspJson;
    rspJson["success"] = true;
    rspJson["message"] = "get history messages success";
    rspJson["data"] = arr;

    Json::StreamWriterBuilder w;
    res.status = 200;
    res.set_content(Json::writeString(w, rspJson), "application/json");
}

void ChatServer::handleSendMessage(const httplib::Request& req, httplib::Response& res) {
    Json::Value reqJson;
    Json::Reader reader;
    if (!reader.parse(req.body, reqJson)) {
        res.status = 400;
        res.set_content(buildResponse("invalid JSON"), "application/json");
        return;
    }

    std::string sessionId = reqJson["session_id"].asString();
    std::string message = reqJson["message"].asString();

    if (sessionId.empty() || message.empty()) {
        res.status = 400;
        res.set_content(buildResponse("session_id or message is empty"), "application/json");
        return;
    }

    std::string reply = _chatSDK->sendMessage(sessionId, message);
    if (reply.empty()) {
        res.status = 500;
        res.set_content(buildResponse("AI response failed"), "application/json");
        return;
    }

    Json::Value data;
    data["session_id"] = sessionId;
    data["response"] = reply;

    Json::Value rspJson;
    rspJson["success"] = true;
    rspJson["message"] = "send message success";
    rspJson["data"] = data;

    Json::StreamWriterBuilder w;
    res.status = 200;
    res.set_content(Json::writeString(w, rspJson), "application/json");
}

void ChatServer::handleSendMessageStream(const httplib::Request& req, httplib::Response& res) {
    Json::Value reqJson;
    Json::Reader reader;
    if (!reader.parse(req.body, reqJson)) {
        res.status = 400;
        res.set_content(buildResponse("invalid JSON"), "application/json");
        return;
    }

    std::string sessionId = reqJson["session_id"].asString();
    std::string message = reqJson["message"].asString();

    if (sessionId.empty() || message.empty()) {
        res.status = 400;
        res.set_content(buildResponse("session_id or message is empty"), "application/json");
        return;
    }

    // 设置 SSE 响应头
    res.status = 200;
    res.set_header("Cache-Control", "no-cache");
    res.set_header("Connection", "keep-alive");
    res.set_header("Access-Control-Allow-Origin", "*");
    res.set_header("Access-Control-Allow-Headers", "*");

    // 使用 chunked content provider 实现流式 SSE
    res.set_chunked_content_provider("text/event-stream",
        [this, sessionId, message](size_t /*offset*/, httplib::DataSink& sink) -> bool {
            auto writeChunk = [&](const std::string& chunk, bool last) -> bool {
                // 将文本转义为 JSON 字符串（防止特殊字符破坏 SSE 格式）
                std::string sseData = "data: " +
                    Json::valueToQuotedString(chunk.c_str()) + "\n\n";
                sink.write(sseData.c_str(), sseData.size());

                if (last) {
                    std::string doneData = "data: [DONE]\n\n";
                    sink.write(doneData.c_str(), doneData.size());
                    sink.done();
                    return false; // 不再推送
                }
                return true;
            };

            // 先发一个空帧，防止客户端因长时间无数据而超时
            writeChunk("", false);

            // 调用 SDK 流式接口
            _chatSDK->sendMessageStream(sessionId, message, writeChunk);
            return false;
        });
}

// ====================== 路由注册 ======================

void ChatServer::setHttpRoutes() {
    _httpServer->Post("/api/session",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleCreateSession(req, res);
        });

    _httpServer->Get("/api/sessions",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleGetSessionLists(req, res);
        });

    _httpServer->Get("/api/models",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleGetModelLists(req, res);
        });

    _httpServer->Delete(R"(/api/session/(.*))",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleDeleteSession(req, res);
        });

    _httpServer->Get(R"(/api/session/(.*)/history)",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleGetHistoryMessages(req, res);
        });

    _httpServer->Post("/api/message",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleSendMessage(req, res);
        });

    _httpServer->Post("/api/message/async",
        [this](const httplib::Request& req, httplib::Response& res) {
            handleSendMessageStream(req, res);
        });
}

} // namespace ai_chat_server
