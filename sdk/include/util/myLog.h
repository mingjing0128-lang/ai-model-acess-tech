#pragma once
#include <mutex>
#include <memory>
#include <spdlog/logger.h>
#include <spdlog/spdlog.h>

namespace bite {

class Logger {
public:
    static void initLogger(const std::string& loggerName,
                           const std::string& loggerFile,
                           spdlog::level::level_enum logLevel = spdlog::level::info);
    static std::shared_ptr<spdlog::logger> getLogger();

private:
    Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    static std::shared_ptr<spdlog::logger> _logger;
    static std::mutex _mutex;
};

} // namespace bite

// ── 日志宏 ──────────────────────────────────────────────────
// 格式：[文件名:行号] 消息
#define TRACE(format, ...) \
    bite::Logger::getLogger()->trace(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define DBG(format, ...) \
    bite::Logger::getLogger()->debug(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define INFO(format, ...) \
    bite::Logger::getLogger()->info(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define WARN(format, ...) \
    bite::Logger::getLogger()->warn(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define ERR(format, ...) \
    bite::Logger::getLogger()->error(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
#define CRIT(format, ...) \
    bite::Logger::getLogger()->critical(std::string("[{:>20s}:{:<4d}]") + format, __FILE__, __LINE__, ##__VA_ARGS__)
