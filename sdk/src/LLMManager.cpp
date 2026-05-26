#include "../include/LLMManager.h"
#include "../include/util/myLog.h"
#include "../include/common.h"

namespace ai_chat_sdk {

bool LLMManager::registerProvider(const std::string& modelName,
                                  std::unique_ptr<LLMProvider> provider) {
    if (!provider) {
        ERR("LLMManager::registerProvider: nullptr provider, modelName={}", modelName);
        return false;
    }
    _providers[modelName] = std::move(provider);
    _modelInfos[modelName] = ModelInfo(modelName);
    INFO("LLMManager: registered provider '{}'", modelName);
    return true;
}

bool LLMManager::initModel(const std::string& modelName,
                           const std::map<std::string, std::string>& modelParam) {
    auto it = _providers.find(modelName);
    if (it == _providers.end()) {
        ERR("LLMManager::initModel: provider '{}' not registered", modelName);
        return false;
    }

    bool ok = it->second->initModel(modelParam);
    if (!ok) {
        ERR("LLMManager::initModel: '{}' init failed", modelName);
    } else {
        INFO("LLMManager: '{}' init success", modelName);
        _modelInfos[modelName]._modelDesc = it->second->getModelDesc();
        _modelInfos[modelName]._isAvailable = true;
    }
    return ok;
}

std::vector<ModelInfo> LLMManager::getAvailableModels() const {
    std::vector<ModelInfo> result;
    for (const auto& pair : _modelInfos) {
        if (pair.second._isAvailable) {
            result.push_back(pair.second);
        }
    }
    return result;
}

bool LLMManager::isModelAvailable(const std::string& modelName) const {
    auto it = _modelInfos.find(modelName);
    return (it != _modelInfos.end() && it->second._isAvailable);
}

std::string LLMManager::sendMessage(
    const std::string& modelName,
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam) {

    auto it = _providers.find(modelName);
    if (it == _providers.end()) {
        ERR("LLMManager::sendMessage: provider '{}' not found", modelName);
        return "";
    }
    if (!it->second->isAvailable()) {
        ERR("LLMManager::sendMessage: '{}' not available", modelName);
        return "";
    }
    return it->second->sendMessage(messages, requestParam);
}

std::string LLMManager::sendMessageStream(
    const std::string& modelName,
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam,
    std::function<void(const std::string&, bool)>& callback) {

    auto it = _providers.find(modelName);
    if (it == _providers.end()) {
        ERR("LLMManager::sendMessageStream: provider '{}' not found", modelName);
        return "";
    }
    if (!it->second->isAvailable()) {
        ERR("LLMManager::sendMessageStream: '{}' not available", modelName);
        return "";
    }
    return it->second->sendMessageStream(messages, requestParam, callback);
}

} // namespace ai_chat_sdk
