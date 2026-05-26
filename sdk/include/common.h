#pragma once
#include <string>
#include <ctime>
#include <vector>
#include <memory>

namespace ai_chat_sdk {

// ============================================================
// 消息结构
// ============================================================
struct Message {
    std::string _messageId;       // 消息ID
    std::string _role;            // 角色：user / assistant / system
    std::string _content;         // 消息内容
    std::time_t _timestamp;       // 发送时间戳

    Message(const std::string& role = "", const std::string& content = "")
        : _role(role), _content(content), _timestamp(0) {}
};

// ============================================================
// 模型公共配置（虚基类，支持dynamic_pointer_cast向下转型）
// ============================================================
struct Config {
    std::string _modelName;       // 模型名称
    double _temperature = 0.7;    // 温度参数
    int _maxTokens = 2048;        // 最大生成令牌数

    virtual ~Config() = default;
};

// 云端API模型配置
struct APIConfig : public Config {
    std::string _apiKey;          // API密钥
    std::string _proxyHost;       // 代理主机（空=不使用代理）
    int _proxyPort = 0;           // 代理端口
};

// Ollama本地模型配置（不需要API Key）
struct OllamaConfig : public Config {
    std::string _modelDesc;       // 模型描述
    std::string _endpoint;        // Ollama服务地址，如 http://localhost:11434
};

// ============================================================
// 模型信息
// ============================================================
struct ModelInfo {
    std::string _modelName;
    std::string _modelDesc;
    std::string _provider;
    std::string _endpoint;
    bool _isAvailable = false;

    ModelInfo(const std::string& name = "", const std::string& desc = "",
              const std::string& provider = "", const std::string& endpoint = "")
        : _modelName(name), _modelDesc(desc), _provider(provider), _endpoint(endpoint) {}
};

// ============================================================
// 会话信息
// ============================================================
struct Session {
    std::string _sessionId;
    std::string _modelName;
    std::vector<Message> _messages;
    std::time_t _createdAt;
    std::time_t _updatedAt;

    explicit Session(const std::string& modelName = "") : _modelName(modelName) {}
};

} // namespace ai_chat_sdk
