#include "ChatServer.h"
#include <gflags/gflags.h>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <string>
#include <chrono>
#include <thread>
#include <spdlog/common.h>
#include <ai_chat_sdk/util/myLog.h>

DEFINE_string(host, "0.0.0.0", "服务器绑定地址");
DEFINE_int32(port, 8080, "服务器端口");
DEFINE_string(log_level, "INFO", "日志级别");
DEFINE_double(temperature, 0.7, "温度参数");
DEFINE_int32(max_tokens, 2048, "最大 tokens");
DEFINE_string(config_file, "./ChatServer.conf", "配置文件路径");
DEFINE_string(ollama_model_name, "", "Ollama 模型名称");
DEFINE_string(ollama_model_desc, "", "Ollama 模型描述");
DEFINE_string(ollama_endpoint, "", "Ollama API 地址");
DEFINE_string(proxy_host, "", "代理主机地址（可选）");
DEFINE_int32(proxy_port, 0, "代理端口（可选）");

const std::string VERSION = "1.0.0";

std::string getEnv(const std::string& key) {
    char* v = std::getenv(key.c_str());
    return v ? std::string(v) : "";
}

bool validateConfig(const ai_chat_server::ServerConfig& cfg) {
    if (cfg.temperature < 0.0 || cfg.temperature > 2.0) {
        ERR("temperature must be in [0.0, 2.0], got {}", cfg.temperature);
        return false;
    }
    if (cfg.maxTokens <= 0) {
        ERR("max_tokens must be positive, got {}", cfg.maxTokens);
        return false;
    }
    if (cfg.deepseekAPIKey.empty() && cfg.chatGPTAPIKey.empty() &&
        cfg.geminiAPIKey.empty()) {
        ERR("at least one API key must be provided");
        return false;
    }
    if (!cfg.ollamaModelName.empty()) {
        if (cfg.ollamaModelDesc.empty() || cfg.ollamaEndpoint.empty()) {
            ERR("Ollama model requires both model_desc and endpoint");
            return false;
        }
    }
    return true;
}

void showAPIInfo() {
    std::cout << "\nChatServer API 接口:\n";
    std::cout << "  POST   /api/session              - 创建新会话\n";
    std::cout << "  GET    /api/sessions             - 获取会话列表\n";
    std::cout << "  GET    /api/models               - 获取可用模型\n";
    std::cout << "  DELETE /api/session/{id}         - 删除会话\n";
    std::cout << "  GET    /api/session/{id}/history - 获取历史消息\n";
    std::cout << "  POST   /api/message              - 发送消息(全量)\n";
    std::cout << "  POST   /api/message/async        - 发送消息(流式)\n\n";
}

int main(int argc, char** argv) {
    try {
        gflags::SetUsageMessage("AIChatServer - AI 聊天服务器");
        gflags::ParseCommandLineFlags(&argc, &argv, true);
        gflags::SetVersionString(VERSION);

        // 加载配置文件
        std::ifstream f(FLAGS_config_file);
        if (f) {
            gflags::SetCommandLineOption("flagfile", FLAGS_config_file.c_str());
        }

        ai_chat_server::ServerConfig cfg;
        cfg.host = FLAGS_host;
        cfg.port = FLAGS_port;
        cfg.logLevel = FLAGS_log_level;
        cfg.temperature = FLAGS_temperature;
        cfg.maxTokens = FLAGS_max_tokens;

        // 从环境变量读取 API Key
        cfg.deepseekAPIKey = getEnv("deepseek_apikey");
        cfg.chatGPTAPIKey = getEnv("chatgpt_apikey");
        cfg.geminiAPIKey = getEnv("gemini_apikey_new");

        cfg.ollamaModelName = FLAGS_ollama_model_name;
        cfg.ollamaModelDesc = FLAGS_ollama_model_desc;
        cfg.ollamaEndpoint = FLAGS_ollama_endpoint;

        // 代理配置
        cfg.proxyHost = FLAGS_proxy_host;
        cfg.proxyPort = FLAGS_proxy_port;

        if (!validateConfig(cfg)) {
            ERR("配置验证失败");
            return 1;
        }

        // 设置日志级别
        auto logLevel = spdlog::level::info;
        if (cfg.logLevel == "TRACE") logLevel = spdlog::level::trace;
        else if (cfg.logLevel == "DEBUG") logLevel = spdlog::level::debug;
        else if (cfg.logLevel == "WARN") logLevel = spdlog::level::warn;
        else if (cfg.logLevel == "ERROR") logLevel = spdlog::level::err;

        bite::Logger::initLogger("ChatServer", "stdout", logLevel);

        INFO("AIChatServer v{} 启动配置:", VERSION);
        INFO("  地址: {}:{}", cfg.host, cfg.port);
        INFO("  温度: {}  最大Token: {}", cfg.temperature, cfg.maxTokens);
        INFO("  DeepSeek: {}", cfg.deepseekAPIKey.empty() ? "未设置" : "已设置");
        INFO("  ChatGPT:  {}", cfg.chatGPTAPIKey.empty() ? "未设置" : "已设置");
        INFO("  Gemini:   {}", cfg.geminiAPIKey.empty() ? "未设置" : "已设置");
        INFO("  Ollama:   {}", cfg.ollamaModelName.empty() ? "未设置" : cfg.ollamaModelName);

        ai_chat_server::ChatServer server(cfg);
        if (server.start()) {
            INFO("ChatServer 启动成功! http://{}:{}", cfg.host, cfg.port);
            while (server.isRunning()) {
                std::this_thread::sleep_for(std::chrono::seconds(100));
            }
        } else {
            ERR("ChatServer 启动失败");
            return 1;
        }

        return 0;

    } catch (const std::exception& e) {
        ERR("异常: {}", e.what());
        return 1;
    }
}
