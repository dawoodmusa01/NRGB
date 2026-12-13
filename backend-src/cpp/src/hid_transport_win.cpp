// Native Windows HID transport (SetupAPI + hid.dll). Compiled on every
// platform; the Windows code is guarded so Linux build machines still
// build and unit-test the core with mock transports.
#include "urgb/hid_transport.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <setupapi.h>
#include <cwctype>
#include <cstdlib>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}

namespace urgb {
namespace {

std::string lastError(const char* what) {
    return std::string(what) + " failed, Win32 error " + std::to_string(GetLastError());
}

// Device path wide <-> UTF-8. Purana char-by-char cast non-ASCII path
// ko kharab kar deta tha, phir open ghalat device par ja sakta tha.
std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(),
                                nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), n,
                        nullptr, nullptr);
    return out;
}
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(),
                                nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

class WinHidSession : public IHidSession {
public:
    explicit WinHidSession(HANDLE handle) : handle_(handle) {}
    ~WinHidSession() override { if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_); }

    bool writeReport(const std::vector<uint8_t>& report, std::string& error) override {
        if (report.empty() || report.size() > 4096) {
            error = "HID report size durust nahi";
            return false;
        }
        int n = overlappedIo(true, const_cast<uint8_t*>(report.data()),
                             (DWORD)report.size(), 2000, error);
        // Aadha write kamyabi nahi hai: poora report gaya ho tab hi true.
        if (n >= 0 && n != (int)report.size()) {
            error = "HID write aadha gaya (" + std::to_string(n) + "/" +
                    std::to_string(report.size()) + " bytes)";
            return false;
        }
        return n >= 0;
    }
    bool readReport(std::vector<uint8_t>& report, int timeoutMs, std::string& error) override {
        if (timeoutMs < 0) timeoutMs = 0;
        if (timeoutMs > 10000) timeoutMs = 10000;
        report.assign(65, 0);
        int n = overlappedIo(false, report.data(), (DWORD)report.size(), timeoutMs, error);
        if (n < 0) return false;
        if (n == 0) { error.clear(); return false; }  // timeout, no report
        report.resize((size_t)n);
        return true;
    }
    bool setFeature(const std::vector<uint8_t>& report, std::string& error) override {
        if (report.empty() || report.size() > 4096) {
            error = "HID feature report size durust nahi";
            return false;
        }
        if (!HidD_SetFeature(handle_, const_cast<uint8_t*>(report.data()),
                             (ULONG)report.size())) {
            error = lastError("HidD_SetFeature");
            return false;
        }
        return true;
    }
    bool getFeature(uint8_t reportId, size_t size,
                    std::vector<uint8_t>& report, std::string& error) override {
        if (size == 0 || size > 4096) {
            error = "HID feature report size durust nahi";
            return false;
        }
        report.assign(size, 0);
        if (!report.empty()) report[0] = reportId;
        if (!HidD_GetFeature(handle_, report.data(), (ULONG)report.size())) {
            error = lastError("HidD_GetFeature");
            return false;
        }
        return true;
    }
private:
    // Returns bytes transferred, 0 on read timeout, -1 on error.
    int overlappedIo(bool write, uint8_t* buffer, DWORD size, int timeoutMs,
                     std::string& error) {
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ov.hEvent) { error = lastError("CreateEvent"); return -1; }
        DWORD transferred = 0;
        BOOL ok = write ? WriteFile(handle_, buffer, size, &transferred, &ov)
                        : ReadFile(handle_, buffer, size, &transferred, &ov);
        int result = -1;
        if (ok) {
            result = (int)transferred;
        } else if (GetLastError() == ERROR_IO_PENDING) {
            DWORD wait = WaitForSingleObject(ov.hEvent, (DWORD)timeoutMs);
            if (wait == WAIT_OBJECT_0) {
                if (GetOverlappedResult(handle_, &ov, &transferred, FALSE))
                    result = (int)transferred;
                else
                    error = lastError("GetOverlappedResult");
            } else if (wait == WAIT_TIMEOUT) {
                // Sirf yehi operation cancel karo (CancelIo poore
                // handle ki saari IO maar deta tha) aur us ke khatam
                // honay ka intezaar lazmi hai: OVERLAPPED stack par
                // hai, pending IO ke saath function se nikalna
                // use-after-free hai.
                CancelIoEx(handle_, &ov);
                DWORD done = 0;
                GetOverlappedResult(handle_, &ov, &done, TRUE);
                if (!write) result = 0;  // read timeout is not an error
                else error = "HID write timed out";
            } else {
                error = lastError("WaitForSingleObject");
                CancelIoEx(handle_, &ov);
                DWORD done = 0;
                GetOverlappedResult(handle_, &ov, &done, TRUE);
            }
        } else {
            error = lastError(write ? "WriteFile" : "ReadFile");
        }
        CloseHandle(ov.hEvent);
        return result;
    }
    HANDLE handle_;
};

class WinHidTransport : public IHidTransport {
public:
    std::vector<HidDeviceInfo> enumerate() override {
        std::vector<HidDeviceInfo> found;
        GUID guid;
        HidD_GetHidGuid(&guid);
        HDEVINFO devs = SetupDiGetClassDevsW(&guid, nullptr, nullptr,
                                             DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (devs == INVALID_HANDLE_VALUE) return found;
        for (DWORD i = 0;; ++i) {
            SP_DEVICE_INTERFACE_DATA iface{};
            iface.cbSize = sizeof(iface);
            if (!SetupDiEnumDeviceInterfaces(devs, nullptr, &guid, i, &iface)) break;
            DWORD needed = 0;
            SetupDiGetDeviceInterfaceDetailW(devs, &iface, nullptr, 0, &needed, nullptr);
            if (needed == 0) continue;
            std::vector<uint8_t> buffer(needed);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(devs, &iface, detail, needed,
                                                  nullptr, nullptr))
                continue;
            std::wstring wpath = detail->DevicePath;
            // VID/PID device path mein bhi hote hain
            // (\\?\hid#vid_0b05&pid_19af#...). Kuch collections
            // (keyboard/mouse, kabhi vendor bhi) CreateFile ya
            // HidD_GetAttributes par fail ho jati hain; pehle woh
            // device enumeration se bilkul ghayab ho jata tha aur
            // screen par "Not detected" aata tha. Ab path se
            // pehchan fallback hai; usage na mile to 0 rehta hai
            // aur identity probe hi asal tasdeeq karta hai.
            auto pathId = [&wpath](const wchar_t* key) -> uint16_t {
                std::wstring lower = wpath;
                for (auto& ch : lower) ch = (wchar_t)towlower(ch);
                size_t pos = lower.find(key);
                if (pos == std::wstring::npos) return 0;
                return (uint16_t)wcstoul(lower.c_str() + pos + 4,
                                         nullptr, 16);
            };
            HidDeviceInfo info;
            info.path = wideToUtf8(wpath);
            info.vid = pathId(L"vid_");
            info.pid = pathId(L"pid_");
            HANDLE h = CreateFileW(wpath.c_str(), 0,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                HIDD_ATTRIBUTES attrs{};
                attrs.Size = sizeof(attrs);
                if (HidD_GetAttributes(h, &attrs)) {
                    info.vid = attrs.VendorID;
                    info.pid = attrs.ProductID;
                }
                PHIDP_PREPARSED_DATA preparsed = nullptr;
                if (HidD_GetPreparsedData(h, &preparsed)) {
                    HIDP_CAPS caps{};
                    if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                        info.usagePage = caps.UsagePage;
                        info.usage = caps.Usage;
                        info.inputReportLength = caps.InputReportByteLength;
                        info.outputReportLength = caps.OutputReportByteLength;
                        info.featureReportLength = caps.FeatureReportByteLength;
                    }
                    HidD_FreePreparsedData(preparsed);
                }
                CloseHandle(h);
            }
            if (info.vid != 0 || info.pid != 0)
                found.push_back(std::move(info));
        }
        SetupDiDestroyDeviceInfoList(devs);
        return found;
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo& info, std::string& error) override {
        std::wstring wpath = utf8ToWide(info.path);
        HANDLE h = CreateFileW(wpath.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            error = lastError("CreateFile(HID)");
            return nullptr;
        }
        return std::make_unique<WinHidSession>(h);
    }
};

} // namespace

std::shared_ptr<IHidTransport> createPlatformHidTransport() {
    return std::make_shared<WinHidTransport>();
}

} // namespace urgb

#else  // !_WIN32

namespace urgb {
// No native HID backend on this build machine. Returning nullptr is the
// honest state: detection reports unknown, nothing is faked.
std::shared_ptr<IHidTransport> createPlatformHidTransport() { return nullptr; }
} // namespace urgb

#endif
