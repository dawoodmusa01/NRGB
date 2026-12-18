// N/RGB Host Bridge Tests — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
//
// The WebView2 shell must validate and shape results exactly like
// the Electron shell it replaces: malformed payloads never reach
// the backend, and ok:true without a confirmed channel/driver is
// a failure, never a false success.

#include "urgb/host_bridge.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace {

urgb::Json parse(const std::string& text) {
    urgb::Json value;
    std::string error;
    const bool ok = urgb::Json::parse(text, value, error);
    assert(ok);
    return value;
}

bool fieldBool(const urgb::Json& value, const char* key) {
    const urgb::Json* field = value.find(key);
    return field && field->type() == urgb::Json::Type::Bool && field->asBool();
}

std::string fieldString(const urgb::Json& value, const char* key) {
    const urgb::Json* field = value.find(key);
    return field && field->type() == urgb::Json::Type::String
               ? field->asString()
               : "";
}

}  // namespace

int main() {
    using namespace urgb::hostbridge;

    // Settings: known boolean keys only.
    {
        Settings next;
        std::string error;
        assert(validateSettingsPatch(parse(R"({"sleep":true})"), next, error));
        assert(next.sleep && !next.startup);
        assert(!validateSettingsPatch(parse(R"({"bogus":true})"), next, error));
        assert(!validateSettingsPatch(parse(R"({"sleep":"yes"})"), next, error));
        assert(!validateSettingsPatch(parse(R"({})"), next, error));
        Settings normalized = normalizeSettings(parse(R"({"startup":true,"sleep":1})"));
        assert(normalized.startup && !normalized.sleep);
    }

    // Apply command: validated, colour upper-cased, engine fields kept.
    {
        urgb::Json command;
        std::vector<std::string> channels;
        std::string error;
        assert(buildApplyCommand(
            parse(R"({"channels":["argb1","argb1"],"effect":"static",)"
                  R"("color":"#a020f0","brightness":140,"speed":50,)"
                  R"("hueShift":370})"),
            command, channels, error));
        assert(channels.size() == 1);
        assert(fieldString(command, "color") == "#A020F0");
        assert(command.find("brightness")->asNumber() == 100);
        assert(command.find("hueShift")->asNumber() == 360);
        assert(!buildApplyCommand(
            parse(R"({"channels":["../evil"],"effect":"static",)"
                  R"("color":"#000000","brightness":1,"speed":1})"),
            command, channels, error));
        assert(!buildApplyCommand(
            parse(R"({"channels":["argb1"],"effect":"static",)"
                  R"("color":"red","brightness":1,"speed":1})"),
            command, channels, error));
    }

    // Driver apply: confirmation booleans are mandatory and exact.
    {
        urgb::Json command;
        std::string error;
        assert(buildBackendCommand(
            "driver-apply",
            parse(R"({"driverId":"msi-board","zoneId":"",)"
                  R"("effect":"static","color":"#ff0000","brightness":80,)"
                  R"("speed":50,"ledCount":30,)"
                  R"("ownerPresentConfirmed":true,"experimentalOptIn":true})"),
            command, error));
        assert(fieldBool(command, "ownerPresentConfirmed"));
        assert(!buildBackendCommand(
            "driver-apply",
            parse(R"({"driverId":"msi-board","effect":"static",)"
                  R"("color":"#ff0000","brightness":80,"speed":50})"),
            command, error));
        assert(!buildBackendCommand(
            "driver-apply",
            parse(R"({"driverId":"MSI Board","effect":"static",)"
                  R"("color":"#ff0000","brightness":80,"speed":50,)"
                  R"("ownerPresentConfirmed":true,"experimentalOptIn":true})"),
            command, error));
    }

    // Payload-free kinds never forward extras; unknown kinds refuse.
    {
        urgb::Json command;
        std::string error;
        assert(buildBackendCommand("getConflicts",
                                   parse(R"({"cmd":"apply","evil":1})"),
                                   command, error));
        assert(fieldString(command, "cmd") == "getConflicts");
        assert(command.asObject().size() == 1);
        assert(!buildBackendCommand("shell-exec", parse(R"({})"), command, error));
    }

    // Profile names cannot escape into paths.
    {
        urgb::Json command;
        std::string error;
        assert(!buildBackendCommand("profile-load",
                                    parse(R"({"name":"../secret"})"),
                                    command, error));
        assert(buildBackendCommand("profile-load",
                                   parse(R"({"name":"My Profile"})"),
                                   command, error));
    }

    // Result shaping: unconfirmed success becomes failure.
    {
        std::vector<std::string> applied;
        urgb::Json shaped = shapeApplyResult(
            parse(R"({"ok":true,"appliedChannels":[]})"), {"argb1"}, applied);
        assert(!fieldBool(shaped, "ok"));
        assert(applied.empty());

        shaped = shapeApplyResult(
            parse(R"({"ok":true,"appliedChannels":["argb1","argb1","other"],)"
                  R"("safeMode":true})"),
            {"argb1"}, applied);
        assert(fieldBool(shaped, "ok"));
        assert(applied.size() == 1);
        assert(fieldBool(shaped, "safeMode"));
    }

    // Driver shaping: exact driver id must be confirmed.
    {
        urgb::Json command;
        std::string error;
        assert(buildBackendCommand(
            "driver-apply",
            parse(R"({"driverId":"gigabyte-board","effect":"off",)"
                  R"("brightness":0,"speed":0,)"
                  R"("ownerPresentConfirmed":true,"experimentalOptIn":true})"),
            command, error));
        std::vector<std::string> applied;
        urgb::Json shaped = shapePassThroughResult(
            "driver-apply", command,
            parse(R"({"ok":true,"applied":["other-driver"]})"), applied);
        assert(!fieldBool(shaped, "ok"));
        shaped = shapePassThroughResult(
            "driver-apply", command,
            parse(R"({"ok":true,"applied":["gigabyte-board"]})"), applied);
        assert(fieldBool(shaped, "ok"));
    }

    // Custom apply shaping: confirmed channel required.
    {
        urgb::Json command;
        std::string error;
        assert(buildBackendCommand(
            "custom-apply",
            parse(R"({"channels":["argb2"],"colors":["#ff0000","#00ff00"],)"
                  R"("brightness":90,"effect":"gradient","speed":40})"),
            command, error));
        std::vector<std::string> applied;
        urgb::Json shaped = shapePassThroughResult(
            "custom-apply", command,
            parse(R"({"ok":true,"appliedChannels":["argb9"]})"), applied);
        assert(!fieldBool(shaped, "ok"));
        assert(applied.empty());
    }

    std::cout << "host bridge tests passed\n";
    return 0;
}
