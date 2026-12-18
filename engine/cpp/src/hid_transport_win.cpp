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
    WinHidSession(HANDLE handle, PHIDP_PREPARSED_DATA preparsed)
        : handle_(handle), preparsed_(preparsed) {}
    ~WinHidSession() override {
        if (preparsed_) HidD_FreePreparsedData(preparsed_);
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
    }

    // Feature value fields from the device's own descriptor via
    // HidP. Range usages expand to one entry per usage (capped, so
    // a hostile descriptor cannot make this list unbounded).
    std::vector<HidField> featureFields() override {
        std::vector<HidField> out;
        if (!preparsed_) return out;
        HIDP_CAPS caps{};
        if (HidP_GetCaps(preparsed_, &caps) != HIDP_STATUS_SUCCESS)
            return out;
        USHORT count = caps.NumberFeatureValueCaps;
        if (count == 0 || count > 4096) return out;
        std::vector<HIDP_VALUE_CAPS> valueCaps(count);
        if (HidP_GetValueCaps(HidP_Feature, valueCaps.data(), &count,
                              preparsed_) != HIDP_STATUS_SUCCESS)
            return out;
        for (USHORT i = 0; i < count && out.size() < 8192; ++i) {
            const auto& vc = valueCaps[i];
            const uint32_t first = vc.IsRange ? vc.Range.UsageMin
                                              : vc.NotRange.Usage;
            const uint32_t last = vc.IsRange ? vc.Range.UsageMax : first;
            if (last < first || last - first > 1024) continue;
            for (uint32_t usage = first; usage <= last; ++usage) {
                HidField field;
                field.usagePage = vc.UsagePage;
                field.usage = (uint16_t)usage;
                field.reportId = vc.ReportID;
                field.linkCollection = vc.LinkCollection;
                field.bitSize = vc.BitSize;
                field.reportCount = vc.ReportCount;
                field.logicalMin = vc.LogicalMin;
                field.logicalMax = vc.LogicalMax;
                out.push_back(field);
            }
        }
        return out;
    }
    bool setFieldValue(std::vector<uint8_t>& report, const HidField& field,
                       uint32_t value, std::string& error) override {
        if (!preparsed_ || report.empty() || report.size() > 4096 ||
            report[0] != field.reportId) {
            error = "HID field write refused: report does not match "
                    "the descriptor field";
            return false;
        }
        NTSTATUS status = HidP_SetUsageValue(
            HidP_Feature, field.usagePage, field.linkCollection,
            field.usage, value, preparsed_,
            reinterpret_cast<PCHAR>(report.data()), (ULONG)report.size());
        if (status != HIDP_STATUS_SUCCESS) {
            error = "HidP_SetUsageValue failed for usage " +
                    std::to_string(field.usage);
            return false;
        }
        return true;
    }
    bool getFieldValue(const std::vector<uint8_t>& report,
                       const HidField& field, uint32_t& value,
                       std::string& error) override {
        if (!preparsed_ || report.empty() || report.size() > 4096 ||
            report[0] != field.reportId) {
            error = "HID field read refused: report does not match "
                    "the descriptor field";
            return false;
        }
        ULONG raw = 0;
        NTSTATUS status = HidP_GetUsageValue(
            HidP_Feature, field.usagePage, field.linkCollection,
            field.usage, &raw, preparsed_,
            reinterpret_cast<PCHAR>(const_cast<uint8_t*>(report.data())),
            (ULONG)report.size());
        if (status != HIDP_STATUS_SUCCESS) {
            error = "HidP_GetUsageValue failed for usage " +
                    std::to_string(field.usage);
            return false;
        }
        value = raw;
        return true;
    }

    bool writeReport(const std::vector<uint8_t>& report, std::string& error) override {
        return writeReport(std::span<const uint8_t>(report), error);
    }
    bool writeReport(std::span<const uint8_t> report, std::string& error) override {
        if (report.empty() || report.size() > 4096) {
            error = "HID report size is not valid";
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
            error = "HID feature report size is not valid";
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
            error = "HID feature report size is not valid";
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
    PHIDP_PREPARSED_DATA preparsed_ = nullptr;
};

// Vendor IDs whose HID collections may carry lighting control or
// identification this app acts on (identification catalogue families
// plus motherboard/peripheral families). Fast enumeration resolves
// usage/report lengths only for these; every other interface is
// still listed by VID/PID from its path, just not opened.
// enumerateFull() resolves everything (LampArray discovery).
bool isCandidateVid(uint16_t vid) {
    static constexpr uint16_t kCandidateVids[] = {0x03F0, 0x0416, 0x041E, 0x043E, 0x046D, 0x048D, 0x04D9, 0x04F2, 0x054C, 0x05AC, 0x060B, 0x0738, 0x0951, 0x09DA, 0x0B05, 0x0CF2, 0x0DB0, 0x0E6F, 0x0FD9, 0x1038, 0x1044, 0x1209, 0x12CF, 0x1462, 0x1532, 0x1770, 0x187C, 0x1956, 0x1A86, 0x1B1C, 0x1E71, 0x22D4, 0x2486, 0x2516, 0x258A, 0x25A7, 0x264A, 0x26CE, 0x30FA, 0x3311, 0x3402, 0x3434, 0x3938};
    for (uint16_t candidate : kCandidateVids)
        if (candidate == vid) return true;
    return false;
}

class WinHidTransport : public IHidTransport {
public:
    std::vector<HidDeviceInfo> enumerate() override {
        return enumerateImpl(false);
    }
    std::vector<HidDeviceInfo> enumerateFull() override {
        return enumerateImpl(true);
    }

private:
    std::vector<HidDeviceInfo> enumerateImpl(bool full) {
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
            HidDeviceInfo info;
            info.path = wideToUtf8(wpath);
            // VID/PID from the path first (\\?\hid#vid_0b05&pid_19af#...):
            // no handle needed for identity. Handles (and the
            // preparsed-data/caps calls behind them) are opened only
            // for candidate vendors, for a full scan, or when the
            // path format is unexpected (fallback: never lose a
            // device because its path looked odd). Some collections
            // fail CreateFile/GetAttributes; path identity keeps
            // them enumerated instead of vanishing as "Not detected".
            auto pathId = parseHidPathVidPid(info.path);
            if (pathId) {
                info.vid = pathId->first;
                info.pid = pathId->second;
            }
            const bool resolveCaps =
                full || !pathId || isCandidateVid(info.vid);
            HANDLE h = resolveCaps
                           ? CreateFileW(wpath.c_str(), 0,
                                         FILE_SHARE_READ |
                                             FILE_SHARE_WRITE,
                                         nullptr, OPEN_EXISTING, 0,
                                         nullptr)
                           : INVALID_HANDLE_VALUE;
            if (h != INVALID_HANDLE_VALUE) {
                if (!pathId) {
                    HIDD_ATTRIBUTES attrs{};
                    attrs.Size = sizeof(attrs);
                    if (HidD_GetAttributes(h, &attrs)) {
                        info.vid = attrs.VendorID;
                        info.pid = attrs.ProductID;
                    }
                }
                PHIDP_PREPARSED_DATA preparsed = nullptr;
                if (HidD_GetPreparsedData(h, &preparsed)) {
                    HIDP_CAPS caps{};
                    if (HidP_GetCaps(preparsed, &caps) ==
                        HIDP_STATUS_SUCCESS) {
                        info.usagePage = caps.UsagePage;
                        info.usage = caps.Usage;
                        info.inputReportLength =
                            caps.InputReportByteLength;
                        info.outputReportLength =
                            caps.OutputReportByteLength;
                        info.featureReportLength =
                            caps.FeatureReportByteLength;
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
public:
    std::unique_ptr<IHidSession> open(const HidDeviceInfo& info, std::string& error) override {
        std::wstring wpath = utf8ToWide(info.path);
        HANDLE h = CreateFileW(wpath.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            error = lastError("CreateFile(HID)");
            return nullptr;
        }
        // Preparsed descriptor data stays with the session so field
        // access (LampArray) uses the device's real layout. Absence
        // is not fatal here: field access then refuses cleanly.
        PHIDP_PREPARSED_DATA preparsed = nullptr;
        HidD_GetPreparsedData(h, &preparsed);
        return std::make_unique<WinHidSession>(h, preparsed);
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
