#include "urgb/logger.hpp"
#include <chrono>
#include <ctime>

namespace urgb {
Logger::Logger(std::string path) : path_(std::move(path)) {
    if (!path_.empty()) file_.open(path_, std::ios::app);
}
void Logger::log(LogLevel level, const std::string& module, const std::string& message) {
    if (level < level_) return;
    const char* name = level == LogLevel::Debug ? "DEBUG" : level == LogLevel::Info ? "INFO"
                     : level == LogLevel::Warning ? "WARN" : "ERROR";
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    char ts[32] = {};
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);
    std::lock_guard<std::mutex> lock(mutex_);
    lastLine_ = std::string(ts) + " [" + name + "] [" + module + "] " + message;
    if (file_) { file_ << lastLine_ << "\n"; file_.flush(); }
}
} // namespace urgb
