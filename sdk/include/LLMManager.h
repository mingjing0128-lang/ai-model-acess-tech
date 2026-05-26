#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include "LLMProvider.h"
#include "common.h"

namespace ai_chat_sdk {

// 模型管理器 —— 维护 Provider 注册表，路由消息到对应模型
class LLMManager {
public:
    // 注册一个模型提供者
    bool registerProvider(const std::string& modelName, std::unique_ptr<LLMProvider> provider);

    // 初始化指定模型
    bool initModel(const std::string& modelName,
                   const std::map<std::string, std::string>& modelParam);

    // 获取所有可用（已初始化成功）的模型信息
    std::vector<ModelInfo> getAvailableModels() const;

    // 检查指定模型是否已初始化可用
    bool isModelAvailable(const std::string& modelName) const;

    // 给指定模型发送消息（全量返回）
    std::string sendMessage(const std::string& modelName,
                            const std::vector<Message>& messages,
                            const std::map<std::string, std::string>& requestParam);

    // 给指定模型发送消息（流式返回）
    std::string sendMessageStream(const std::string& modelName,
                                  const std::vector<Message>& messages,
                                  const std::map<std::string, std::string>& requestParam,
                                  std::function<void(const std::string&, bool)>& callback);

private:
    // key: 模型名称, value: 模型提供者（独占所有权）
    std::map<std::string, std::unique_ptr<LLMProvider>> _providers;
    // key: 模型名称, value: 模型元信息
    std::map<std::string, ModelInfo> _modelInfos;
};

} // namespace ai_chat_sdk
