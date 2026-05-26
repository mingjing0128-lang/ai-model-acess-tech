#pragma once
#include <functional>
#include <string>
#include <map>
#include <vector>
#include "common.h"

namespace ai_chat_sdk {

// 所有LLM提供商的抽象基类（策略模式）
class LLMProvider {
public:
    virtual ~LLMProvider() = default;

    // 使用配置参数初始化模型
    virtual bool initModel(const std::map<std::string, std::string>& modelConfig) = 0;

    // 检查模型是否已初始化可用
    virtual bool isAvailable() const = 0;

    // 获取模型名称（如 "deepseek-chat"）
    virtual std::string getModelName() const = 0;

    // 获取模型描述
    virtual std::string getModelDesc() const = 0;

    // 发送消息，全量返回
    virtual std::string sendMessage(
        const std::vector<Message>& messages,
        const std::map<std::string, std::string>& requestParam) = 0;

    // 发送消息，流式增量返回
    // callback(content, isLast) —— content为增量文本，isLast标记是否最后一块
    virtual std::string sendMessageStream(
        const std::vector<Message>& messages,
        const std::map<std::string, std::string>& requestParam,
        std::function<void(const std::string&, bool)> callback) = 0;

protected:
    bool _isAvailable = false;
    std::string _apiKey;
    std::string _endpoint;   // API base URL
};

} // namespace ai_chat_sdk
