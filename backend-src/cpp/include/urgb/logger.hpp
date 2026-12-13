#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace urgb {

enum class LogLevel { Debug, Info, Warning, Error };

// Structured, append-only log. No telemetry, nothing leaves the machine.
// File size ki hadd hai: hadd par purani file .1 mein rotate ho jati
// hai, taake log hamesha ke liye disk na khata rahe. Module/message
// mein newline log-forging ke liye space ban jata hai.
//
// Phase 2 (low resource): file likhai ek hi controlled worker
// thread par async hai, bounded queue ke saath. Caller (UI ya
// hardware raasta) disk par kabhi nahi rukta. Queue bhar jaye to
// nayi debug/info/warn line gir jati hai (ginati droppedCount mein,
// chhupa nahi); error line sab se purani queued line hata kar jagah
// bana leti hai, taake saboot sab se pehle mehfooz rahe. Path hi na
// ho to koi thread nahi banta: sirf memory ring chalti hai.
// Error line sync barrier hai: likh kar flush honay tak caller
// rukta hai, taake crash se pehle saboot file mein ho. flush()
// queue khaali honay ka intezaar karta hai; shutdown()
// worker ko saaf band karta hai (drain=true par pehle saari queued
// lines likh kar, drain=false par pending cancel karke). Destructor
// shutdown(true) hai. Shutdown ke baad log() sirf memory ring mein
// jata hai, file mein nahi.
class Logger {
public:
    explicit Logger(std::string path = "");
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void setLevel(LogLevel level) { level_.store(level); }
    LogLevel level() const { return level_.load(); }
    void log(LogLevel level, const std::string& module, const std::string& message);
    void info(const std::string& m, const std::string& msg) { log(LogLevel::Info, m, msg); }
    void warn(const std::string& m, const std::string& msg) { log(LogLevel::Warning, m, msg); }
    void error(const std::string& m, const std::string& msg) { log(LogLevel::Error, m, msg); }
    // Copy wapas milti hai: reference dena thread-safe nahi tha
    // (doosra thread usi waqt lastLine_ badal sakta tha).
    std::string lastLine() const;
    bool fileOpen() const { return fileOpen_.load(); }
    // UI ke liye: log file ka path, aur path badalna (purani file
    // band, nayi append mode mein). Fail ho to false + wajah, purana
    // path/file barqarar rehta hai. Path badalnay se pehle queue
    // drain hoti hai, taake purani lines purani file mein hi jayen.
    const std::string& path() const { return path_; }
    bool setPath(const std::string& path, std::string& error);
    // Haal ki entries (memory ring, hadd 500): limit 0 = saari.
    // File parhne ki zaroorat nahi, UI yehi dikha sakti hai.
    std::vector<std::string> recentEntries(size_t limit = 0) const;
    // Rotation ki hadd (bytes). Test chhoti hadd rakh sakta hai.
    void setMaxFileBytes(size_t bytes) { maxFileBytes_.store(bytes); }
    // Queue ki hadd (lines). Test chhoti hadd rakh sakta hai.
    void setMaxQueuedLines(size_t lines) {
        maxQueuedLines_.store(lines == 0 ? 1 : lines);
    }
    // Band karne se pehle flush; destructor bhi yehi karta hai.
    // Worker na ho (path nahi) to foran wapas.
    void flush();
    // Worker saaf band karo. drain=true: queued lines pehle likho.
    // drain=false: pending lines cancel (cancelledCount mein ginati),
    // worker foran rukta hai. Dobara bulana mehfooz hai.
    void shutdown(bool drain = true);
    // Queue bharne par giri hui / cancel hui lines ki ginati.
    uint64_t droppedCount() const { return dropped_.load(); }
    uint64_t cancelledCount() const { return cancelled_.load(); }
    size_t queuedLines() const;

private:
    struct QueuedLine {
        // Ek hi line memory ring aur queue dono mein shared hai:
        // har log par teen string copies nahi banti.
        std::shared_ptr<const std::string> text;
        bool isError = false;
    };
    void startWorkerLocked();       // mutex_ held
    void workerMain();
    void rotateIfNeeded(size_t incomingBytes);  // worker thread only
    std::string path_;
    std::ofstream file_;            // worker thread (aur setPath drain ke baad)
    std::atomic<bool> fileOpen_{false};
    std::atomic<LogLevel> level_{LogLevel::Info};
    mutable std::mutex mutex_;
    // file_ par asal likhai/swap is lock ke andar: worker batch
    // likh raha ho to setPath file nahi badal sakta. Lock order:
    // fileMutex_ pehle, phir mutex_ (worker ulta kabhi nahi leta).
    std::mutex fileMutex_;
    std::condition_variable queueCv_;   // worker ko jagao
    std::condition_variable drainedCv_; // flush() ko jagao
    std::deque<QueuedLine> queue_;
    bool workerRunning_ = false;    // thread maujood hai
    bool stopRequested_ = false;    // shutdown manga gaya
    bool drainOnStop_ = true;
    bool workerBusy_ = false;       // batch likh raha hai
    std::thread worker_;
    std::string lastLine_;
    std::deque<std::shared_ptr<const std::string>> recent_;
    std::atomic<size_t> maxFileBytes_{5u * 1024u * 1024u};
    std::atomic<size_t> maxQueuedLines_{1024};
    std::atomic<uint64_t> dropped_{0};
    std::atomic<uint64_t> cancelled_{0};
    size_t fileBytes_ = 0;          // worker thread only
};

} // namespace urgb
