#pragma once
#include <memory>
#include <string>
#include <map>
#include <vector>
#include <functional>
#include <unordered_map>
#include "LLMManager.h"
#include "SessionManager.h"
#include "common.h"

namespace ai_chat_sdk {

// ChatSDK —— 外观（Facade），统一对外接口
class ChatSDK {
public:
    // 初始化所有模型（传入配置列表）
    bool initModels(const std::vector<std::shared_ptr<Config>>& configs);

    // ========== 会话管理 ==========
    std::string createSession(const std::string& modelName);
    std::shared_ptr<Session> getSession(const std::string& sessionId);
    std::vector<std::string> getSessionLists() const;
    bool deleteSession(const std::string& sessionId);

    // ========== 模型查询 ==========
    std::vector<ModelInfo> getAvailableModels() const;

    // ========== 消息发送 ==========
    // 全量返回
    std::string sendMessage(const std::string& sessionId, const std::string& message);
    // 流式返回
    std::string sendMessageStream(const std::string& sessionId,
                                  const std::string& message,
                                  std::function<void(const std::string&, bool)> callback);

private:
    void registerAllProvider(const std::vector<std::shared_ptr<Config>>& configs);
    void initProviders(const std::vector<std::shared_ptr<Config>>& configs);
    bool initAPIModelProviders(const std::string& modelName,
                               const std::shared_ptr<APIConfig>& apiConfig);
    bool initOllamaModelProviders(const std::string& modelName,
                                  const std::shared_ptr<OllamaConfig>& config);

    bool _initialized = false;
    std::unordered_map<std::string, std::shared_ptr<Config>> _modelConfigs;
    LLMManager _llmManager;

public:
    SessionManager _sessionManager; // 公开以便测试/调试
};

} // namespace ai_chat_sdk
