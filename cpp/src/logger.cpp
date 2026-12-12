#include "urgb/logger.hpp"
#include <chrono>
#include <ctime>
#include <filesystem>

namespace urgb {
namespace {
std::string oneLine(std::string s) {
    for (char& c : s)
        if (c == '\n' || c == '\r') c = ' ';
    return s;
}
} // namespace

Logger::Logger(std::string path) : path_(std::move(path)) {
    if (!path_.empty()) {
        std::error_code ec;
        auto size = std::filesystem::file_size(path_, ec);
        fileBytes_ = ec ? 0 : (size_t)size;
        file_.open(path_, std::ios::app);
    }
}

std::string Logger::lastLine() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastLine_;
}

bool Logger::setPath(const std::string& path, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (path == path_) return true;
    std::ofstream next;
    size_t nextBytes = 0;
    if (!path.empty()) {
        std::error_code ec;
        auto size = std::filesystem::file_size(path, ec);
        nextBytes = ec ? 0 : (size_t)size;
        next.open(path, std::ios::app);
        if (!next) {
            error = "log file nahi khul saki: " + path;
            return false;  // purana path/file barqarar
        }
    }
    if (file_) file_.flush();
    file_ = std::move(next);
    path_ = path;
    fileBytes_ = nextBytes;
    return true;
}

std::vector<std::string> Logger::recentEntries(size_t limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = limit == 0 ? recent_.size()
                              : std::min(limit, recent_.size());
    return std::vector<std::string>(recent_.end() - (long)count,
                                    recent_.end());
}

void Logger::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) file_.flush();
}

void Logger::rotateIfNeeded(size_t incomingBytes) {
    if (path_.empty() || !file_ || maxFileBytes_ == 0) return;
    if (fileBytes_ + incomingBytes <= maxFileBytes_) return;
    file_.close();
    std::error_code ec;
    std::filesystem::rename(path_, path_ + ".1", ec);
    if (ec) {  // rename na ho to purani file hata kar nayi shuru karo
        std::filesystem::remove(path_, ec);
    }
    file_.open(path_, std::ios::trunc);
    fileBytes_ = 0;
}

void Logger::log(LogLevel level, const std::string& module, const std::string& message) {
    if (level < level_.load()) return;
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
    lastLine_ = std::string(ts) + " [" + name + "] [" + oneLine(module) + "] " +
                oneLine(message);
    recent_.push_back(lastLine_);
    while (recent_.size() > 500) recent_.pop_front();
    if (file_) {
        rotateIfNeeded(lastLine_.size() + 1);
        if (file_) {
            file_ << lastLine_ << "\n";
            fileBytes_ += lastLine_.size() + 1;
            // Error hamesha flush (crash par saboot mile); baaki lines
            // stream buffer se jati hain taake har line par disk sync
            // app ko sust na kare. flush() shutdown par bulaya jata hai.
            if (level == LogLevel::Error) file_.flush();
        }
    }
}
} // namespace urgb
