#include "../include/ChatGPTProvider.h"
#include "../include/util/myLog.h"
#include <cstdint>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/reader.h>
#include <jsoncpp/json/value.h>
#include <httplib.h>
#include <sstream>

namespace ai_chat_sdk {

bool ChatGPTProvider::initModel(const std::map<std::string, std::string>& modelConfig) {
    auto it = modelConfig.find("api_key");
    if (it == modelConfig.end()) {
        ERR("ChatGPTProvider::initModel: api_key not found");
        return false;
    }
    _apiKey = it->second;

    it = modelConfig.find("endpoint");
    _endpoint = (it == modelConfig.end()) ? "https://api.openai.com" : it->second;

    _isAvailable = true;
    INFO("ChatGPTProvider initModel success, endpoint: {}", _endpoint);
    return true;
}

bool ChatGPTProvider::isAvailable() const {
    return _isAvailable;
}

std::string ChatGPTProvider::getModelName() const {
    return "gpt-4o-mini";
}

std::string ChatGPTProvider::getModelDesc() const {
    return "OpenAI 轻量级高性价比模型，能力抗衡 GPT-4 Turbo，但更经济";
}

// ── 全量返回（OpenAI Responses API）────────────────────────
std::string ChatGPTProvider::sendMessage(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam) {

    if (!isAvailable()) {
        ERR("ChatGPTProvider::sendMessage: model not available");
        return "";
    }

    // 解析参数
    double temperature = 0.7;
    int maxOutputTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stod(it->second);
    it = requestParam.find("max_output_tokens");
    if (it != requestParam.end()) maxOutputTokens = std::stoi(it->second);

    // 构造消息数组
    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    Json::Value body;
    body["model"] = getModelName();
    body["input"] = msgArray;
    body["temperature"] = temperature;
    body["max_output_tokens"] = maxOutputTokens;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    // HTTP 客户端（不设置代理，通过 APIConfig 的 proxyHost/proxyPort 传入可选代理）
    httplib::Client client(_endpoint.c_str());
    client.set_connection_timeout(30, 0);
    client.set_read_timeout(60, 0);

    // 如果配置了代理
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

    auto response = client.Post("/v1/responses", headers, bodyStr, "application/json");
    if (!response) {
        ERR("ChatGPTProvider::sendMessage: POST failed: {}", to_string(response.error()));
        return "";
    }
    if (response->status != 200) {
        ERR("ChatGPTProvider::sendMessage: HTTP {}", response->status);
        return "";
    }

    // 解析
    Json::Value resBody;
    Json::CharReaderBuilder rdr;
    std::string err;
    std::istringstream ss(response->body);
    if (!Json::parseFromStream(rdr, ss, &resBody, &err)) {
        ERR("ChatGPTProvider::sendMessage: JSON parse error: {}", err);
        return "";
    }

    // Responses API 格式：output[0].content[0].text
    if (resBody.isMember("output") && resBody["output"].isArray() && !resBody["output"].empty()) {
        auto output = resBody["output"][0];
        if (output.isMember("content") && output["content"].isArray() &&
            !output["content"].empty() && output["content"][0].isMember("text")) {
            std::string reply = output["content"][0]["text"].asString();
            INFO("ChatGPTProvider response: {}", reply);
            return reply;
        }
    }

    ERR("ChatGPTProvider::sendMessage: unexpected response format");
    return "";
}

// ── 流式返回（OpenAI Responses API 事件型 SSE）────────────
std::string ChatGPTProvider::sendMessageStream(
    const std::vector<Message>& messages,
    const std::map<std::string, std::string>& requestParam,
    std::function<void(const std::string&, bool)> callback) {

    if (!isAvailable()) {
        ERR("ChatGPTProvider::sendMessageStream: model not available");
        return "";
    }

    double temperature = 0.7;
    int maxOutputTokens = 2048;
    auto it = requestParam.find("temperature");
    if (it != requestParam.end()) temperature = std::stod(it->second);
    it = requestParam.find("max_output_tokens");
    if (it != requestParam.end()) maxOutputTokens = std::stoi(it->second);

    Json::Value msgArray(Json::arrayValue);
    for (const auto& msg : messages) {
        Json::Value obj;
        obj["role"] = msg._role;
        obj["content"] = msg._content;
        msgArray.append(obj);
    }

    Json::Value body;
    body["model"] = getModelName();
    body["input"] = msgArray;
    body["temperature"] = temperature;
    body["max_output_tokens"] = maxOutputTokens;
    body["stream"] = true;

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    std::string bodyStr = Json::writeString(writer, body);

    httplib::Client client(_endpoint.c_str());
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
        {"Content-Type", "application/json"},
        {"Accept", "text/event-stream"}
    };

    std::string buffer;
    bool gotError = false;
    bool streamFinished = false;
    std::string fullResponse;

    httplib::Request req;
    req.method = "POST";
    req.path = "/v1/responses";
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
            std::string eventBlock = buffer.substr(0, pos);
            buffer.erase(0, pos + 2);

            // 解析 event 块内的行
            std::istringstream eStream(eventBlock);
            std::string line;
            std::string eventType;
            std::string eventData;

            while (std::getline(eStream, line)) {
                if (line.empty()) continue;
                if (line.compare(0, 6, "event:") == 0) {
                    eventType = line.substr(7); // 跳过 "event: " 前的空格不影响，直接取后面
                } else if (line.compare(0, 5, "data:") == 0) {
                    eventData = line.substr(6);
                }
            }

            if (eventData.empty()) continue;

            Json::Value chunk;
            Json::CharReaderBuilder rdr;
            std::string errs;
            std::istringstream ds(eventData);
            if (!Json::parseFromStream(rdr, ds, &chunk, &errs)) {
                WARN("ChatGPTProvider SSE parse warning: {}", errs);
                continue;
            }

            if (eventType == "response.output_text.delta") {
                // 增量文本
                if (chunk.isMember("delta") && chunk["delta"].isString()) {
                    std::string delta = chunk["delta"].asString();
                    callback(delta, false);
                }
            } else if (eventType == "response.output_item.done") {
                // 一个输出项完成，累积完整文本
                if (chunk.isMember("item") && chunk["item"].isObject()) {
                    auto& item = chunk["item"];
                    if (item.isMember("content") && item["content"].isArray() &&
                        !item["content"].empty() && item["content"][0].isMember("text") &&
                        item["content"][0]["text"].isString()) {
                        fullResponse += item["content"][0]["text"].asString();
                    }
                }
            } else if (eventType == "response.completed") {
                streamFinished = true;
                callback("", true);
                return true;
            }
        }
        return true;
    };

    auto result = client.send(req);
    if (!result) {
        ERR("ChatGPTProvider::sendMessageStream: network error: {}", to_string(result.error()));
        return "";
    }

    if (!streamFinished) {
        WARN("ChatGPTProvider stream ended without response.completed");
        callback("", true);
    }

    return fullResponse;
}

} // namespace ai_chat_sdk
