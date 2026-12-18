// Driver activation protocol tests: the detect "drivers" array
// and driver-apply refusals, exercised against the real backend
// process over its line protocol. Every driver-apply request here
// is a refusal case (pending capture, blocked, verified redirect,
// missing confirmations, unknown id), so the test sends zero
// lighting writes on any machine, with or without the hardware.
#include "urgb/json.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name) do { \
    ++checks; \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

static const Json* findDriver(const Json& detect, const std::string& id) {
    const Json* drivers = detect.find("drivers");
    if (!drivers || !drivers->isArray()) return nullptr;
    for (const auto& row : drivers->asArray()) {
        const Json* rowId = row.find("id");
        if (rowId && rowId->asString() == id) return &row;
    }
    return nullptr;
}

static std::string field(const Json* row, const char* key) {
    if (!row) return "";
    const Json* value = row->find(key);
    return value ? value->asString() : "";
}
static bool boolField(const Json* row, const char* key) {
    if (!row) return false;
    const Json* value = row->find(key);
    return value && value->asBool();
}
static double numberField(const Json* row, const char* key) {
    if (!row) return -1;
    const Json* value = row->find(key);
    return value ? value->asNumber(-1) : -1;
}
static bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("FAIL backend path argument missing\n");
        return 1;
    }
    const std::string backend = argv[1];
    const std::vector<std::string> requests = {
        R"({"cmd":"ping"})",
        R"({"cmd":"detect"})",
        R"({"cmd":"driver-apply","driverId":"colorful-board","zoneId":"onboard","effect":"static","color":"#FF0000","ownerPresentConfirmed":true,"experimentalOptIn":true})",
        R"({"cmd":"driver-apply","driverId":"ram","effect":"static","color":"#FF0000","ownerPresentConfirmed":true,"experimentalOptIn":true})",
        R"({"cmd":"driver-apply","driverId":"gpu","effect":"static","color":"#FF0000","ownerPresentConfirmed":true,"experimentalOptIn":true})",
        R"({"cmd":"driver-apply","driverId":"asus-board-lighting","zoneId":"onboard","effect":"static","color":"#FF0000","ownerPresentConfirmed":true,"experimentalOptIn":true})",
        R"({"cmd":"driver-apply","driverId":"msi-board","zoneId":"jrainbow1","effect":"static","color":"#FF0000"})",
        R"({"cmd":"driver-apply","driverId":"nzxt-hue2","zoneId":"main","effect":"static","color":"#FF0000","ownerPresentConfirmed":true})",
        R"({"cmd":"driver-apply","driverId":"no-such-driver","effect":"static","color":"#FF0000","ownerPresentConfirmed":true,"experimentalOptIn":true})",
    };

    const fs::path dir =
        fs::temp_directory_path() / "nrgb-driver-activation-test";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path requestPath = dir / "requests.jsonl";
    const fs::path responsePath = dir / "responses.jsonl";
    {
        std::ofstream out(requestPath);
        for (const auto& request : requests) out << request << "\n";
    }
    const std::string command = "\"" + backend + "\" < \"" +
                                requestPath.string() + "\" > \"" +
                                responsePath.string() + "\"";
    const int rc = std::system(command.c_str());
    CHECK(rc == 0, "backend process exits cleanly");

    std::vector<Json> responses;
    {
        std::ifstream in(responsePath);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            Json parsed;
            std::string error;
            CHECK(Json::parse(line, parsed, error),
                  "every response line is JSON");
            responses.push_back(parsed);
        }
    }
    fs::remove_all(dir, ec);
    CHECK(responses.size() == requests.size(),
          "one response per request, in order");
    if (responses.size() != requests.size()) {
        std::printf("%d checks, %d failures\n", checks, failures);
        return 1;
    }

    // Ping lists the new command.
    bool listsDriverApply = false;
    if (const Json* ops = responses[0].find("operations"))
        for (const auto& op : ops->asArray())
            if (op.asString() == "driver-apply") listsDriverApply = true;
    CHECK(listsDriverApply, "ping operations include driver-apply");

    // Detect drivers array: shape and honest states.
    const Json& detect = responses[1];
    const Json* drivers = detect.find("drivers");
    CHECK(drivers && drivers->isArray() && !drivers->asArray().empty(),
          "detect reports a drivers array");
    if (drivers && drivers->isArray()) {
        for (const auto& row : drivers->asArray()) {
            const std::string id = field(&row, "id");
            CHECK(!id.empty() && !field(&row, "name").empty() &&
                      !field(&row, "family").empty() &&
                      row.find("vid") && row.find("pid") &&
                      row.find("present") && row.find("state") &&
                      row.find("active") && row.find("note") &&
                      row.find("zones") && row.find("zones")->isArray(),
                  "driver row carries the full contract shape");
            const std::string state = field(&row, "state");
            CHECK(boolField(&row, "active") ==
                      (state == "VERIFIED" || state == "EXPERIMENTAL"),
                  "active only for VERIFIED/EXPERIMENTAL drivers");
            if (numberField(&row, "pid") == 0)
                CHECK(!boolField(&row, "present"),
                      "pid 0 is never present");
        }
    }
    const Json* asus = findDriver(detect, "asus-board-lighting");
    CHECK(field(asus, "state") == "VERIFIED" && boolField(asus, "active") &&
              field(asus, "family") == "motherboard",
          "asus-board-lighting is VERIFIED and active");
    for (const char* id :
         {"msi-board", "gigabyte-board", "asrock-board"}) {
        const Json* row = findDriver(detect, id);
        CHECK(field(row, "state") == "EXPERIMENTAL" &&
                  boolField(row, "active") &&
                  field(row, "family") == "motherboard",
              "experimental motherboard family is active");
    }
    const Json* colorful = findDriver(detect, "colorful-board");
    CHECK(field(colorful, "state") == "PENDING CAPTURE" &&
              !boolField(colorful, "active") &&
              !boolField(colorful, "present"),
          "colorful-board is PENDING CAPTURE and inactive");
    for (const char* id : {"nzxt-hue2", "nzxt-fan-controller",
                           "logitech-g203", "logitech-g213",
                           "steelseries-arctis5"}) {
        const Json* row = findDriver(detect, id);
        CHECK(row && field(row, "state") == "EXPERIMENTAL" &&
                  boolField(row, "active") &&
                  field(row, "family") == "device",
              "ported device driver is EXPERIMENTAL and active");
    }
    for (const char* id : {"ram", "gpu"}) {
        const Json* row = findDriver(detect, id);
        CHECK(field(row, "state") == "BLOCKED" &&
                  !boolField(row, "active") &&
                  !boolField(row, "present") &&
                  contains(field(row, "note"), "BLOCKED"),
              "RAM/GPU rows are BLOCKED with a reason");
    }

    // Refusals: ok false, nothing applied, zero packets, reason.
    auto checkRefusal = [](const Json& response, const char* needle,
                           const char* name) {
        const Json* applied = response.find("applied");
        CHECK(!boolField(&response, "ok") && applied &&
                  applied->isArray() && applied->asArray().empty() &&
                  numberField(&response, "packetsSent") == 0 &&
                  contains(field(&response, "message"), needle),
              name);
    };
    checkRefusal(responses[2], "PENDING CAPTURE",
                 "pending-capture driver-apply refuses, zero writes");
    checkRefusal(responses[3], "BLOCKED",
                 "RAM driver-apply refuses, zero writes");
    checkRefusal(responses[4], "BLOCKED",
                 "GPU driver-apply refuses, zero writes");
    checkRefusal(responses[5], "apply command",
                 "VERIFIED motherboard redirects to apply");
    checkRefusal(responses[6], "EXPERIMENTAL",
                 "experimental without confirmations refuses");
    checkRefusal(responses[7], "EXPERIMENTAL",
                 "experimental with one confirmation refuses");
    checkRefusal(responses[8], "Unknown driver",
                 "unknown driver-apply refuses");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
