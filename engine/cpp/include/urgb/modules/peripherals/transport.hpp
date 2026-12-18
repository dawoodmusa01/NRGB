// Transport abstraction. Modules never touch hardware directly; they hand a
// finished payload to an ITransport and report its result honestly.
// This staging tree contains no real hardware transport at all.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nrgb::peripherals {

struct TransportResult {
    bool ok = false;
    std::size_t bytesWritten = 0;
    std::string error;

    static TransportResult success(std::size_t written) {
        TransportResult r;
        r.ok = true;
        r.bytesWritten = written;
        return r;
    }
    static TransportResult failure(std::string message, std::size_t written = 0) {
        TransportResult r;
        r.ok = false;
        r.bytesWritten = written;
        r.error = std::move(message);
        return r;
    }
};

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual TransportResult send(const std::vector<std::uint8_t>& payload) = 0;
    virtual std::string name() const = 0;
};

// A transport that always refuses. Useful as an explicit "no hardware path"
// stand-in: it reports failure, it never fakes success.
class NullTransport final : public ITransport {
public:
    TransportResult send(const std::vector<std::uint8_t>&) override {
        return TransportResult::failure("NullTransport: no hardware path is connected");
    }
    std::string name() const override { return "null"; }
};

}  // namespace nrgb::peripherals
