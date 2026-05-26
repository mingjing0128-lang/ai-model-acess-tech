#pragma once
#include <httplib.h>
#include <memory>
#include <atomic>
#include <ai_chat_sdk/ChatSDK.h>

namespace ai_chat_server {

// 服务器配置
struct ServerConfig {
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string logLevel = "INFO";

    double temperature = 0.7;
    int maxTokens = 2048;

    // API Key
    std::string deepseekAPIKey;
    std::string geminiAPIKey;
    std::string chatGPTAPIKey;

    // 可选代理（国内环境科学上网用）
    std::string proxyHost;
    int proxyPort = 0;

    // Ollama
    std::string ollamaModelName;
    std::string ollamaModelDesc;
    std::string ollamaEndpoint;
};

class ChatServer {
public:
    explicit ChatServer(const ServerConfig& config);

    bool start();
    void stop();
    bool isRunning() const;

private:
    // 构造 JSON 响应
    std::string buildResponse(const std::string& message, bool success = false);

    // 路由处理函数
    void handleCreateSession(const httplib::Request& req, httplib::Response& res);
    void handleGetSessionLists(const httplib::Request& req, httplib::Response& res);
    void handleGetModelLists(const httplib::Request& req, httplib::Response& res);
    void handleDeleteSession(const httplib::Request& req, httplib::Response& res);
    void handleGetHistoryMessages(const httplib::Request& req, httplib::Response& res);
    void handleSendMessage(const httplib::Request& req, httplib::Response& res);
    void handleSendMessageStream(const httplib::Request& req, httplib::Response& res);

    void setHttpRoutes();

    ServerConfig _config;
    std::unique_ptr<httplib::Server> _httpServer = nullptr;
    std::shared_ptr<ai_chat_sdk::ChatSDK> _chatSDK = nullptr;
    std::atomic<bool> _running{false};
};

} // namespace ai_chat_server
