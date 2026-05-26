#include "../include/ChatSDK.h"
#include "../include/DeepSeekProvider.h"
#include "../include/ChatGPTProvider.h"
#include "../include/GeminiProvider.h"
#include "../include/OllamaLLMProvider.h"
#include "../include/util/myLog.h"
#include <memory>
#include <unordered_set>

namespace ai_chat_sdk {

bool ChatSDK::initModels(const std::vector<std::shared_ptr<Config>>& configs) {
    registerAllProvider(configs);
    initProviders(configs);
    _initialized = true;
    return true;
}

void ChatSDK::registerAllProvider(const std::vector<std::shared_ptr<Config>>& configs) {
    // ── DeepSeek ──
    if (!_llmManager.isModelAvailable("deepseek-chat")) {
        _llmManager.registerProvider("deepseek-chat",
                                     std::make_unique<DeepSeekProvider>());
    }

    // ── GPT-4o-mini ──
    if (!_llmManager.isModelAvailable("gpt-4o-mini")) {
        _llmManager.registerProvider("gpt-4o-mini",
                                     std::make_unique<ChatGPTProvider>());
    }

    // ── Gemini-2.0-flash ──
    if (!_llmManager.isModelAvailable("gemini-2.0-flash")) {
        _llmManager.registerProvider("gemini-2.0-flash",
                                     std::make_unique<GeminiProvider>());
    }

    // ── Ollama 本地模型（从 configs 动态发现）──
    std::unordered_set<std::string> registered;
    for (const auto& cfg : configs) {
        auto ollamaCfg = std::dynamic_pointer_cast<OllamaConfig>(cfg);
        if (!ollamaCfg) continue;

        const auto& name = ollamaCfg->_modelName;
        if (registered.find(name) != registered.end()) continue;
        registered.insert(name);

        if (!_llmManager.isModelAvailable(name)) {
            _llmManager.registerProvider(name, std::make_unique<OllamaLLMProvider>());
            INFO("ChatSDK: registered Ollama model '{}'", name);
        }
    }
}

void ChatSDK::initProviders(const std::vector<std::shared_ptr<Config>>& configs) {
    for (const auto& cfg : configs) {
        if (auto apiCfg = std::dynamic_pointer_cast<APIConfig>(cfg)) {
            if (apiCfg->_modelName == "deepseek-chat" ||
                apiCfg->_modelName == "gpt-4o-mini" ||
                apiCfg->_modelName == "gemini-2.0-flash") {
                initAPIModelProviders(apiCfg->_modelName, apiCfg);
            } else {
                ERR("ChatSDK: unsupported API model '{}'", apiCfg->_modelName);
            }
        } else if (auto ollamaCfg = std::dynamic_pointer_cast<OllamaConfig>(cfg)) {
            initOllamaModelProviders(ollamaCfg->_modelName, ollamaCfg);
        } else {
            ERR("ChatSDK: unknown config type for '{}'", cfg->_modelName);
        }
    }
}

bool ChatSDK::initAPIModelProviders(const std::string& modelName,
                                    const std::shared_ptr<APIConfig>& apiConfig) {
    if (modelName.empty()) {
        ERR("ChatSDK::initAPIModelProviders: empty model name");
        return false;
    }
    if (!apiConfig || apiConfig->_apiKey.empty()) {
        ERR("ChatSDK::initAPIModelProviders: API key empty for '{}'", modelName);
        return false;
    }
    if (_llmManager.isModelAvailable(modelName)) {
        INFO("ChatSDK: model '{}' already available", modelName);
        return true;
    }

    std::map<std::string, std::string> params;
    params["api_key"] = apiConfig->_apiKey;
    // 可选代理配置
    if (!apiConfig->_proxyHost.empty()) {
        params["proxy_host"] = apiConfig->_proxyHost;
        params["proxy_port"] = std::to_string(apiConfig->_proxyPort);
    }

    if (!_llmManager.initModel(modelName, params)) {
        ERR("ChatSDK: init model '{}' failed", modelName);
        return false;
    }

    _modelConfigs[modelName] = apiConfig;
    INFO("ChatSDK: model '{}' init success", modelName);
    return true;
}

bool ChatSDK::initOllamaModelProviders(const std::string& modelName,
                                       const std::shared_ptr<OllamaConfig>& ollamaConfig) {
    if (modelName.empty()) {
        ERR("ChatSDK::initOllamaModelProviders: empty model name");
        return false;
    }
    if (!ollamaConfig || ollamaConfig->_endpoint.empty()) {
        ERR("ChatSDK::initOllamaModelProviders: endpoint empty for '{}'", modelName);
        return false;
    }
    if (_llmManager.isModelAvailable(modelName)) {
        return true;
    }

    std::map<std::string, std::string> params;
    params["model_name"] = modelName;
    params["model_desc"] = ollamaConfig->_modelDesc;
    params["endpoint"]   = ollamaConfig->_endpoint;

    if (!_llmManager.initModel(modelName, params)) {
        ERR("ChatSDK: init Ollama model '{}' failed", modelName);
        return false;
    }

    _modelConfigs[modelName] = ollamaConfig;
    INFO("ChatSDK: Ollama model '{}' init success", modelName);
    return true;
}

// ====================== 会话管理 ======================

std::string ChatSDK::createSession(const std::string& modelName) {
    if (!_initialized) {
        ERR("ChatSDK::createSession: SDK not initialized");
        return "";
    }
    return _sessionManager.createSession(modelName);
}

std::shared_ptr<Session> ChatSDK::getSession(const std::string& sessionId) {
    if (!_initialized) {
        ERR("ChatSDK::getSession: SDK not initialized");
        return nullptr;
    }
    return _sessionManager.getSession(sessionId);
}

std::vector<std::string> ChatSDK::getSessionLists() const {
    if (!_initialized) {
        ERR("ChatSDK::getSessionLists: SDK not initialized");
        return {};
    }
    return _sessionManager.getSessionLists();
}

bool ChatSDK::deleteSession(const std::string& sessionId) {
    if (!_initialized) {
        ERR("ChatSDK::deleteSession: SDK not initialized");
        return false;
    }
    return _sessionManager.deleteSession(sessionId);
}

std::vector<ModelInfo> ChatSDK::getAvailableModels() const {
    return _llmManager.getAvailableModels();
}

// ====================== 消息发送 ======================

std::string ChatSDK::sendMessage(const std::string& sessionId,
                                 const std::string& message) {
    if (!_initialized) {
        ERR("ChatSDK::sendMessage: SDK not initialized");
        return "";
    }

    auto session = _sessionManager.getSession(sessionId);
    if (!session) {
        ERR("ChatSDK::sendMessage: session '{}' not found", sessionId);
        return "";
    }

    // 1. 记录用户消息
    Message userMsg("user", message);
    _sessionManager.addMessage(sessionId, userMsg);

    // 2. 获取历史消息（包含刚添加的用户消息）
    auto history = _sessionManager.getHistoryMessages(sessionId);

    // 3. 获取模型配置参数
    auto cfgIt = _modelConfigs.find(session->_modelName);
    if (cfgIt == _modelConfigs.end()) {
        ERR("ChatSDK::sendMessage: model '{}' not configured", session->_modelName);
        return "";
    }

    std::map<std::string, std::string> reqParams;
    reqParams["temperature"] = std::to_string(cfgIt->second->_temperature);
    reqParams["max_tokens"]  = std::to_string(cfgIt->second->_maxTokens);

    // 4. 调用 LLM
    auto response = _llmManager.sendMessage(session->_modelName, history, reqParams);
    if (response.empty()) {
        ERR("ChatSDK::sendMessage: LLM returned empty response");
        return "";
    }

    // 5. 记录助手消息
    Message asstMsg("assistant", response);
    _sessionManager.addMessage(sessionId, asstMsg);
    _sessionManager.updateSessionTimestamp(sessionId);

    return response;
}

std::string ChatSDK::sendMessageStream(
    const std::string& sessionId,
    const std::string& message,
    std::function<void(const std::string&, bool)> callback) {

    if (!_initialized) {
        ERR("ChatSDK::sendMessageStream: SDK not initialized");
        return "";
    }

    auto session = _sessionManager.getSession(sessionId);
    if (!session) {
        ERR("ChatSDK::sendMessageStream: session '{}' not found", sessionId);
        return "";
    }

    // 1. 记录用户消息
    Message userMsg("user", message);
    _sessionManager.addMessage(sessionId, userMsg);

    // 2. 获取历史消息
    auto history = _sessionManager.getHistoryMessages(sessionId);

    // 3. 获取模型配置参数
    auto cfgIt = _modelConfigs.find(session->_modelName);
    if (cfgIt == _modelConfigs.end()) {
        ERR("ChatSDK::sendMessageStream: model '{}' not configured", session->_modelName);
        return "";
    }

    std::map<std::string, std::string> reqParams;
    reqParams["temperature"] = std::to_string(cfgIt->second->_temperature);
    reqParams["max_tokens"]  = std::to_string(cfgIt->second->_maxTokens);

    // 4. 调用 LLM 流式接口
    auto fullResponse = _llmManager.sendMessageStream(
        session->_modelName, history, reqParams, callback);

    if (fullResponse.empty()) {
        ERR("ChatSDK::sendMessageStream: LLM returned empty response");
        return "";
    }

    // 5. 记录完整的助手消息
    Message asstMsg("assistant", fullResponse);
    _sessionManager.addMessage(sessionId, asstMsg);
    _sessionManager.updateSessionTimestamp(sessionId);

    return fullResponse;
}

} // namespace ai_chat_sdk
