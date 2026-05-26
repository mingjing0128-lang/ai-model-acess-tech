#include "../include/DeepSeekProvider.h"
#include "../include/util/myLog.h"
#include <cstdint>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/reader.h>
#include <httplib.h>
#include <sstream>

namespace ai_chat_sdk {

bool DeepSeekProvider::initModel(const std::map<std::string, std::string>& modelConfig) {
    // 获取 API Key
    auto it = modelConfig.find("api_key");
    if (it == modelConfig.end()) {
        ERR("DeepSeekProvider::initModel: api_key not found");
        return false;
    }
    _apiKey = it->second;

    // 获取 endpoint（可选，有默认值）
    it = modelConfig.find("endpoint");
    _endpoint = (it == modelConfig.end()) ? "https://api.deepseek.com" : it->second;

    _isAvailable = true;
    INFO("DeepSeekProvider initModel success, endpoint: {}", _endpoint);
    return true;
}

bool DeepSeekProvider::isAvailable() const {
    return _isAvailable;
}

std::string DeepSeekProvider::getModelName() const {
    return "deepseek-chat";
}

std::string DeepSeekProvider::getModelDesc() const {
    return "DeepSeek 推出的高性价比通用对话助手，中文优化，适合日常问答与创作";
}

// ── 全量返回 ────────────────────────────────────────────────
std::string DeepSeekProvider::sendMessage(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam) {

    if (!isAvailable()) {
        ERR("DeepSeekProvider::sendMessage: model not available");
        return "";
    }

    // 解析参数
    double temperature = 0.7;
    int maxTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stod(it->second);
    it = requestParam.find("max_tokens");
    if (it != requestParam.end()) maxTokens = std::stoi(it->second);

    // 构造消息数组
    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    // 构造请求体
    Json::Value body;
    body["model"] = getModelName();
    body["messages"] = msgArray;
    body["temperature"] = temperature;
    body["max_tokens"] = maxTokens;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    // HTTP 客户端
    httplib::Client client(_endpoint.c_str());
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(60, 0);

    httplib::Headers headers = {
        {"Authorization", "Bearer " + _apiKey},
        {"Content-Type", "application/json"}
    };

    auto response = client.Post("/v1/chat/completions", headers, bodyStr, "application/json");
    if (!response) {
        ERR("DeepSeekProvider::sendMessage: POST failed, error: {}", to_string(response.error()));
        return "";
    }
    if (response->status != 200) {
        ERR("DeepSeekProvider::sendMessage: HTTP {}", response->status);
        return "";
    }

    // 解析响应 JSON
    Json::Value resBody;
    Json::CharReaderBuilder reader;
    std::string err;
    std::istringstream ss(response->body);
    if (!Json::parseFromStream(reader, ss, &resBody, &err)) {
        ERR("DeepSeekProvider::sendMessage: JSON parse error: {}", err);
        return "";
    }

    // 提取 choices[0].message.content
    if (resBody.isMember("choices") && resBody["choices"].isArray() && !resBody["choices"].empty()) {
        auto choice = resBody["choices"][0];
        if (choice.isMember("message") && choice["message"].isMember("content")) {
            std::string reply = choice["message"]["content"].asString();
            INFO("DeepSeekProvider response: {}", reply);
            return reply;
        }
    }

    ERR("DeepSeekProvider::sendMessage: unexpected response format");
    return "";
}

// ── 流式返回 ────────────────────────────────────────────────
std::string DeepSeekProvider::sendMessageStream(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam,
    std::function<void(const std::string&, bool)> callback) {

    if (!isAvailable()) {
        ERR("DeepSeekProvider::sendMessageStream: model not available");
        return "";
    }

    // 解析参数
    double temperature = 0.7;
    int maxTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stod(it->second);
    it = requestParam.find("max_tokens");
    if (it != requestParam.end()) maxTokens = std::stoi(it->second);

    // 构造消息数组
    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    // 构造请求体（stream = true）
    Json::Value body;
    body["model"] = getModelName();
    body["messages"] = msgArray;
    body["temperature"] = temperature;
    body["max_tokens"] = maxTokens;
    body["stream"] = true;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    // HTTP 客户端（流式读超时设为300秒）
    httplib::Client client(_endpoint.c_str());
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(300, 0);

    httplib::Headers headers = {
        {"Authorization", "Bearer " + _apiKey},
        {"Content-Type", "application/json"},
        {"Accept", "text/event-stream"}
    };

    // ── 流式处理状态 ──
    std::string buffer;
    bool gotError = false;
    bool streamFinished = false;
    std::string fullResponse;

    httplib::Request req;
    req.method = "POST";
    req.path = "/v1/chat/completions";
    req.headers = headers;
    req.body = bodyStr;

    // 响应头处理器
    req.response_handler = [&](const httplib::Response& res) {
        if (res.status != 200) {
            gotError = true;
            return false; // 终止
        }
        return true;
    };

    // 内容接收器——逐块解析 SSE
    req.content_receiver = [&](const char* data, size_t len, size_t /*offset*/, size_t /*total*/) {
        if (gotError) return false;

        buffer.append(data, len);

        size_t pos = 0;
        while ((pos = buffer.find("\n\n")) != std::string::npos) {
            std::string chunk = buffer.substr(0, pos);
            buffer.erase(0, pos + 2);

            if (chunk.empty() || chunk[0] == ':') continue;

            if (chunk.compare(0, 6, "data: ") == 0) {
                std::string payload = chunk.substr(6);

                if (payload == "[DONE]") {
                    callback("", true);
                    streamFinished = true;
                    return true;
                }

                // 解析 JSON
                Json::Value jsonChunk;
                Json::CharReaderBuilder rdr;
                std::string parseErr;
                std::istringstream pss(payload);
                if (Json::parseFromStream(rdr, pss, &jsonChunk, &parseErr)) {
                    if (jsonChunk.isMember("choices") &&
                        jsonChunk["choices"].isArray() &&
                        !jsonChunk["choices"].empty() &&
                        jsonChunk["choices"][0].isMember("delta") &&
                        jsonChunk["choices"][0]["delta"].isMember("content")) {
                        std::string delta = jsonChunk["choices"][0]["delta"]["content"].asString();
                        fullResponse += delta;
                        callback(delta, false);
                    }
                } else {
                    WARN("DeepSeekProvider SSE parse warning: {}", parseErr);
                }
            }
        }
        return true;
    };

    auto result = client.send(req);
    if (!result) {
        ERR("DeepSeekProvider::sendMessageStream: network error: {}", to_string(result.error()));
        return "";
    }

    if (!streamFinished) {
        WARN("DeepSeekProvider stream ended without [DONE] marker");
        callback("", true);
    }

    return fullResponse;
}

} // namespace ai_chat_sdk
