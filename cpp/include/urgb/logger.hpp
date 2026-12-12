#pragma once
#include <fstream>
#include <mutex>
#include <string>

namespace urgb {

enum class LogLevel { Debug, Info, Warning, Error };

// Structured, append-only log. No telemetry, nothing leaves the machine.
class Logger {
public:
    explicit Logger(std::string path = "");
    void setLevel(LogLevel level) { level_ = level; }
    void log(LogLevel level, const std::string& module, const std::string& message);
    void info(const std::string& m, const std::string& msg) { log(LogLevel::Info, m, msg); }
    void warn(const std::string& m, const std::string& msg) { log(LogLevel::Warning, m, msg); }
    void error(const std::string& m, const std::string& msg) { log(LogLevel::Error, m, msg); }
    const std::string& lastLine() const { return lastLine_; }
private:
    std::string path_;
    std::ofstream file_;
    LogLevel level_ = LogLevel::Info;
    std::mutex mutex_;
    std::string lastLine_;
};

} // namespace urgb
