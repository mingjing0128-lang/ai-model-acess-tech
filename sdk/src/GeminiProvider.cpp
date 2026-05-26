#include "../include/GeminiProvider.h"
#include "../include/util/myLog.h"
#include <httplib.h>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/reader.h>
#include <sstream>

namespace ai_chat_sdk {

bool GeminiProvider::initModel(const std::map<std::string, std::string>& modelConfig) {
    auto it = modelConfig.find("api_key");
    if (it == modelConfig.end()) {
        ERR("GeminiProvider::initModel: api_key not found");
        return false;
    }
    _apiKey = it->second;

    it = modelConfig.find("endpoint");
    _endpoint = (it == modelConfig.end()) ? "https://generativelanguage.googleapis.com" : it->second;

    _isAvailable = true;
    INFO("GeminiProvider initModel success, endpoint: {}", _endpoint);
    return true;
}

bool GeminiProvider::isAvailable() const {
    return _isAvailable;
}

std::string GeminiProvider::getModelName() const {
    return "gemini-2.0-flash";
}

std::string GeminiProvider::getModelDesc() const {
    return "Google 快速响应模型，专为大模型部署和快速交互场景设计";
}

// ── 全量返回（OpenAI 兼容模式）────────────────────────────
std::string GeminiProvider::sendMessage(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam) {

    if (!isAvailable()) {
        ERR("GeminiProvider::sendMessage: model not available");
        return "";
    }

    float temperature = 0.7f;
    int maxTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stof(it->second);
    it = requestParam.find("max_tokens");
    if (it != requestParam.end()) maxTokens = std::stoi(it->second);

    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    Json::Value body;
    body["model"] = getModelName();
    body["messages"] = msgArray;
    body["temperature"] = temperature;
    body["max_tokens"] = maxTokens;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    httplib::Client client(_endpoint);
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(60, 0);

    // 可选代理
    auto proxyIt = requestParam.find("proxy_host");
    if (proxyIt != requestParam.end()) {
        int proxyPort = 7890;
        auto ppIt = requestParam.find("proxy_port");
        if (ppIt != requestParam.end()) proxyPort = std::stoi(ppIt->second);
        client.set_proxy(proxyIt->second, proxyPort);
    }

    httplib::Headers headers = {
        {"Authorization", "Bearer " + _apiKey},
        {"Content-Type", "application/json"}
    };

    auto response = client.Post("/v1beta/openai/chat/completions", headers, bodyStr, "application/json");
    if (!response) {
        ERR("GeminiProvider::sendMessage: POST failed: {}", to_string(response.error()));
        return "";
    }
    if (response->status != 200) {
        ERR("GeminiProvider::sendMessage: HTTP {}", response->status);
        return "";
    }

    Json::Value resBody;
    Json::CharReaderBuilder rdr;
    std::string err;
    std::istringstream ss(response->body);
    if (!Json::parseFromStream(rdr, ss, &resBody, &err)) {
        ERR("GeminiProvider::sendMessage: JSON parse error: {}", err);
        return "";
    }

    if (resBody.isMember("choices") && resBody["choices"].isArray() && !resBody["choices"].empty()) {
        auto choice = resBody["choices"][0];
        if (choice.isMember("message") && choice["message"].isMember("content")) {
            std::string reply = choice["message"]["content"].asString();
            INFO("GeminiProvider response: {}", reply);
            return reply;
        }
    }

    ERR("GeminiProvider::sendMessage: unexpected response format");
    return "";
}

// ── 流式返回（SSE 标准格式，同 DeepSeek）─────────────────
std::string GeminiProvider::sendMessageStream(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam,
    std::function<void(const std::string&, bool)> callback) {

    if (!isAvailable()) {
        ERR("GeminiProvider::sendMessageStream: model not available");
        return "";
    }

    float temperature = 0.7f;
    int maxTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stof(it->second);
    it = requestParam.find("max_tokens");
    if (it != requestParam.end()) maxTokens = std::stoi(it->second);

    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    Json::Value body;
    body["model"] = getModelName();
    body["messages"] = msgArray;
    body["temperature"] = temperature;
    body["max_tokens"] = maxTokens;
    body["stream"] = true;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    httplib::Client client(_endpoint);
    client.set_connection_timeout(60, 0);
    client.set_read_timeout(300, 0);

    auto proxyIt = requestParam.find("proxy_host");
    if (proxyIt != requestParam.end()) {
        int proxyPort = 7890;
        auto ppIt = requestParam.find("proxy_port");
        if (ppIt != requestParam.end()) proxyPort = std::stoi(ppIt->second);
        client.set_proxy(proxyIt->second, proxyPort);
    }

    httplib::Headers headers = {
        {"Authorization", "Bearer " + _apiKey},
        {"Content-Type", "application/json"}
    };

    std::string buffer;
    bool gotError = false;
    bool streamFinished = false;
    std::string fullData;

    httplib::Request req;
    req.method = "POST";
    req.path = "/v1beta/openai/chat/completions";
    req.headers = headers;
    req.body = bodyStr;

    req.response_handler = [&](const httplib::Response& res) {
        if (res.status != 200) {
            gotError = true;
            return false;
        }
        return true;
    };

    req.content_receiver = [&](const char* data, size_t len, size_t /*offset*/, size_t /*total*/) {
        if (gotError) return false;

        buffer.append(data, len);

        size_t pos = 0;
        while ((pos = buffer.find("\n\n")) != std::string::npos) {
            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 2);

            if (line.empty() || line[0] == ':') continue;

            if (line.compare(0, 6, "data: ") == 0) {
                std::string payload = line.substr(6);

                if (payload == "[DONE]") {
                    callback("", true);
                    streamFinished = true;
                    return true;
                }

                Json::Value chunk;
                Json::CharReaderBuilder rdr;
                std::string errs;
                std::istringstream pss(payload);
                if (Json::parseFromStream(rdr, pss, &chunk, &errs)) {
                    if (chunk.isMember("choices") && chunk["choices"].isArray() && !chunk["choices"].empty()) {
                        auto choice = chunk["choices"][0];
                        if (choice.isMember("delta") && choice["delta"].isObject() &&
                            choice["delta"].isMember("content")) {
                            std::string delta = choice["delta"]["content"].asString();
                            fullData += delta;
                            callback(delta, false);
                        }
                    }
                } else {
                    WARN("GeminiProvider SSE parse warning: {}", errs);
                }
            }
        }
        return true;
    };

    auto res = client.send(req);
    if (!res) {
        ERR("GeminiProvider::sendMessageStream: network error: {}", to_string(res.error()));
        return "";
    }

    if (!streamFinished) {
        WARN("GeminiProvider stream ended without [DONE] marker");
        callback("", true);
    }

    return fullData;
}

} // namespace ai_chat_sdk
