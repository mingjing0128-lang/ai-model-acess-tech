#include "../include/OllamaLLMProvider.h"
#include "../include/util/myLog.h"
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/reader.h>
#include <jsoncpp/json/value.h>
#include <httplib.h>
#include <sstream>

namespace ai_chat_sdk {

bool OllamaLLMProvider::initModel(const std::map<std::string, std::string>& modelConfig) {
    auto it = modelConfig.find("model_name");
    if (it == modelConfig.end()) {
        ERR("OllamaLLMProvider::initModel: model_name not found");
        return false;
    }
    _modelName = it->second;

    it = modelConfig.find("model_desc");
    if (it == modelConfig.end()) {
        ERR("OllamaLLMProvider::initModel: model_desc not found");
        return false;
    }
    _modelDesc = it->second;

    it = modelConfig.find("endpoint");
    if (it == modelConfig.end()) {
        ERR("OllamaLLMProvider::initModel: endpoint not found");
        return false;
    }
    _endpoint = it->second;

    _isAvailable = true;
    INFO("OllamaLLMProvider initModel success, model: {}, endpoint: {}", _modelName, _endpoint);
    return true;
}

bool OllamaLLMProvider::isAvailable() const {
    return _isAvailable;
}

std::string OllamaLLMProvider::getModelName() const {
    return _modelName;
}

std::string OllamaLLMProvider::getModelDesc() const {
    return _modelDesc;
}

// ── 全量返回 ────────────────────────────────────────────────
std::string OllamaLLMProvider::sendMessage(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam) {

    if (!isAvailable()) {
        ERR("OllamaLLMProvider::sendMessage: model not available");
        return "";
    }

    float temperature = 0.7f;
    int maxTokens = 1024;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stof(it->second);
    it = requestParam.find("max_tokens");
    if (it != requestParam.end()) maxTokens = std::stoi(it->second);

    // 消息数组
    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    // Ollama 请求体：options 字段传递 temperature / num_ctx
    Json::Value options;
    options["temperature"] = temperature;
    options["num_ctx"] = maxTokens;

    Json::Value body;
    body["model"] = _modelName;
    body["messages"] = msgArray;
    body["options"] = options;
    body["stream"] = false;

    Json::StreamWriterBuilder writer;
    std::string bodyStr = Json::writeString(writer, body);

    httplib::Client client(_endpoint.c_str());
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(60, 0);

    httplib::Headers headers = {
        {"Content-Type", "application/json"}
    };

    auto response = client.Post("/api/chat", headers, bodyStr, "application/json");
    if (!response) {
        ERR("OllamaLLMProvider::sendMessage: POST failed: {}", to_string(response.error()));
        return "";
    }
    if (response->status != 200) {
        ERR("OllamaLLMProvider::sendMessage: HTTP {}", response->status);
        return "";
    }

    Json::Value resBody;
    Json::CharReaderBuilder rdr;
    std::string err;
    std::istringstream ss(response->body);
    if (!Json::parseFromStream(rdr, ss, &resBody, &err)) {
        ERR("OllamaLLMProvider::sendMessage: JSON parse error: {}", err);
        return "";
    }

    if (resBody.isMember("message") && resBody["message"].isObject() &&
        resBody["message"].isMember("content")) {
        std::string reply = resBody["message"]["content"].asString();
        INFO("OllamaLLMProvider response: {}", reply);
        return reply;
    }

    ERR("OllamaLLMProvider::sendMessage: unexpected response format");
    return "";
}

// ── 流式返回 ────────────────────────────────────────────────
std::string OllamaLLMProvider::sendMessageStream(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam,
    std::function<void(const std::string&, bool)> callback) {

    if (!isAvailable()) {
        ERR("OllamaLLMProvider::sendMessageStream: model not available");
        return "";
    }

    float temperature = 0.7f;
    int maxTokens = 1024;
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

    Json::Value options;
    options["temperature"] = temperature;
    options["num_ctx"] = maxTokens;

    Json::Value body;
    body["model"] = _modelName;
    body["messages"] = msgArray;
    body["options"] = options;
    body["stream"] = true;

    Json::StreamWriterBuilder writer;
    std::string bodyStr = Json::writeString(writer, body);

    httplib::Client client(_endpoint.c_str());
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(300, 0);

    httplib::Headers headers = {
        {"Content-Type", "application/json"}
    };

    std::string buffer;
    bool gotError = false;
    bool streamFinished = false;
    std::string fullData;

    httplib::Request req;
    req.method = "POST";
    req.path = "/api/chat";
    req.headers = headers;
    req.body = bodyStr;

    req.response_handler = [&](const httplib::Response& res) {
        if (res.status != 200) {
            gotError = true;
            return false;
        }
        return true;
    };

    // Ollama 流式响应：每行一个 JSON 对象，以 \n 分隔
    req.content_receiver = [&](const char* data, size_t dataLen, size_t /*offset*/, size_t /*total*/) {
        if (gotError) return false;

        buffer.append(data, dataLen);

        size_t pos = 0;
        while ((pos = buffer.find("\n")) != std::string::npos) {
            std::string chunk = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);

            if (chunk.empty()) continue;

            Json::Value chunkJson;
            Json::CharReaderBuilder rdr;
            std::string errs;
            std::istringstream cs(chunk);
            if (!Json::parseFromStream(rdr, cs, &chunkJson, &errs)) {
                WARN("OllamaLLMProvider SSE parse warning: {}", errs);
                continue;
            }

            // 结束标记
            if (chunkJson.get("done", false).asBool()) {
                streamFinished = true;
                callback("", true);
                return true;
            }

            // 提取增量数据
            if (chunkJson.isMember("message") && chunkJson["message"].isMember("content")) {
                std::string delta = chunkJson["message"]["content"].asString();
                fullData += delta;
                callback(delta, false);
            }
        }
        return true;
    };

    auto response = client.send(req);
    if (!response) {
        ERR("OllamaLLMProvider::sendMessageStream: network error: {}", to_string(response.error()));
        return "";
    }

    if (!streamFinished) {
        WARN("OllamaLLMProvider stream not finished");
        callback("", true);
    }

    return fullData;
}

} // namespace ai_chat_sdk
