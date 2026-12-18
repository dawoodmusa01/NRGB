// N/RGB WebView2 shell — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
//
// Middle route chosen by the owner (2026-12-14): the exact existing
// frontend pages (same design, fonts and 3.5 s loading screen —
// zero visual change) hosted in the Windows WebView2 runtime, so
// no Chromium is bundled with the app. This host is own code; the
// WebView2 SDK headers/loader are Microsoft's, vendored under
// cpp/third_party/webview2 with their BSD-3-Clause licence.
//
// Bridge contract is identical to the Electron shell: the page sees
// window.nrgb.* promises (see electron/preload.js), every payload
// is validated in urgb/host_bridge.hpp, and commands go to
// nrgb-backend.exe as line-delimited JSON, one at a time, urgent
// off/restore first. Safety gates live in the backend and are
// unchanged; EXPERIMENTAL drivers still need owner-present +
// experimental opt-in confirmation from the page.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>
#include <wrl.h>

#include <WebView2.h>

#if defined(__MINGW32__)
// MinGW __uuidof emulation needs explicit declarations for the
// interfaces used below (values are the SDK header's own IID_
// constants). MSVC resolves these from __declspec(uuid) instead.
__CRT_UUID_DECL(ICoreWebView2Controller2, 0xc979903e, 0xd4ca, 0x4228, 0x92,
                0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab)
__CRT_UUID_DECL(ICoreWebView2_3, 0xA0D6DF20, 0x3B92, 0x416D, 0xAA, 0x0C,
                0x43, 0x7A, 0x9C, 0x72, 0x78, 0x57)
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee,
                0x6c, 0xc1, 0x4d)
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                0x6c4819f3, 0xc9b7, 0x4260, 0x81, 0x27, 0xc9, 0xf5, 0xbd,
                0xe7, 0xf6, 0x8c)
__CRT_UUID_DECL(ICoreWebView2NavigationCompletedEventHandler, 0xd33a35bf,
                0x1c49, 0x4f98, 0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe,
                0x1c)
__CRT_UUID_DECL(ICoreWebView2NavigationStartingEventHandler, 0x9adbe429,
                0xf36d, 0x432b, 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76,
                0xe3)
__CRT_UUID_DECL(ICoreWebView2NewWindowRequestedEventHandler, 0xd4c185fe,
                0xc81c, 0x4989, 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56,
                0x51)
__CRT_UUID_DECL(ICoreWebView2WebMessageReceivedEventHandler, 0x57213f19,
                0x00e6, 0x49fa, 0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb,
                0xd2)
#endif

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "urgb/host_bridge.hpp"
#include "urgb/json.hpp"

using Microsoft::WRL::ComPtr;

// Minimal COM callback adapter (own code): MinGW's WRL ships ComPtr
// but not the MS SDK's Callback helper, so handlers are wrapped in
// a ref-counted object whose Invoke forwards to the lambda.
template <typename Interface, typename Fn,
          typename Sig = decltype(&Fn::operator())>
class CallbackHandler;

template <typename Interface, typename Fn, typename... Args>
class CallbackHandler<Interface, Fn, HRESULT (Fn::*)(Args...) const>
    : public Interface {
public:
    explicit CallbackHandler(Fn fn) : fn_(std::move(fn)) {}
    virtual ~CallbackHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,
                                             void** object) override {
        if (!object) return E_POINTER;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(Interface)) {
            *object = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(++refs_);
    }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG refs = static_cast<ULONG>(--refs_);
        if (refs == 0) delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
        return fn_(args...);
    }

private:
    std::atomic<long> refs_{1};
    Fn fn_;
};

template <typename Interface, typename Fn>
ComPtr<Interface> makeCallback(Fn fn) {
    return ComPtr<Interface>(
        new CallbackHandler<Interface, Fn>(std::move(fn)));
}
namespace fs = std::filesystem;
namespace hb = urgb::hostbridge;
using urgb::Json;

namespace {

constexpr wchar_t kWindowClass[] = L"NRGBWebView2Host";
constexpr wchar_t kWindowTitle[] = L"N/RGB";
constexpr char kVersion[] = "1.00";
constexpr DWORD kCommandTimeoutMs = 20000;
constexpr DWORD kPingTimeoutMs = 5000;
constexpr size_t kStdoutCap = 1024 * 1024;

HWND g_window = nullptr;
ComPtr<ICoreWebView2Controller> g_controller;
ComPtr<ICoreWebView2> g_webview;
bool g_startHidden = false;
bool g_revealed = false;
hb::Settings g_settings;
std::mutex g_settingsMutex;

// Last lighting the backend confirmed, for sleep/resume replay —
// same semantics as the Electron shell.
struct LastApply {
    bool present = false;
    Json command;
    std::vector<std::string> channels;
};
LastApply g_lastApply;
bool g_lightsOffForSleep = false;
std::vector<std::string> g_sleepOffChannels;
bool g_streamStoppedForSleep = false;
std::mutex g_sleepMutex;

std::wstring utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                   static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(),
                        static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::string wideToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                   static_cast<int>(text.size()), nullptr, 0,
                                   nullptr, nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(),
                        static_cast<int>(text.size()), out.data(), size,
                        nullptr, nullptr);
    return out;
}

fs::path exeDir() {
    wchar_t buffer[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    return fs::path(buffer).parent_path();
}

// Same folder the Electron shell used for settings/profiles
// (%APPDATA%\nrgb), so upgrading shells keeps the owner's data.
fs::path userDataDir() {
    PWSTR roaming = nullptr;
    fs::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr,
                                       &roaming))) {
        dir = fs::path(roaming) / "nrgb";
        CoTaskMemFree(roaming);
    } else {
        dir = exeDir() / "nrgb-data";
    }
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

std::string readFileText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

bool writeFileAtomic(const fs::path& file, const std::string& text) {
    fs::path tmp = file;
    tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << text;
        if (!out.good()) return false;
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if (ec) {
        fs::remove(file, ec);
        ec.clear();
        fs::rename(tmp, file, ec);
    }
    return !ec;
}

// ------------------------------------------------------------------
// Settings
// ------------------------------------------------------------------

struct SettingsResult {
    bool ok = true;
    hb::Settings settings;
    std::string error;
};

SettingsResult loadSettings() {
    SettingsResult result;
    fs::path file = userDataDir() / "nrgb-settings.json";
    std::error_code ec;
    if (!fs::exists(file, ec)) return result;  // fresh install: all OFF
    std::string text = readFileText(file);
    Json parsed;
    std::string parseError;
    if (!Json::parse(text, parsed, parseError)) {
        result.ok = false;
        result.error = "Settings file is corrupt: " + parseError;
        return result;
    }
    result.settings = hb::normalizeSettings(parsed);
    return result;
}

bool saveSettings(const hb::Settings& settings, std::string& error) {
    fs::path file = userDataDir() / "nrgb-settings.json";
    if (!writeFileAtomic(file, hb::settingsToJson(settings).dump(2) + "\n")) {
        error = "Could not save settings: the settings file could not be written";
        return false;
    }
    return true;
}

// Startup login item: HKCU Run key, verified by reading it back.
bool applyLoginItem(bool startup, std::string& error) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0,
                      KEY_SET_VALUE | KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        error = "Windows did not confirm the startup setting";
        return false;
    }
    bool ok = false;
    if (startup) {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring command = L"\"" + std::wstring(exe) + L"\" --hidden";
        ok = RegSetValueExW(key, L"N/RGB", 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(command.c_str()),
                            static_cast<DWORD>((command.size() + 1) *
                                               sizeof(wchar_t))) ==
             ERROR_SUCCESS;
        if (ok) {
            wchar_t readBack[1024] = {};
            DWORD bytes = sizeof(readBack);
            ok = RegQueryValueExW(key, L"N/RGB", nullptr, nullptr,
                                  reinterpret_cast<BYTE*>(readBack),
                                  &bytes) == ERROR_SUCCESS &&
                 command == readBack;
        }
    } else {
        LONG rc = RegDeleteValueW(key, L"N/RGB");
        ok = rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    if (!ok) error = "Windows did not confirm the startup setting";
    return ok;
}

// ------------------------------------------------------------------
// Backend process: nrgb-backend.exe, line JSON over pipes.
// One command at a time, urgent off/restore jump the queue, a
// timeout or oversized line restarts the backend instead of
// desyncing the FIFO. Same contract as the Electron shell.
// ------------------------------------------------------------------

struct BackendJob {
    Json command;
    DWORD timeoutMs = kCommandTimeoutMs;
    bool urgent = false;
    std::function<void(bool, Json, std::string)> done;
};

class Backend {
public:
    void submit(BackendJob job) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (job.urgent) {
                auto it = std::find_if(queue_.begin(), queue_.end(),
                                       [](const BackendJob& queued) {
                                           return !queued.urgent;
                                       });
                queue_.insert(it, std::move(job));
            } else {
                queue_.push_back(std::move(job));
            }
        }
        cv_.notify_one();
        ensureWorker();
    }

    bool running() {
        std::lock_guard<std::mutex> lock(mutex_);
        return process_ != nullptr;
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        cv_.notify_all();
        killProcess();
        if (worker_.joinable()) worker_.join();
    }

private:
    void ensureWorker() {
        std::lock_guard<std::mutex> lock(workerMutex_);
        if (!worker_.joinable()) worker_ = std::thread([this] { run(); });
    }

    bool spawn(std::string& error) {
        fs::path exe = exeDir() / "nrgb-backend.exe";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE childInRead = nullptr, childInWrite = nullptr;
        HANDLE childOutRead = nullptr, childOutWrite = nullptr;
        if (!CreatePipe(&childInRead, &childInWrite, &sa, 0) ||
            !CreatePipe(&childOutRead, &childOutWrite, &sa, 0)) {
            error = "Neuro Engine unavailable: could not create pipes";
            return false;
        }
        SetHandleInformation(childInWrite, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(childOutRead, HANDLE_FLAG_INHERIT, 0);

        // NRGB_DATA_DIR so profiles live beside the settings.
        std::wstring dataDir = userDataDir().wstring();
        SetEnvironmentVariableW(L"NRGB_DATA_DIR", dataDir.c_str());

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = childInRead;
        si.hStdOutput = childOutWrite;
        si.hStdError = childOutWrite;
        PROCESS_INFORMATION pi{};
        std::wstring commandLine = L"\"" + exe.wstring() + L"\"";
        std::wstring cwd = exeDir().wstring();
        BOOL created = CreateProcessW(
            exe.c_str(), commandLine.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi);
        CloseHandle(childInRead);
        CloseHandle(childOutWrite);
        if (!created) {
            CloseHandle(childInWrite);
            CloseHandle(childOutRead);
            error = GetLastError() == ERROR_FILE_NOT_FOUND
                        ? "Neuro Engine unavailable: backend executable not found"
                        : "Neuro Engine unavailable: backend could not be started";
            return false;
        }
        CloseHandle(pi.hThread);
        std::lock_guard<std::mutex> lock(mutex_);
        process_ = pi.hProcess;
        stdin_ = childInWrite;
        stdout_ = childOutRead;
        buffer_.clear();
        return true;
    }

    void killProcess() {
        HANDLE process = nullptr, in = nullptr, out = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            process = process_;
            in = stdin_;
            out = stdout_;
            process_ = nullptr;
            stdin_ = nullptr;
            stdout_ = nullptr;
            buffer_.clear();
        }
        if (in) CloseHandle(in);  // EOF: backend exits on its own
        if (process) {
            if (WaitForSingleObject(process, 1500) == WAIT_TIMEOUT)
                TerminateProcess(process, 1);
            CloseHandle(process);
        }
        if (out) CloseHandle(out);
    }

    // Send one command and wait for its single response line.
    bool rawSend(const Json& command, DWORD timeoutMs, Json& response,
                 std::string& error) {
        HANDLE in = nullptr, out = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            in = stdin_;
            out = stdout_;
        }
        if (!in || !out) {
            error = "Neuro Engine unavailable: process is not running";
            return false;
        }
        std::string line = command.dump() + "\n";
        DWORD written = 0;
        if (!WriteFile(in, line.data(), static_cast<DWORD>(line.size()),
                       &written, nullptr) ||
            written != line.size()) {
            error = "Neuro Engine unavailable: process stopped before answering";
            killProcess();
            return false;
        }
        const auto deadline =
            std::chrono::steady_clock::now() +
            std::chrono::milliseconds(timeoutMs);
        for (;;) {
            size_t newline = buffer_.find('\n');
            if (newline != std::string::npos) {
                std::string responseLine = buffer_.substr(0, newline);
                buffer_.erase(0, newline + 1);
                if (responseLine.empty() ||
                    responseLine.find_first_not_of(" \t\r") ==
                        std::string::npos)
                    continue;
                std::string parseError;
                if (!Json::parse(responseLine, response, parseError)) {
                    continue;  // banner/log line: never desync on it
                }
                return true;
            }
            if (buffer_.size() > kStdoutCap) {
                error = "Neuro Engine sent an oversized response and was restarted";
                killProcess();
                return false;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                const Json* cmd = command.find("cmd");
                error = "Neuro Engine did not answer \"" +
                        (cmd ? cmd->asString() : std::string("command")) +
                        "\" in time";
                killProcess();  // a late reply would desync the FIFO
                return false;
            }
            DWORD available = 0;
            if (!PeekNamedPipe(out, nullptr, 0, nullptr, &available, nullptr)) {
                error = "Neuro Engine stopped unexpectedly";
                killProcess();
                return false;
            }
            if (available == 0) {
                Sleep(5);
                continue;
            }
            char chunk[8192];
            DWORD read = 0;
            if (!ReadFile(out, chunk,
                          std::min<DWORD>(sizeof(chunk), available), &read,
                          nullptr) ||
                read == 0) {
                error = "Neuro Engine stopped unexpectedly";
                killProcess();
                return false;
            }
            buffer_.append(chunk, read);
        }
    }

    bool ensureReady(std::string& error) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (process_) return true;
        }
        if (!spawn(error)) return false;
        Json response;
        Json ping(Json::Object{{"cmd", Json("ping")}});
        if (!rawSend(ping, kPingTimeoutMs, response, error)) return false;
        return true;
    }

    void run() {
        for (;;) {
            BackendJob job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
                if (stopping_ && queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            std::string error;
            Json response;
            bool ok = ensureReady(error) &&
                      rawSend(job.command, job.timeoutMs, response, error);
            if (job.done) job.done(ok, std::move(response), error);
        }
    }

    std::mutex mutex_;
    std::mutex workerMutex_;
    std::condition_variable cv_;
    std::deque<BackendJob> queue_;
    std::thread worker_;
    bool stopping_ = false;
    HANDLE process_ = nullptr;
    HANDLE stdin_ = nullptr;
    HANDLE stdout_ = nullptr;
    std::string buffer_;
};

Backend g_backend;

bool isUrgent(const Json& command) {
    const Json* cmd = command.find("cmd");
    if (!cmd) return false;
    const std::string& name = cmd->asString();
    if (name == "restore" || name == "stream-stop") return true;
    if (name == "apply") {
        const Json* effect = command.find("effect");
        return effect && effect->asString() == "off";
    }
    return false;
}

void sendCommand(Json command,
                 std::function<void(bool, Json, std::string)> done) {
    BackendJob job;
    job.urgent = isUrgent(command);
    job.command = std::move(command);
    job.done = std::move(done);
    g_backend.submit(std::move(job));
}

// ------------------------------------------------------------------
// Sleep/resume replay (same semantics as the Electron shell)
// ------------------------------------------------------------------

void rememberSuccessfulApply(const Json& command,
                             const std::vector<std::string>& applied) {
    if (applied.empty()) return;
    std::lock_guard<std::mutex> lock(g_sleepMutex);
    Json::Object stored = command.asObject();
    stored["channels"] = hb::channelsJson(applied);
    g_lastApply.present = true;
    g_lastApply.command = Json(std::move(stored));
    g_lastApply.channels = applied;
    g_lightsOffForSleep = false;
}

void forgetRestoredChannels(const std::vector<std::string>& restored) {
    std::lock_guard<std::mutex> lock(g_sleepMutex);
    if (!g_lastApply.present) return;
    std::vector<std::string> remaining;
    for (const std::string& channel : g_lastApply.channels) {
        if (std::find(restored.begin(), restored.end(), channel) ==
            restored.end())
            remaining.push_back(channel);
    }
    if (remaining.empty()) {
        g_lastApply.present = false;
        g_lastApply.channels.clear();
        g_lightsOffForSleep = false;
    } else {
        Json::Object stored = g_lastApply.command.asObject();
        stored["channels"] = hb::channelsJson(remaining);
        g_lastApply.command = Json(std::move(stored));
        g_lastApply.channels = remaining;
    }
}

void onSuspend() {
    bool sleepSetting = false;
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        sleepSetting = g_settings.sleep;
    }
    if (!g_backend.running()) return;  // never spawn just for suspend
    if (!sleepSetting) {
        sendCommand(Json(Json::Object{{"cmd", Json("stream-stop")}}),
                    [](bool ok, Json response, std::string) {
                        std::lock_guard<std::mutex> lock(g_sleepMutex);
                        const Json* was = response.find("wasStreaming");
                        g_streamStoppedForSleep =
                            ok && was && was->type() == Json::Type::Bool &&
                            was->asBool();
                    });
        return;
    }
    Json lastCommand;
    std::vector<std::string> lastChannels;
    bool hasLast = false;
    {
        std::lock_guard<std::mutex> lock(g_sleepMutex);
        hasLast = g_lastApply.present;
        lastCommand = g_lastApply.command;
        lastChannels = g_lastApply.channels;
    }
    if (!hasLast) {
        sendCommand(Json(Json::Object{{"cmd", Json("detect")}}),
                    [](bool ok, Json response, std::string) {
                        if (!ok) return;
                        std::vector<std::string> channels;
                        if (const Json* list =
                                response.find("controllableChannels");
                            list && list->isArray()) {
                            for (const Json& entry : list->asArray())
                                if (entry.type() == Json::Type::String)
                                    channels.push_back(entry.asString());
                        }
                        if (channels.empty()) return;
                        {
                            std::lock_guard<std::mutex> lock(g_sleepMutex);
                            g_sleepOffChannels = channels;
                            g_lightsOffForSleep = true;
                        }
                        sendCommand(
                            Json(Json::Object{
                                {"cmd", Json("apply")},
                                {"channels", hb::channelsJson(channels)},
                                {"effect", Json("off")},
                                {"color", Json("#000000")},
                                {"brightness", Json(0)},
                                {"speed", Json(0)}}),
                            [](bool, Json, std::string) {});
                    });
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_sleepMutex);
        g_lightsOffForSleep = true;
    }
    const Json* color = lastCommand.find("color");
    std::string offColor = hb::validColor(color);
    int speed = 0;
    hb::clampPercent(lastCommand.find("speed"), speed);
    sendCommand(Json(Json::Object{
                    {"cmd", Json("apply")},
                    {"channels", hb::channelsJson(lastChannels)},
                    {"effect", Json("off")},
                    {"color", Json(offColor.empty() ? "#000000" : offColor)},
                    {"brightness", Json(0)},
                    {"speed", Json(speed)}}),
                [](bool, Json, std::string) {});
}

void onResume() {
    Json replay;
    bool doReplay = false;
    std::vector<std::string> restoreChannels;
    {
        std::lock_guard<std::mutex> lock(g_sleepMutex);
        if (g_streamStoppedForSleep && g_lastApply.present) {
            g_streamStoppedForSleep = false;
            const Json* effect = g_lastApply.command.find("effect");
            if (!effect || effect->asString() != "off") {
                replay = g_lastApply.command;
                doReplay = true;
            }
        } else {
            g_streamStoppedForSleep = false;
            if (g_lightsOffForSleep && !g_lastApply.present &&
                !g_sleepOffChannels.empty()) {
                g_lightsOffForSleep = false;
                restoreChannels = g_sleepOffChannels;
                g_sleepOffChannels.clear();
            } else if (g_lightsOffForSleep && g_lastApply.present) {
                bool sleepSetting = false;
                {
                    std::lock_guard<std::mutex> settingsLock(g_settingsMutex);
                    sleepSetting = g_settings.sleep;
                }
                g_lightsOffForSleep = false;
                if (sleepSetting) {
                    replay = g_lastApply.command;
                    doReplay = true;
                }
            }
        }
    }
    if (doReplay)
        sendCommand(replay, [](bool, Json, std::string) {});
    if (!restoreChannels.empty()) {
        sendCommand(Json(Json::Object{
                        {"cmd", Json("restore")},
                        {"channels", hb::channelsJson(restoreChannels)}}),
                    [](bool, Json, std::string) {});
    }
}

// ------------------------------------------------------------------
// Update check (same release feed as the Electron shell)
// ------------------------------------------------------------------

Json checkUpdate() {
    Json::Object fail{{"ok", Json(false)}};
    HINTERNET session = WinHttpOpen(L"N/RGB/1.00",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        fail["error"] = Json("Update check failed: network unavailable");
        return Json(std::move(fail));
    }
    HINTERNET connect = WinHttpConnect(session, L"api.github.com",
                                       INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = nullptr;
    if (connect) {
        request = WinHttpOpenRequest(
            connect, L"GET", L"/repos/dawoodmusa01/NRGB/releases/latest",
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);
    }
    std::string body;
    DWORD status = 0;
    bool sent = false;
    if (request) {
        const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";
        sent = WinHttpSendRequest(request, headers, static_cast<DWORD>(-1),
                                  WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
               WinHttpReceiveResponse(request, nullptr);
        if (sent) {
            DWORD statusSize = sizeof(status);
            WinHttpQueryHeaders(request,
                                WINHTTP_QUERY_STATUS_CODE |
                                    WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status,
                                &statusSize, WINHTTP_NO_HEADER_INDEX);
            for (;;) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available) ||
                    available == 0)
                    break;
                std::string chunk(available, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), available,
                                     &read) ||
                    read == 0)
                    break;
                body.append(chunk.data(), read);
                if (body.size() > 1024 * 1024) break;
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    if (!sent || status != 200) {
        fail["error"] = Json("Update check failed (" +
                             std::to_string(status) + ")");
        return Json(std::move(fail));
    }
    Json data;
    std::string parseError;
    if (!Json::parse(body, data, parseError)) {
        fail["error"] = Json("Update check failed: invalid response");
        return Json(std::move(fail));
    }
    std::string latest;
    if (const Json* tag = data.find("tag_name");
        tag && tag->type() == Json::Type::String) {
        latest = tag->asString();
        if (!latest.empty() && latest[0] == 'v') latest.erase(0, 1);
    }
    Json::Object result{{"ok", Json(true)},
                        {"latest", Json(latest)},
                        {"current", Json(kVersion)},
                        {"updateAvailable",
                         Json(!latest.empty() && latest != "1.00" &&
                              latest != "1.0.0")}};
    if (const Json* url = data.find("html_url");
        url && url->type() == Json::Type::String)
        result["url"] = Json(url->asString());
    else
        result["url"] = Json();
    return Json(std::move(result));
}

// ------------------------------------------------------------------
// Bridge dispatch: window.nrgb method -> validated backend command
// ------------------------------------------------------------------

using Reply = std::function<void(Json)>;

Json unavailableDetect(const std::string& error) {
    return Json(Json::Object{
        {"ok", Json(false)},
        {"version", Json(kVersion)},
        {"controllerPresent", Json(false)},
        {"probeOk", Json(false)},
        {"firmware", Json()},
        {"argbChannels", Json(0)},
        {"controllableChannels", hb::channelsJson({})},
        {"headers", Json(Json::Array{})},
        {"motherboard",
         Json(Json::Object{{"present", Json(false)},
                           {"model", Json()},
                           {"status", Json("not-detected")}})},
        {"ram", Json(Json::Array{})},
        {"peripherals", Json(Json::Array{})},
        {"conflict",
         Json(Json::Object{{"safeMode", Json(false)},
                           {"vendorApp", Json()},
                           {"message", Json()},
                           {"warning", Json()}})},
        {"statusMessage",
         Json("Controller not detected \xE2\x80\x94 Neuro Engine unavailable.")},
        {"effects", Json(Json::Array{})},
        {"backendUnavailable", Json(true)},
        {"error", Json(error)}});
}

void passThrough(const std::string& kind, const Json& payload, Reply reply) {
    Json command;
    std::string error;
    if (!hb::buildBackendCommand(kind, payload, command, error)) {
        reply(Json(Json::Object{{"ok", Json(false)},
                                {"appliedChannels", hb::channelsJson({})},
                                {"skippedChannels", hb::channelsJson({})},
                                {"error", Json(error)}}));
        return;
    }
    sendCommand(command, [kind, command, reply](bool ok, Json response,
                                                std::string sendError) {
        if (!ok || !response.isObject()) {
            reply(Json(Json::Object{
                {"ok", Json(false)},
                {"appliedChannels", hb::channelsJson({})},
                {"skippedChannels", hb::channelsJson({})},
                {"error",
                 Json(ok ? "Invalid Neuro Engine response" : sendError)},
                {"backendUnavailable", Json(true)}}));
            return;
        }
        std::vector<std::string> applied;
        Json shaped = hb::shapePassThroughResult(kind, command, response,
                                                 applied);
        const Json* shapedOk = shaped.find("ok");
        if (shapedOk && shapedOk->asBool() && !applied.empty()) {
            if (kind == "custom-apply") {
                rememberSuccessfulApply(command, applied);
            } else if (kind == "profile-apply") {
                // Remember only when the backend echoes the profile.
                if (const Json* profile = response.find("profile");
                    profile && profile->isObject()) {
                    const Json* colors = profile->find("colors");
                    const bool hasColors = colors && colors->isArray() &&
                                           colors->asArray().size() >= 2;
                    Json::Object replayPayload = profile->asObject();
                    replayPayload["channels"] = hb::channelsJson(applied);
                    if (!hasColors) {
                        const Json* name = command.find("name");
                        replayPayload["name"] =
                            Json(name ? name->asString() : "");
                    }
                    Json replayCommand;
                    std::string replayError;
                    if (hb::buildBackendCommand(
                            hasColors ? "custom-apply" : "profile-save",
                            Json(replayPayload), replayCommand,
                            replayError) &&
                        replayCommand.find("cmd") &&
                        replayCommand.find("cmd")->asString() ==
                            "custom-apply") {
                        rememberSuccessfulApply(replayCommand, applied);
                    } else {
                        std::string effect =
                            hb::validEffect(profile->find("effect"));
                        std::string color =
                            hb::validColor(profile->find("color"));
                        if (!effect.empty() && !color.empty()) {
                            int brightness = 0, speed = 0;
                            hb::clampPercent(profile->find("brightness"),
                                             brightness);
                            hb::clampPercent(profile->find("speed"), speed);
                            rememberSuccessfulApply(
                                Json(Json::Object{
                                    {"cmd", Json("apply")},
                                    {"channels", hb::channelsJson(applied)},
                                    {"effect", Json(effect)},
                                    {"color", Json(color)},
                                    {"brightness", Json(brightness)},
                                    {"speed", Json(speed)}}),
                                applied);
                        }
                    }
                }
            }
        }
        reply(std::move(shaped));
    });
}

void dispatchBridge(const std::string& method, const Json& payload,
                    Reply reply) {
    if (method == "getSettings") {
        SettingsResult result = loadSettings();
        {
            std::lock_guard<std::mutex> lock(g_settingsMutex);
            g_settings = result.settings;
        }
        Json::Object out{{"ok", Json(result.ok)},
                         {"settings", hb::settingsToJson(result.settings)}};
        out["error"] = result.error.empty() ? Json() : Json(result.error);
        reply(Json(std::move(out)));
        return;
    }
    if (method == "setSettings") {
        hb::Settings next;
        {
            std::lock_guard<std::mutex> lock(g_settingsMutex);
            next = g_settings;
        }
        hb::Settings before = next;
        std::string error;
        if (!hb::validateSettingsPatch(payload, next, error)) {
            reply(Json(Json::Object{
                {"ok", Json(false)},
                {"settings", hb::settingsToJson(before)},
                {"error", Json(error)}}));
            return;
        }
        const bool startupChanged = next.startup != before.startup;
        std::string saveError;
        bool ok = true;
        if (startupChanged && !applyLoginItem(next.startup, saveError))
            ok = false;
        if (ok && !saveSettings(next, saveError)) {
            ok = false;
            if (startupChanged) {
                std::string ignored;
                applyLoginItem(before.startup, ignored);  // roll back
            }
        }
        if (!ok) {
            reply(Json(Json::Object{
                {"ok", Json(false)},
                {"settings", hb::settingsToJson(before)},
                {"error", Json(saveError)}}));
            return;
        }
        {
            std::lock_guard<std::mutex> lock(g_settingsMutex);
            g_settings = next;
        }
        reply(Json(Json::Object{{"ok", Json(true)},
                                {"settings", hb::settingsToJson(next)},
                                {"error", Json()}}));
        return;
    }
    if (method == "detect") {
        sendCommand(Json(Json::Object{{"cmd", Json("detect")}}),
                    [reply](bool ok, Json response, std::string error) {
                        if (!ok)
                            reply(unavailableDetect(error));
                        else if (!response.isObject())
                            reply(unavailableDetect(
                                "Neuro Engine returned an invalid detect "
                                "response"));
                        else
                            reply(std::move(response));
                    });
        return;
    }
    if (method == "apply") {
        auto fail = [reply](const std::string& error, bool unavailable) {
            Json::Object out{{"ok", Json(false)},
                             {"appliedChannels", hb::channelsJson({})},
                             {"skippedChannels", hb::channelsJson({})},
                             {"error", Json(error)},
                             {"safeMode", Json(false)},
                             {"halted", Json(false)}};
            if (unavailable) out["backendUnavailable"] = Json(true);
            reply(Json(std::move(out)));
        };
        Json command;
        std::vector<std::string> channels;
        std::string error;
        if (!hb::buildApplyCommand(payload, command, channels, error)) {
            fail(error, false);
            return;
        }
        sendCommand(command, [command, channels, reply, fail](
                                 bool ok, Json response,
                                 std::string sendError) {
            if (!ok) {
                fail(sendError, true);
                return;
            }
            if (!response.isObject()) {
                fail("Invalid Neuro Engine response", false);
                return;
            }
            std::vector<std::string> applied;
            Json shaped = hb::shapeApplyResult(response, channels, applied);
            const Json* shapedOk = shaped.find("ok");
            if (shapedOk && shapedOk->asBool())
                rememberSuccessfulApply(command, applied);
            reply(std::move(shaped));
        });
        return;
    }
    if (method == "restore") {
        auto fail = [reply](const std::string& error, bool unavailable) {
            Json::Object out{{"ok", Json(false)},
                             {"restoredChannels", hb::channelsJson({})},
                             {"skippedChannels", hb::channelsJson({})},
                             {"error", Json(error)}};
            if (unavailable) out["backendUnavailable"] = Json(true);
            reply(Json(std::move(out)));
        };
        if (!payload.isObject()) {
            fail("Invalid restore request", false);
            return;
        }
        std::vector<std::string> channels =
            hb::validChannels(payload.find("channels"));
        if (channels.empty()) {
            fail("No valid channels selected", false);
            return;
        }
        Json command(Json::Object{{"cmd", Json("restore")},
                                  {"channels", hb::channelsJson(channels)}});
        sendCommand(command, [channels, reply, fail](bool ok, Json response,
                                                      std::string sendError) {
            if (!ok) {
                fail(sendError, true);
                return;
            }
            if (!response.isObject()) {
                fail("Invalid Neuro Engine response", false);
                return;
            }
            std::vector<std::string> restored;
            Json shaped =
                hb::shapeRestoreResult(response, channels, restored);
            const Json* shapedOk = shaped.find("ok");
            if (shapedOk && shapedOk->asBool())
                forgetRestoredChannels(restored);
            reply(std::move(shaped));
        });
        return;
    }
    if (method == "checkUpdate") {
        std::thread([reply] { reply(checkUpdate()); }).detach();
        return;
    }
    // Remaining methods map 1:1 to backend kinds, as in preload.js.
    static const std::pair<const char*, const char*> kinds[] = {
        {"profileSave", "profile-save"},
        {"profileList", "profile-list"},
        {"profileLoad", "profile-load"},
        {"profileApply", "profile-apply"},
        {"profileDelete", "profile-delete"},
        {"customApply", "custom-apply"},
        {"peripheralApply", "peripheral-apply"},
        {"driverApply", "driver-apply"},
        {"setLedCount", "set-led-count"},
        {"getCapabilities", "getCapabilities"},
        {"getDevices", "getDevices"},
        {"getEffects", "getEffects"},
        {"getStatus", "getStatus"},
        {"getConflicts", "getConflicts"},
        {"releaseOwnership", "releaseOwnership"},
    };
    for (const auto& [name, kind] : kinds) {
        if (method == name) {
            passThrough(kind, payload, reply);
            return;
        }
    }
    reply(Json(Json::Object{{"ok", Json(false)},
                            {"error", Json("Unknown request: " + method)}}));
}

// ------------------------------------------------------------------
// Window + WebView2 host
// ------------------------------------------------------------------

// Injected before page scripts: the exact window.nrgb surface the
// Electron preload exposed, backed by WebView2 web messages.
constexpr wchar_t kBridgeScript[] = LR"JS(
(() => {
  const pending = new Map();
  let nextId = 1;
  window.chrome.webview.addEventListener('message', (event) => {
    const data = event.data;
    if (!data || typeof data.id !== 'number') return;
    const entry = pending.get(data.id);
    if (!entry) return;
    pending.delete(data.id);
    entry(data.result);
  });
  const call = (method) => (payload) => new Promise((resolve) => {
    const id = nextId++;
    pending.set(id, resolve);
    window.chrome.webview.postMessage({ id, method, payload: payload ?? null });
  });
  window.nrgb = {
    detect: call('detect'),
    apply: call('apply'),
    restore: call('restore'),
    getSettings: call('getSettings'),
    setSettings: call('setSettings'),
    profileSave: call('profileSave'),
    profileList: call('profileList'),
    profileLoad: call('profileLoad'),
    profileApply: call('profileApply'),
    profileDelete: call('profileDelete'),
    customApply: call('customApply'),
    peripheralApply: call('peripheralApply'),
    driverApply: call('driverApply'),
    setLedCount: call('setLedCount'),
    checkUpdate: call('checkUpdate'),
    getCapabilities: call('getCapabilities'),
    getDevices: call('getDevices'),
    getEffects: call('getEffects'),
    getStatus: call('getStatus'),
    getConflicts: call('getConflicts'),
    releaseOwnership: call('releaseOwnership'),
  };
})();
)JS";

void revealWindow() {
    if (g_revealed || !g_window) return;
    g_revealed = true;
    if (g_startHidden)
        ShowWindow(g_window, SW_SHOWMINIMIZED);
    else
        ShowWindow(g_window, SW_SHOW);
    UpdateWindow(g_window);
}

void postResult(double id, Json result) {
    // Replies can arrive on the backend worker thread; WebView2
    // calls must happen on the UI thread, so marshal via a window
    // message carrying the serialized reply.
    Json envelope(Json::Object{{"id", Json(id)}, {"result", std::move(result)}});
    auto* text = new std::wstring(utf8ToWide(envelope.dump()));
    if (!PostMessageW(g_window, WM_APP + 1, 0,
                      reinterpret_cast<LPARAM>(text))) {
        delete text;
    }
}

void onWebMessage(const std::wstring& jsonText) {
    Json message;
    std::string error;
    if (!Json::parse(wideToUtf8(jsonText), message, error) ||
        !message.isObject())
        return;
    const Json* idField = message.find("id");
    const Json* methodField = message.find("method");
    if (!idField || idField->type() != Json::Type::Number || !methodField ||
        methodField->type() != Json::Type::String)
        return;
    const double id = idField->asNumber();
    const Json* payload = message.find("payload");
    Json payloadCopy = payload ? *payload : Json();
    dispatchBridge(methodField->asString(), payloadCopy,
                   [id](Json result) { postResult(id, std::move(result)); });
}

void saveWindowBounds() {
    if (!g_window || IsIconic(g_window) || IsZoomed(g_window)) return;
    RECT rect{};
    if (!GetWindowRect(g_window, &rect)) return;
    RECT client{};
    GetClientRect(g_window, &client);
    Json bounds(Json::Object{{"x", Json(static_cast<int>(rect.left))},
                             {"y", Json(static_cast<int>(rect.top))},
                             {"width", Json(static_cast<int>(client.right))},
                             {"height", Json(static_cast<int>(client.bottom))}});
    writeFileAtomic(userDataDir() / "window-bounds.json", bounds.dump());
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    switch (message) {
        case WM_SIZE:
            if (g_controller) {
                RECT bounds{};
                GetClientRect(hwnd, &bounds);
                g_controller->put_Bounds(bounds);
            }
            saveWindowBounds();
            return 0;
        case WM_MOVE:
            saveWindowBounds();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const int workW = work.right - work.left;
            const int workH = work.bottom - work.top;
            RECT frame{0, 0, std::min(980, workW), std::min(640, workH)};
            AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
            info->ptMinTrackSize.x = frame.right - frame.left;
            info->ptMinTrackSize.y = frame.bottom - frame.top;
            return 0;
        }
        case WM_POWERBROADCAST:
            if (wParam == PBT_APMSUSPEND) onSuspend();
            if (wParam == PBT_APMRESUMEAUTOMATIC ||
                wParam == PBT_APMRESUMESUSPEND)
                onResume();
            return TRUE;
        case WM_TIMER:
            if (wParam == 1) {  // reveal fallback, never stay invisible
                KillTimer(hwnd, 1);
                revealWindow();
            }
            return 0;
        case WM_APP + 1: {
            auto* text = reinterpret_cast<std::wstring*>(lParam);
            if (g_webview && text)
                g_webview->PostWebMessageAsJson(text->c_str());
            delete text;
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

using CreateEnvironmentFn = HRESULT(STDAPICALLTYPE*)(
    PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
using GetVersionFn = HRESULT(STDAPICALLTYPE*)(PCWSTR, LPWSTR*);

void fatalError(const std::wstring& message) {
    MessageBoxW(nullptr, message.c_str(), L"N/RGB",
                MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

bool createWebView() {
    fs::path loaderPath = exeDir() / "WebView2Loader.dll";
    HMODULE loader = LoadLibraryW(loaderPath.c_str());
    if (!loader) {
        fatalError(
            L"N/RGB could not start because WebView2Loader.dll is missing "
            L"next to NRGB.exe. Please reinstall N/RGB or restore the "
            L"complete portable folder.");
        return false;
    }
    GetVersionFn getVersion = nullptr;
    CreateEnvironmentFn createEnvironment = nullptr;
    FARPROC versionProc = GetProcAddress(
        loader, "GetAvailableCoreWebView2BrowserVersionString");
    FARPROC createProc =
        GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions");
    std::memcpy(&getVersion, &versionProc, sizeof(getVersion));
    std::memcpy(&createEnvironment, &createProc, sizeof(createEnvironment));
    if (!getVersion || !createEnvironment) {
        fatalError(
            L"N/RGB could not start because the WebView2 loader is "
            L"damaged. Please reinstall N/RGB.");
        return false;
    }
    LPWSTR version = nullptr;
    HRESULT versionResult = getVersion(nullptr, &version);
    if (FAILED(versionResult) || !version) {
        fatalError(
            L"N/RGB needs the Microsoft Edge WebView2 Runtime, which is "
            L"not installed on this PC. Install the free Evergreen "
            L"WebView2 Runtime from Microsoft (search: WebView2 "
            L"Runtime download), then start N/RGB again. No lighting "
            L"settings were changed.");
        return false;
    }
    CoTaskMemFree(version);

    std::wstring userData = (userDataDir() / "webview2").wstring();
    HRESULT result = createEnvironment(
        nullptr, userData.c_str(), nullptr,
        makeCallback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT hr, ICoreWebView2Environment* environment) -> HRESULT {
                if (FAILED(hr) || !environment) {
                    fatalError(
                        L"N/RGB could not create its WebView2 window. "
                        L"Please reinstall the Microsoft Edge WebView2 "
                        L"Runtime, then start N/RGB again.");
                    PostQuitMessage(1);
                    return S_OK;
                }
                environment->CreateCoreWebView2Controller(
                    g_window,
                    makeCallback<
                        ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT hr2,
                           ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(hr2) || !controller) {
                                fatalError(
                                    L"N/RGB could not create its WebView2 "
                                    L"window. Please reinstall the "
                                    L"Microsoft Edge WebView2 Runtime, "
                                    L"then start N/RGB again.");
                                PostQuitMessage(1);
                                return S_OK;
                            }
                            g_controller = controller;
                            g_controller->get_CoreWebView2(&g_webview);
                            // Splash-matching background: never a
                            // grey/white empty screen before paint.
                            COREWEBVIEW2_COLOR background{255, 5, 7, 15};
                            ComPtr<ICoreWebView2Controller2> controller2;
                            if (SUCCEEDED(g_controller.As(&controller2)) &&
                                controller2) {
                                controller2->put_DefaultBackgroundColor(
                                    background);
                            }
                            RECT bounds{};
                            GetClientRect(g_window, &bounds);
                            g_controller->put_Bounds(bounds);

                            ComPtr<ICoreWebView2Settings> settings;
                            if (SUCCEEDED(g_webview->get_Settings(&settings)) &&
                                settings) {
                                settings->put_IsScriptEnabled(TRUE);
                                settings->put_IsWebMessageEnabled(TRUE);
                                settings->put_AreDevToolsEnabled(FALSE);
                                settings->put_IsZoomControlEnabled(FALSE);
                                settings->put_IsStatusBarEnabled(FALSE);
                            }

                            // Serve the exact packaged frontend.
                            ComPtr<ICoreWebView2_3> webview3;
                            if (SUCCEEDED(g_webview.As(&webview3)) &&
                                webview3) {
                                std::wstring uiDir =
                                    (exeDir() / "ui").wstring();
                                webview3->SetVirtualHostNameToFolderMapping(
                                    L"nrgb.local", uiDir.c_str(),
                                    COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                            }

                            EventRegistrationToken token{};
                            g_webview->AddScriptToExecuteOnDocumentCreated(
                                kBridgeScript, nullptr);
                            g_webview->add_WebMessageReceived(
                                makeCallback<
                                    ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2WebMessageReceivedEventArgs*
                                           args) -> HRESULT {
                                        LPWSTR json = nullptr;
                                        if (SUCCEEDED(
                                                args->get_WebMessageAsJson(
                                                    &json)) &&
                                            json) {
                                            onWebMessage(json);
                                            CoTaskMemFree(json);
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &token);
                            g_webview->add_NavigationStarting(
                                makeCallback<
                                    ICoreWebView2NavigationStartingEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2NavigationStartingEventArgs*
                                           args) -> HRESULT {
                                        LPWSTR uri = nullptr;
                                        if (SUCCEEDED(args->get_Uri(&uri)) &&
                                            uri) {
                                            std::wstring url = uri;
                                            CoTaskMemFree(uri);
                                            const std::wstring allowed =
                                                L"https://nrgb.local/";
                                            if (url.rfind(allowed, 0) != 0) {
                                                args->put_Cancel(TRUE);
                                                std::string narrow =
                                                    wideToUtf8(url);
                                                if (hb::isSafeExternalUrl(
                                                        narrow)) {
                                                    ShellExecuteW(
                                                        nullptr, L"open",
                                                        url.c_str(), nullptr,
                                                        nullptr, SW_SHOWNORMAL);
                                                }
                                            }
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &token);
                            g_webview->add_NewWindowRequested(
                                makeCallback<
                                    ICoreWebView2NewWindowRequestedEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2NewWindowRequestedEventArgs*
                                           args) -> HRESULT {
                                        LPWSTR uri = nullptr;
                                        if (SUCCEEDED(args->get_Uri(&uri)) &&
                                            uri) {
                                            std::wstring url = uri;
                                            CoTaskMemFree(uri);
                                            if (hb::isSafeExternalUrl(
                                                    wideToUtf8(url))) {
                                                ShellExecuteW(
                                                    nullptr, L"open",
                                                    url.c_str(), nullptr,
                                                    nullptr, SW_SHOWNORMAL);
                                            }
                                        }
                                        args->put_Handled(TRUE);
                                        return S_OK;
                                    })
                                    .Get(),
                                &token);
                            g_webview->add_NavigationCompleted(
                                makeCallback<
                                    ICoreWebView2NavigationCompletedEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2NavigationCompletedEventArgs*)
                                        -> HRESULT {
                                        // First real paint is the
                                        // splash screen; reveal now.
                                        revealWindow();
                                        return S_OK;
                                    })
                                    .Get(),
                                &token);
                            g_webview->Navigate(
                                L"https://nrgb.local/index.html");
                            return S_OK;
                        })
                        .Get());
                return S_OK;
            })
            .Get());
    if (FAILED(result)) {
        fatalError(
            L"N/RGB could not start the Microsoft Edge WebView2 Runtime. "
            L"Please reinstall the free Evergreen WebView2 Runtime from "
            L"Microsoft, then start N/RGB again.");
        return false;
    }
    return true;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    // One window: a second launch focuses the existing one.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"NRGB-SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(kWindowClass, kWindowTitle)) {
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        return 0;
    }

    g_startHidden = commandLine &&
                    std::wstring(commandLine).find(L"--hidden") !=
                        std::wstring::npos;

    SettingsResult settings = loadSettings();
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        g_settings = settings.settings;
    }
    // Keep the OS login item in step with the saved setting.
    {
        std::string ignored;
        applyLoginItem(settings.settings.startup, ignored);
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kWindowClass;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hbrBackground =
        CreateSolidBrush(RGB(5, 7, 15));  // splash near-black violet
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassW(&windowClass);

    // Designed 1280x800 content area inside the native frame, with
    // saved bounds restored and clamped to the work area.
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int workW = work.right - work.left;
    const int workH = work.bottom - work.top;
    int contentW = 1280, contentH = 800;
    int posX = CW_USEDEFAULT, posY = CW_USEDEFAULT;
    {
        Json bounds;
        std::string error;
        if (Json::parse(readFileText(userDataDir() / "window-bounds.json"),
                        bounds, error) &&
            bounds.isObject()) {
            auto number = [&bounds](const char* key, int fallback) {
                const Json* value = bounds.find(key);
                return value && value->type() == Json::Type::Number
                           ? static_cast<int>(value->asNumber())
                           : fallback;
            };
            contentW = number("width", contentW);
            contentH = number("height", contentH);
            posX = number("x", posX);
            posY = number("y", posY);
        }
    }
    contentW = std::min(std::max(760, contentW), workW);
    contentH = std::min(std::max(520, contentH), workH);
    RECT frame{0, 0, contentW, contentH};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);

    g_window = CreateWindowW(kWindowClass, kWindowTitle,
                             WS_OVERLAPPEDWINDOW, posX, posY,
                             frame.right - frame.left,
                             frame.bottom - frame.top, nullptr, nullptr,
                             instance, nullptr);
    if (!g_window) return 1;
    // Hidden until first paint; fallback timer guarantees reveal.
    SetTimer(g_window, 1, 4000, nullptr);

    if (!createWebView()) return 1;

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    g_backend.stop();
    CoUninitialize();
    return static_cast<int>(message.wParam);
}
