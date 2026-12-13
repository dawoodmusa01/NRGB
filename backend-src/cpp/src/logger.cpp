#include "urgb/logger.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <utility>

namespace urgb {
Logger::Logger(std::string path) : path_(std::move(path)) {
    if (!path_.empty()) {
        std::error_code ec;
        auto size = std::filesystem::file_size(path_, ec);
        fileBytes_ = ec ? 0 : (size_t)size;
        file_.open(path_, std::ios::app);
        fileOpen_.store(file_.is_open());
        if (file_) {
            std::lock_guard<std::mutex> lock(mutex_);
            startWorkerLocked();
        }
    }
}

Logger::~Logger() { shutdown(true); }

void Logger::startWorkerLocked() {
    if (workerRunning_) return;
    stopRequested_ = false;
    drainOnStop_ = true;
    workerRunning_ = true;
    worker_ = std::thread([this] { workerMain(); });
}

void Logger::workerMain() {
  // An allocation failure on the log worker must degrade to
  // memory-ring-only logging, never terminate the process.
  try {
    std::deque<QueuedLine> batch;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            queueCv_.wait(lock, [this] {
                return stopRequested_ || !queue_.empty();
            });
            if (stopRequested_ && (!drainOnStop_ || queue_.empty())) {
                if (!queue_.empty()) {
                    cancelled_.fetch_add(queue_.size());
                    queue_.clear();
                }
                workerRunning_ = false;
                drainedCv_.notify_all();
                return;
            }
            // Poori queue ek batch mein: lock kam waqt ke liye, aur
            // disk writes ek saath (har line par alag syscall nahi).
            batch.swap(queue_);
            workerBusy_ = true;
        }
        bool sawError = false;
        {
        std::lock_guard<std::mutex> fileLock(fileMutex_);
        size_t batchBytes = 0;
        for (auto& line : batch) {
            if (line.isError) sawError = true;
            batchBytes += line.text->size() + 1;
        }
        if (file_) {
            size_t cap = maxFileBytes_.load();
            if (cap == 0 || fileBytes_ + batchBytes <= cap) {
                // Poora batch ek hi write mein: har line par alag
                // ostream insertion fazool thi.
                std::string text;
                text.reserve(batchBytes);
                for (auto& line : batch) {
                    text += *line.text;
                    text += '\n';
                }
                file_ << text;
                fileBytes_ += batchBytes;
            } else {
                for (auto& line : batch) {
                    rotateIfNeeded(line.text->size() + 1);
                    if (file_) {
                        file_ << *line.text << '\n';
                        fileBytes_ += line.text->size() + 1;
                    }
                }
            }
        }
        batch.clear();
        // Error batch hamesha flush (crash par saboot mile); baaki
        // stream buffer se jata hai, flush() shutdown par bulaya
        // jata hai. Har line par disk sync app ko sust karta tha.
        if (sawError && file_) file_.flush();
        }  // fileLock scope khatam (neeche wala block mutex_ leta hai)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            workerBusy_ = false;
            drainedCv_.notify_all();
        }
    }
  } catch (...) {
    std::lock_guard<std::mutex> lock(mutex_);
    workerRunning_ = false;
    workerBusy_ = false;
    drainedCv_.notify_all();
  }
}

std::string Logger::lastLine() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastLine_;
}

size_t Logger::queuedLines() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

bool Logger::setPath(const std::string& path, std::string& error) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (path == path_ && (path.empty() || fileOpen_.load()))
            return true;
    }
    // Purani queue pehle purani file mein drain ho, phir file badle.
    flush();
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
    std::lock_guard<std::mutex> fileLock(fileMutex_);
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) file_.flush();
    file_ = std::move(next);
    path_ = path;
    fileBytes_ = nextBytes;
    fileOpen_.store(file_.is_open());
    // Shutdown ke baad setPath worker dobara nahi chalata: band
    // logger band rehta hai, sirf memory ring chalti hai.
    if (file_ && !stopRequested_) startWorkerLocked();
    return true;
}

std::vector<std::string> Logger::recentEntries(size_t limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = limit == 0 ? recent_.size()
                              : std::min(limit, recent_.size());
    std::vector<std::string> out;
    out.reserve(count);
    for (size_t i = recent_.size() - count; i < recent_.size(); ++i)
        out.push_back(*recent_[i]);
    return out;
}

void Logger::flush() {
    std::unique_lock<std::mutex> lock(mutex_);
    if (!workerRunning_) {
        lock.unlock();
        std::lock_guard<std::mutex> fileLock(fileMutex_);
        if (file_) file_.flush();
        return;
    }
    drainedCv_.wait(lock, [this] {
        return queue_.empty() && !workerBusy_;
    });
    lock.unlock();
    std::lock_guard<std::mutex> fileLock(fileMutex_);
    if (file_) file_.flush();
}

void Logger::shutdown(bool drain) {
    std::thread toJoin;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!workerRunning_ && !worker_.joinable()) {
            // file flush lock ke bahar (neeche) hota hai
        } else {
        stopRequested_ = true;
        drainOnStop_ = drain;
        toJoin = std::move(worker_);
        }
    }
    queueCv_.notify_all();
    if (toJoin.joinable()) toJoin.join();
    std::lock_guard<std::mutex> fileLock(fileMutex_);
    if (file_) file_.flush();
}

void Logger::rotateIfNeeded(size_t incomingBytes) {
    size_t cap = maxFileBytes_.load();
    if (path_.empty() || !file_ || cap == 0) return;
    if (fileBytes_ + incomingBytes <= cap) return;
    file_.close();
    std::error_code ec;
    std::filesystem::rename(path_, path_ + ".1", ec);
    if (ec) {  // rename na ho to purani file hata kar nayi shuru karo
        std::filesystem::remove(path_, ec);
    }
    file_.open(path_, std::ios::trunc);
    fileOpen_.store(file_.is_open());
    fileBytes_ = 0;
}

void Logger::log(LogLevel level, const std::string& module,
                 const std::string& message) {
    if (level < level_.load()) return;
    const char* name = level == LogLevel::Debug ? "DEBUG"
                     : level == LogLevel::Info ? "INFO"
                     : level == LogLevel::Warning ? "WARN" : "ERROR";
    // Timestamp second tak cache: flood mein har line par
    // localtime/strftime fazool hai, second badle tab hi naya banta
    // hai. thread_local hai, lock nahi chahiye.
    thread_local std::time_t cachedSecond = 0;
    thread_local char cachedTs[32] = {};
    std::time_t t = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    if (t != cachedSecond || cachedTs[0] == '\0') {
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        std::strftime(cachedTs, sizeof cachedTs, "%Y-%m-%d %H:%M:%S", &tm);
        cachedSecond = t;
    }
    const char* ts = cachedTs;
    // Bounded line: a runaway message must not grow the memory
    // ring / queue / file without limit. Control characters
    // (newline log-forging, ESC terminal injection) become spaces;
    // tab is kept. Truncation is marked, never silent.
    constexpr size_t kMaxLogLineBytes = 4096;
    auto appendClean = [](std::string& out, const std::string& text,
                          size_t budget) {
        for (unsigned char c : text) {
            if (out.size() >= budget) return false;
            out += (c == '\t' || c >= 0x20) && c != 0x7F
                       ? (char)c
                       : ' ';
        }
        return true;
    };
    std::string line;
    line.reserve(24 + std::min(module.size(), size_t{128}) +
                 std::min(message.size(), kMaxLogLineBytes));
    line += ts;
    line += " [";
    line += name;
    line += "] [";
    appendClean(line, module, line.size() + 128);
    line += "] ";
    if (!appendClean(line, message, kMaxLogLineBytes))
        line += "...[truncated]";
    bool wakeWorker = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto shared =
            std::make_shared<const std::string>(std::move(line));
        lastLine_ = *shared;
        recent_.push_back(shared);
        while (recent_.size() > 500) recent_.pop_front();
        if (!fileOpen_.load() || stopRequested_) return;
        if (!workerRunning_) startWorkerLocked();
        if (queue_.size() >= maxQueuedLines_.load()) {
            if (level == LogLevel::Error && !queue_.empty()) {
                // Error saboot sab se ahem: sab se purani queued
                // line hatao, ginati mein likho, chhupao mat.
                queue_.pop_front();
                dropped_.fetch_add(1);
            } else {
                dropped_.fetch_add(1);
                return;  // caller disk ke peeche kabhi nahi rukta
            }
        }
        // Worker sirf tab jagao jab queue khaali thi: har line par
        // notify karna flood mein thread ko baar baar jagata tha.
        // Worker batch swap karke jaagta hai, is liye khaali-se-
        // pehli line ka notify kaafi hai.
        wakeWorker = queue_.empty();
        queue_.push_back({shared, level == LogLevel::Error});
    }
    if (wakeWorker) queueCv_.notify_one();
    if (level == LogLevel::Error && fileOpen_.load() &&
        !stopRequested_) {
        // Error saboot hai: caller aage barhne se pehle line file
        // mein likhi aur flush ho chuki ho (purana sync raasta bhi
        // error par flush karta tha, safety test yehi jaanchta
        // hai). Sirf error rukta hai; info/warn async rehte hain.
        flush();
    }
}
} // namespace urgb
