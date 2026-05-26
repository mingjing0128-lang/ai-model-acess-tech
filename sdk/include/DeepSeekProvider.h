#pragma once
#include "LLMProvider.h"

namespace ai_chat_sdk {

class DeepSeekProvider : public LLMProvider {
public:
    bool initModel(const std::map<std::string, std::string>& modelConfig) override;
    bool isAvailable() const override;
    std::string getModelName() const override;
    std::string getModelDesc() const override;
    std::string sendMessage(const std::vector<Message>& messages,
                            const std::map<std::string, std::string>& requestParam) override;
    std::string sendMessageStream(const std::vector<Message>& messages,
                                  const std::map<std::string, std::string>& requestParam,
                                  std::function<void(const std::string&, bool)> callback) override;
};

} // namespace ai_chat_sdk
