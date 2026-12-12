#pragma once
#include <atomic>
#include <fstream>
#include <deque>
#include <mutex>
#include <vector>
#include <string>

namespace urgb {

enum class LogLevel { Debug, Info, Warning, Error };

// Structured, append-only log. No telemetry, nothing leaves the machine.
// File size ki hadd hai: hadd par purani file .1 mein rotate ho jati
// hai, taake log hamesha ke liye disk na khata rahe. Module/message
// mein newline log-forging ke liye space ban jata hai.
class Logger {
public:
    explicit Logger(std::string path = "");
    void setLevel(LogLevel level) { level_.store(level); }
    LogLevel level() const { return level_.load(); }
    void log(LogLevel level, const std::string& module, const std::string& message);
    void info(const std::string& m, const std::string& msg) { log(LogLevel::Info, m, msg); }
    void warn(const std::string& m, const std::string& msg) { log(LogLevel::Warning, m, msg); }
    void error(const std::string& m, const std::string& msg) { log(LogLevel::Error, m, msg); }
    // Copy wapas milti hai: reference dena thread-safe nahi tha
    // (doosra thread usi waqt lastLine_ badal sakta tha).
    std::string lastLine() const;
    bool fileOpen() const { return file_.is_open(); }
    // UI ke liye: log file ka path, aur path badalna (purani file
    // band, nayi append mode mein). Fail ho to false + wajah, purana
    // path/file barqarar rehta hai.
    const std::string& path() const { return path_; }
    bool setPath(const std::string& path, std::string& error);
    // Haal ki entries (memory ring, hadd 500): limit 0 = saari.
    // File parhne ki zaroorat nahi, UI yehi dikha sakti hai.
    std::vector<std::string> recentEntries(size_t limit = 0) const;
    // Rotation ki hadd (bytes). Test chhoti hadd rakh sakta hai.
    void setMaxFileBytes(size_t bytes) { maxFileBytes_ = bytes; }
    // Band karne se pehle flush; destructor bhi yehi karta hai.
    void flush();
private:
    void rotateIfNeeded(size_t incomingBytes);
    std::string path_;
    std::ofstream file_;
    std::atomic<LogLevel> level_{LogLevel::Info};
    mutable std::mutex mutex_;
    std::string lastLine_;
    std::deque<std::string> recent_;
    size_t maxFileBytes_ = 5u * 1024u * 1024u;
    size_t fileBytes_ = 0;
};

} // namespace urgb
