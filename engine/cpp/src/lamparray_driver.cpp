// HID LampArray driver: documented standard, descriptor-driven.
// See lamparray_driver.hpp for the clean-room rule and limits.
#include "urgb/lamparray_driver.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

namespace urgb {
namespace la = lamparray;

uint32_t lampArrayScaleChannel(uint32_t value255, uint32_t levelCount) {
    if (levelCount == 0 || value255 == 0) return 0;
    if (value255 > 255) value255 = 255;
    // Round to nearest level; result is within [0, levelCount] by
    // construction, so a device never sees an over-range channel.
    uint64_t scaled =
        (uint64_t)value255 * levelCount + 127;
    return (uint32_t)(scaled / 255);
}

uint32_t lampArrayScaleBrightness(int brightnessPercent,
                                  uint32_t intensityLevelCount) {
    if (intensityLevelCount == 0 || brightnessPercent <= 0) return 0;
    if (brightnessPercent > 100) brightnessPercent = 100;
    uint64_t scaled =
        (uint64_t)brightnessPercent * intensityLevelCount + 50;
    return (uint32_t)(scaled / 100);
}

const HidField* lampArrayFindField(const std::vector<HidField>& fields,
                                   uint16_t usage, int reportId) {
    for (const auto& field : fields) {
        if (field.usagePage != la::kUsagePage || field.usage != usage)
            continue;
        if (reportId >= 0 && field.reportId != (uint8_t)reportId)
            continue;
        return &field;
    }
    return nullptr;
}

namespace {

// Report IDs are the device's choice; identify each report by a
// usage that only that report carries, never by a guessed number.
struct ReportIds {
    int attributes = -1;  // carries LampArrayKind
    int request = -1;     // carries LampId and nothing else we use
    int response = -1;    // carries RedLevelCount
    int range = -1;       // carries LampIdStart
    int control = -1;     // carries AutonomousMode (optional)
};

bool identifyReports(const std::vector<HidField>& fields, ReportIds& ids,
                     std::string& error) {
    auto reportOf = [&](uint16_t usage) {
        const HidField* field = lampArrayFindField(fields, usage);
        return field ? (int)field->reportId : -1;
    };
    ids.attributes = reportOf(la::kUsageLampArrayKind);
    ids.response = reportOf(la::kUsageRedLevelCount);
    ids.range = reportOf(la::kUsageLampIdStart);
    ids.control = reportOf(la::kUsageAutonomousMode);
    // LampId appears in the request, response and multi-update
    // reports. The request report is the one whose fields are
    // LampId alone (no channels, no level counts, no range ids).
    for (const auto& field : fields) {
        if (field.usagePage != la::kUsagePage ||
            field.usage != la::kUsageLampId)
            continue;
        const int reportId = field.reportId;
        if (reportId == ids.response || reportId == ids.range ||
            reportId == ids.attributes)
            continue;
        bool onlyLampId = true;
        for (const auto& other : fields) {
            if (other.reportId != reportId ||
                other.usagePage != la::kUsagePage)
                continue;
            if (other.usage != la::kUsageLampId) onlyLampId = false;
        }
        if (onlyLampId) ids.request = reportId;
    }
    if (ids.attributes < 0 || ids.response < 0 || ids.range < 0 ||
        ids.request < 0) {
        error = "Device exposes a LampArray collection but not the "
                "documented attribute/update reports, so nothing "
                "was sent.";
        return false;
    }
    return true;
}

std::vector<uint8_t> blankReport(const HidDeviceInfo& info, int reportId) {
    std::vector<uint8_t> report(info.featureReportLength, 0);
    if (!report.empty()) report[0] = (uint8_t)reportId;
    return report;
}

}  // namespace

bool LampArrayDriver::hasCollection(uint16_t vid, uint16_t pid) {
    if (!transport_ || vid == 0 || pid == 0) return false;
    try {
        auto enumerated = transport_->enumerateFull();
        return IHidTransport::findUsageIn(enumerated, vid, pid,
                                          la::kUsagePage,
                                          la::kUsageLampArray) != nullptr;
    } catch (...) {
        return false;
    }
}

const char* lampArrayKindCategory(uint32_t kind) {
    switch (kind) {
        case la::kKindKeyboard: return "keyboard";
        case la::kKindMouse: return "mouse";
        case la::kKindHeadset:
        case la::kKindWearable: return "headset";
        case la::kKindPeripheral: return "mousepad";
        default: return "";
    }
}

const char* lampArrayKindName(uint32_t kind) {
    switch (kind) {
        case la::kKindKeyboard: return "keyboard";
        case la::kKindMouse: return "mouse";
        case la::kKindGameController: return "game controller";
        case la::kKindPeripheral: return "peripheral";
        case la::kKindScene: return "scene light";
        case la::kKindNotification: return "notification device";
        case la::kKindChassis: return "chassis device";
        case la::kKindWearable: return "wearable";
        case la::kKindFurniture: return "furniture";
        case la::kKindArt: return "art device";
        case la::kKindHeadset: return "headset";
        case la::kKindMicrophone: return "microphone";
        case la::kKindSpeaker: return "speaker";
        default: return "device";
    }
}

bool LampArrayDriver::readAttributes(uint16_t vid, uint16_t pid,
                                     LampArrayInfo& info,
                                     std::string& error) {
    DeviceRecord device;
    device.vid = vid;
    device.pid = pid;
    device.present = true;
    Opened opened;
    if (!openCollection(device, opened, error)) return false;
    const HidField* kindField =
        lampArrayFindField(opened.fields, la::kUsageLampArrayKind);
    if (!kindField) {
        error = "LampArray attributes report is incomplete, so "
                "nothing was sent.";
        return false;
    }
    const HidField* lampCountField = lampArrayFindField(
        opened.fields, la::kUsageLampCount, kindField->reportId);
    if (!lampCountField) {
        error = "LampArray attributes report is incomplete, so "
                "nothing was sent.";
        return false;
    }
    std::vector<uint8_t> report;
    if (!opened.session->getFeature(kindField->reportId,
                                    opened.info.featureReportLength,
                                    report, error))
        return false;
    if (!opened.session->getFieldValue(report, *lampCountField,
                                       info.lampCount, error) ||
        !opened.session->getFieldValue(report, *kindField, info.kind,
                                       error))
        return false;
    if (info.lampCount == 0 || info.lampCount > la::kMaxLamps) {
        error = "LampArray reported an unusable lamp count (" +
                std::to_string(info.lampCount) +
                "), so nothing was sent.";
        return false;
    }
    info.hasAutonomousMode =
        lampArrayFindField(opened.fields, la::kUsageAutonomousMode) !=
        nullptr;
    return true;
}

bool LampArrayDriver::probe(const DeviceRecord& device,
                            std::string& error) {
    if (!device.present) {
        error = "Device is not present, so nothing was sent.";
        return false;
    }
    if (!hasCollection(device.vid, device.pid)) {
        error = "This device does not expose a HID LampArray "
                "(Windows Dynamic Lighting) collection, so the "
                "vendor app is still required for it.";
        return false;
    }
    return true;
}

bool LampArrayDriver::openCollection(const DeviceRecord& device,
                                     Opened& out, std::string& error) {
    if (!transport_) {
        error = "HID transport is not available on this platform, "
                "so nothing was sent.";
        return false;
    }
    std::vector<HidDeviceInfo> enumerated;
    try {
        enumerated = transport_->enumerateFull();
    } catch (...) {
        error = "HID enumeration failed, so nothing was sent.";
        return false;
    }
    const HidDeviceInfo* found = IHidTransport::findUsageIn(
        enumerated, device.vid, device.pid, la::kUsagePage,
        la::kUsageLampArray);
    if (!found) {
        error = "This device does not expose a HID LampArray "
                "(Windows Dynamic Lighting) collection, so the "
                "vendor app is still required for it.";
        return false;
    }
    out.info = *found;
    if (out.info.featureReportLength == 0 ||
        out.info.featureReportLength > 4096) {
        error = "LampArray feature report length is not usable, so "
                "nothing was sent.";
        return false;
    }
    out.session = transport_->open(out.info, error);
    if (!out.session) return false;
    out.fields = out.session->featureFields();
    if (out.fields.empty()) {
        error = "The LampArray report descriptor could not be "
                "read, so nothing was sent.";
        return false;
    }
    return true;
}

bool LampArrayDriver::readInfo(Opened& opened, LampArrayInfo& info,
                               std::string& error) {
    ReportIds ids;
    if (!identifyReports(opened.fields, ids, error)) return false;
    const HidField* lampCountField =
        lampArrayFindField(opened.fields, la::kUsageLampCount,
                           ids.attributes);
    const HidField* kindField =
        lampArrayFindField(opened.fields, la::kUsageLampArrayKind,
                           ids.attributes);
    if (!lampCountField || !kindField) {
        error = "LampArray attributes report is incomplete, so "
                "nothing was sent.";
        return false;
    }
    std::vector<uint8_t> report;
    if (!opened.session->getFeature((uint8_t)ids.attributes,
                                    opened.info.featureReportLength,
                                    report, error))
        return false;
    if (!opened.session->getFieldValue(report, *lampCountField,
                                       info.lampCount, error) ||
        !opened.session->getFieldValue(report, *kindField, info.kind,
                                       error))
        return false;
    if (const HidField* interval = lampArrayFindField(
            opened.fields, la::kUsageMinUpdateInterval,
            ids.attributes)) {
        // Optional to read; a failure here does not block a single
        // static update, it only limits streaming rate.
        opened.session->getFieldValue(report, *interval,
                                      info.minUpdateIntervalUs, error);
        error.clear();
    }
    if (info.lampCount == 0 || info.lampCount > la::kMaxLamps) {
        error = "LampArray reported an unusable lamp count (" +
                std::to_string(info.lampCount) +
                "), so nothing was sent.";
        return false;
    }
    info.hasAutonomousMode =
        lampArrayFindField(opened.fields, la::kUsageAutonomousMode,
                           ids.control) != nullptr;

    // Har lamp ke level counts: range update ek hi RGBI sab lamps
    // par lagata hai aur device poora report ignore kar deta hai
    // agar koi channel kisi lamp ke level count se barh jaye.
    // Is liye sab se kam counts hi mehfooz had hain.
    const HidField* requestLampId =
        lampArrayFindField(opened.fields, la::kUsageLampId, ids.request);
    const HidField* responseLampId =
        lampArrayFindField(opened.fields, la::kUsageLampId, ids.response);
    const HidField* redLevels = lampArrayFindField(
        opened.fields, la::kUsageRedLevelCount, ids.response);
    const HidField* greenLevels = lampArrayFindField(
        opened.fields, la::kUsageGreenLevelCount, ids.response);
    const HidField* blueLevels = lampArrayFindField(
        opened.fields, la::kUsageBlueLevelCount, ids.response);
    const HidField* intensityLevels = lampArrayFindField(
        opened.fields, la::kUsageIntensityLevelCount, ids.response);
    const HidField* programmable = lampArrayFindField(
        opened.fields, la::kUsageIsProgrammable, ids.response);
    if (!requestLampId || !responseLampId || !redLevels ||
        !greenLevels || !blueLevels || !intensityLevels ||
        !programmable) {
        error = "Lamp attributes report is incomplete, so nothing "
                "was sent.";
        return false;
    }
    bool firstLamp = true;
    for (uint32_t lamp = 0; lamp < info.lampCount; ++lamp) {
        auto request = blankReport(opened.info, ids.request);
        if (!opened.session->setFieldValue(request, *requestLampId,
                                           lamp, error) ||
            !opened.session->setFeature(request, error))
            return false;
        std::vector<uint8_t> response;
        if (!opened.session->getFeature(
                (uint8_t)ids.response, opened.info.featureReportLength,
                response, error))
            return false;
        uint32_t seenLamp = 0, red = 0, green = 0, blue = 0,
                 intensity = 0, isProgrammable = 0;
        if (!opened.session->getFieldValue(response, *responseLampId,
                                           seenLamp, error) ||
            !opened.session->getFieldValue(response, *redLevels, red,
                                           error) ||
            !opened.session->getFieldValue(response, *greenLevels,
                                           green, error) ||
            !opened.session->getFieldValue(response, *blueLevels, blue,
                                           error) ||
            !opened.session->getFieldValue(response, *intensityLevels,
                                           intensity, error) ||
            !opened.session->getFieldValue(response, *programmable,
                                           isProgrammable, error))
            return false;
        if (seenLamp != lamp) {
            error = "LampArray answered for the wrong lamp, so "
                    "nothing was sent.";
            return false;
        }
        if (firstLamp) {
            info.intensityLevels = intensity;
            firstLamp = false;
        } else {
            info.intensityLevels =
                std::min(info.intensityLevels, intensity);
        }
        if (isProgrammable != 0) {
            if (!info.anyProgrammable) {
                info.redLevels = red;
                info.greenLevels = green;
                info.blueLevels = blue;
                info.anyProgrammable = true;
            } else {
                info.redLevels = std::min(info.redLevels, red);
                info.greenLevels = std::min(info.greenLevels, green);
                info.blueLevels = std::min(info.blueLevels, blue);
            }
        }
    }
    return true;
}

bool LampArrayDriver::setAutonomous(Opened& opened, bool enabled,
                                    std::string& error) {
    ReportIds ids;
    if (!identifyReports(opened.fields, ids, error)) return false;
    const HidField* field = lampArrayFindField(
        opened.fields, la::kUsageAutonomousMode, ids.control);
    if (!field) {
        error = "This LampArray device has no autonomous mode to "
                "hand control back to.";
        return false;
    }
    auto report = blankReport(opened.info, ids.control);
    if (!opened.session->setFieldValue(report, *field,
                                       enabled ? 1u : 0u, error))
        return false;
    return opened.session->setFeature(report, error);
}

bool LampArrayDriver::apply(const DeviceRecord& device,
                            const EffectSettings& settings,
                            std::string& error) {
    const bool off = settings.effect == "off" ||
                     settings.effect == "none";
    if (!off && settings.effect != "static") {
        error = "HID LampArray path implements static/off only, so "
                "nothing was sent.";
        return false;
    }
    if (settings.brightness < 0 || settings.brightness > 100) {
        error = "Brightness must be 0-100, so nothing was sent.";
        return false;
    }
    Opened opened;
    if (!openCollection(device, opened, error)) return false;
    LampArrayInfo info;
    if (!readInfo(opened, info, error)) return false;
    if (!info.anyProgrammable && info.intensityLevels <= 1) {
        error = "This LampArray device has no programmable lamps, "
                "so nothing was sent.";
        return false;
    }

    ReportIds ids;
    if (!identifyReports(opened.fields, ids, error)) return false;
    const HidField* flags =
        lampArrayFindField(opened.fields, la::kUsageUpdateFlags,
                           ids.range);
    const HidField* start =
        lampArrayFindField(opened.fields, la::kUsageLampIdStart,
                           ids.range);
    const HidField* end =
        lampArrayFindField(opened.fields, la::kUsageLampIdEnd, ids.range);
    const HidField* red =
        lampArrayFindField(opened.fields, la::kUsageRedChannel,
                           ids.range);
    const HidField* green =
        lampArrayFindField(opened.fields, la::kUsageGreenChannel,
                           ids.range);
    const HidField* blue =
        lampArrayFindField(opened.fields, la::kUsageBlueChannel,
                           ids.range);
    const HidField* intensity = lampArrayFindField(
        opened.fields, la::kUsageIntensityChannel, ids.range);
    if (!flags || !start || !end || !red || !green || !blue ||
        !intensity) {
        error = "LampRangeUpdate report is incomplete, so nothing "
                "was sent.";
        return false;
    }

    uint32_t redValue = 0, greenValue = 0, blueValue = 0,
             intensityValue = 0;
    if (!off) {
        if (info.anyProgrammable) {
            redValue =
                lampArrayScaleChannel(settings.color.r, info.redLevels);
            greenValue = lampArrayScaleChannel(settings.color.g,
                                               info.greenLevels);
            blueValue =
                lampArrayScaleChannel(settings.color.b, info.blueLevels);
        }
        intensityValue = lampArrayScaleBrightness(
            settings.brightness, info.intensityLevels);
    }

    bool autonomousDisabled = false;
    if (info.hasAutonomousMode) {
        if (!setAutonomous(opened, false, error)) return false;
        autonomousDisabled = true;
        // Spec: host MinUpdateInterval ka intezaar kare pehle
        // update se pehle. Cap lazmi hai taake ajeeb descriptor
        // app ko latka na de.
        if (info.minUpdateIntervalUs > 0)
            std::this_thread::sleep_for(std::chrono::microseconds(
                std::min<uint32_t>(info.minUpdateIntervalUs, 200000)));
    }
    auto fail = [&](const std::string& message) {
        if (autonomousDisabled) {
            std::string ignored;
            setAutonomous(opened, true, ignored);
        }
        error = message;
        return false;
    };
    auto report = blankReport(opened.info, ids.range);
    if (!opened.session->setFieldValue(report, *flags,
                                       la::kFlagUpdateComplete, error) ||
        !opened.session->setFieldValue(report, *start, 0, error) ||
        !opened.session->setFieldValue(report, *end,
                                       info.lampCount - 1, error) ||
        !opened.session->setFieldValue(report, *red, redValue, error) ||
        !opened.session->setFieldValue(report, *green, greenValue,
                                       error) ||
        !opened.session->setFieldValue(report, *blue, blueValue,
                                       error) ||
        !opened.session->setFieldValue(report, *intensity,
                                       intensityValue, error))
        return fail(error);
    if (!opened.session->setFeature(report, error)) return fail(error);
    return true;
}

bool LampArrayDriver::restore(const DeviceRecord& device,
                              std::string& error) {
    Opened opened;
    if (!openCollection(device, opened, error)) return false;
    return setAutonomous(opened, true, error);
}

}  // namespace urgb
