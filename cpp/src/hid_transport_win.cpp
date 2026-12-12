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
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}

namespace urgb {
namespace {

std::string lastError(const char* what) {
    return std::string(what) + " failed, Win32 error " + std::to_string(GetLastError());
}

class WinHidSession : public IHidSession {
public:
    explicit WinHidSession(HANDLE handle) : handle_(handle) {}
    ~WinHidSession() override { if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_); }

    bool writeReport(const std::vector<uint8_t>& report, std::string& error) override {
        return overlappedIo(true, const_cast<uint8_t*>(report.data()),
                            (DWORD)report.size(), 2000, error) >= 0;
    }
    bool readReport(std::vector<uint8_t>& report, int timeoutMs, std::string& error) override {
        report.assign(65, 0);
        int n = overlappedIo(false, report.data(), (DWORD)report.size(), timeoutMs, error);
        if (n < 0) return false;
        if (n == 0) { error.clear(); return false; }  // timeout, no report
        report.resize((size_t)n);
        return true;
    }
    bool setFeature(const std::vector<uint8_t>& report, std::string& error) override {
        if (!HidD_SetFeature(handle_, const_cast<uint8_t*>(report.data()),
                             (ULONG)report.size())) {
            error = lastError("HidD_SetFeature");
            return false;
        }
        return true;
    }
    bool getFeature(uint8_t reportId, size_t size,
                    std::vector<uint8_t>& report, std::string& error) override {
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
            } else {
                CancelIo(handle_);
                WaitForSingleObject(ov.hEvent, 200);
                if (!write) result = 0;  // read timeout is not an error
                else error = "HID write timed out";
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
            HANDLE h = CreateFileW(wpath.c_str(), 0,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;
            HIDD_ATTRIBUTES attrs{};
            attrs.Size = sizeof(attrs);
            if (HidD_GetAttributes(h, &attrs)) {
                HidDeviceInfo info;
                info.path.assign(wpath.begin(), wpath.end());
                info.vid = attrs.VendorID;
                info.pid = attrs.ProductID;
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
                found.push_back(std::move(info));
            }
            CloseHandle(h);
        }
        SetupDiDestroyDeviceInfoList(devs);
        return found;
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo& info, std::string& error) override {
        std::wstring wpath(info.path.begin(), info.path.end());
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
