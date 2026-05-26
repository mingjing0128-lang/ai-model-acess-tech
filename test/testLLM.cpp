#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <spdlog/common.h>
#include "../sdk/include/DeepSeekProvider.h"
#include "../sdk/include/ChatGPTProvider.h"
#include "../sdk/include/GeminiProvider.h"
#include "../sdk/include/OllamaLLMProvider.h"
#include "../sdk/include/util/myLog.h"
#include "../sdk/include/ChatSDK.h"

// ============================================================
// Provider 单测（需要设置环境变量 API Key，默认被 #if 0 禁用）
// ============================================================
#if 0

TEST(DeepSeekProviderTest, sendMessageStream) {
    auto provider = std::make_shared<ai_chat_sdk::DeepSeekProvider>();
    ASSERT_NE(provider, nullptr);

    std::map<std::string, std::string> modelParam;
    modelParam["api_key"] = std::getenv("deepseek_apikey");
    modelParam["endpoint"] = "https://api.deepseek.com";
    provider->initModel(modelParam);
    ASSERT_TRUE(provider->isAvailable());

    std::vector<ai_chat_sdk::Message> messages;
    messages.push_back({"user", "用一句话介绍你自己"});

    std::map<std::string, std::string> reqParams = {
        {"temperature", "0.7"},
        {"max_tokens", "2048"}
    };

    auto writeChunk = [](const std::string& chunk, bool last) {
        std::cout << "chunk: " << chunk << std::endl;
        if (last) std::cout << "[DONE]" << std::endl;
    };

    std::string full = provider->sendMessageStream(messages, reqParams, writeChunk);
    ASSERT_FALSE(full.empty());
    std::cout << "full response: " << full << std::endl;
}

TEST(ChatGPTProviderTest, sendMessageStream) {
    auto provider = std::make_shared<ai_chat_sdk::ChatGPTProvider>();
    ASSERT_NE(provider, nullptr);

    std::map<std::string, std::string> modelParam;
    modelParam["api_key"] = std::getenv("chatgpt_apikey");
    modelParam["endpoint"] = "https://api.openai.com";
    provider->initModel(modelParam);
    ASSERT_TRUE(provider->isAvailable());

    std::vector<ai_chat_sdk::Message> messages;
    messages.push_back({"user", "用一句话介绍你自己"});

    std::map<std::string, std::string> reqParams = {
        {"temperature", "0.7"},
        {"max_output_tokens", "2048"}
    };

    auto writeChunk = [](const std::string& chunk, bool last) {
        std::cout << "chunk: " << chunk << std::endl;
        if (last) std::cout << "[DONE]" << std::endl;
    };

    std::string full = provider->sendMessageStream(messages, reqParams, writeChunk);
    ASSERT_FALSE(full.empty());
    std::cout << "full response: " << full << std::endl;
}

TEST(GeminiProviderTest, sendMessageStream) {
    auto provider = std::make_shared<ai_chat_sdk::GeminiProvider>();
    ASSERT_NE(provider, nullptr);

    std::map<std::string, std::string> modelParam;
    modelParam["api_key"] = std::getenv("gemini_apikey_new");
    modelParam["endpoint"] = "https://generativelanguage.googleapis.com";
    provider->initModel(modelParam);
    ASSERT_TRUE(provider->isAvailable());

    std::vector<ai_chat_sdk::Message> messages;
    messages.push_back({"user", "用一句话介绍你自己"});

    std::map<std::string, std::string> reqParams = {
        {"temperature", "0.7"},
        {"max_tokens", "2048"}
    };

    auto writeChunk = [](const std::string& chunk, bool last) {
        std::cout << "chunk: " << chunk << std::endl;
        if (last) std::cout << "[DONE]" << std::endl;
    };

    std::string full = provider->sendMessageStream(messages, reqParams, writeChunk);
    ASSERT_FALSE(full.empty());
    std::cout << "full response: " << full << std::endl;
}

TEST(OllamaLLMProviderTest, sendMessageStream) {
    auto provider = std::make_shared<ai_chat_sdk::OllamaLLMProvider>();
    ASSERT_NE(provider, nullptr);

    std::map<std::string, std::string> modelParam;
    modelParam["model_name"] = "deepseek-r1:1.5b";
    modelParam["model_desc"] = "本地轻量模型";
    modelParam["endpoint"] = "http://localhost:11434";
    provider->initModel(modelParam);
    ASSERT_TRUE(provider->isAvailable());

    std::vector<ai_chat_sdk::Message> messages;
    messages.push_back({"user", "用一句话介绍你自己"});

    std::map<std::string, std::string> reqParams = {
        {"temperature", "0.7"},
        {"max_tokens", "2048"}
    };

    auto writeChunk = [](const std::string& chunk, bool last) {
        std::cout << "chunk: " << chunk << std::endl;
        if (last) std::cout << "[DONE]" << std::endl;
    };

    std::string full = provider->sendMessageStream(messages, reqParams, writeChunk);
    ASSERT_FALSE(full.empty());
    std::cout << "full response: " << full << std::endl;
}
#endif

// ============================================================
// ChatSDK 集成测试（需要设置环境变量 API Key）
// ============================================================
TEST(ChatSDKTest, InitAndSession) {
    auto sdk = std::make_shared<ai_chat_sdk::ChatSDK>();
    ASSERT_NE(sdk, nullptr);

    // ── DeepSeek ──
    auto dsConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    dsConfig->_modelName = "deepseek-chat";
    dsConfig->_apiKey = std::getenv("deepseek_apikey") ? std::getenv("deepseek_apikey") : "";

    // ── ChatGPT ──
    auto gptConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    gptConfig->_modelName = "gpt-4o-mini";
    gptConfig->_apiKey = std::getenv("chatgpt_apikey") ? std::getenv("chatgpt_apikey") : "";

    // ── Gemini ──
    auto gmConfig = std::make_shared<ai_chat_sdk::APIConfig>();
    gmConfig->_modelName = "gemini-2.0-flash";
    gmConfig->_apiKey = std::getenv("gemini_apikey_new") ? std::getenv("gemini_apikey_new") : "";

    // ── Ollama ──
    auto olConfig = std::make_shared<ai_chat_sdk::OllamaConfig>();
    olConfig->_modelName = "deepseek-r1:1.5b";
    olConfig->_modelDesc = "本地轻量模型";
    olConfig->_endpoint = "http://localhost:11434";
    olConfig->_temperature = 0.7;
    olConfig->_maxTokens = 2048;

    std::vector<std::shared_ptr<ai_chat_sdk::Config>> configs = {
        dsConfig, gptConfig, gmConfig, olConfig
    };

    sdk->initModels(configs);

    // 创建会话
    auto sessionId = sdk->createSession("deepseek-chat");
    ASSERT_FALSE(sessionId.empty());

    // 获取可用模型
    auto models = sdk->getAvailableModels();
    ASSERT_FALSE(models.empty());

    // 会话列表
    auto sessions = sdk->getSessionLists();
    ASSERT_FALSE(sessions.empty());
}

int main(int argc, char** argv) {
    bite::Logger::initLogger("testLLM", "stdout", spdlog::level::debug);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
