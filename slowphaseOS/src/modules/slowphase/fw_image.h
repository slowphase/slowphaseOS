#pragma once

#include "fw_sha256.h"
#include <stddef.h>
#include <stdint.h>
#include <string>

// Streaming checker for an ESP32-S3 application image (ESP-IDF image format).
// Feed the whole file in order with consume(), then call finish().
//
// What it proves: the file is a structurally valid, complete ESP32-S3 app image
// (header, segment table, XOR checksum, appended SHA-256), it carries the
// slowphaseOS identity marker, and it fits the slot. What it does NOT prove:
// who built it. These checks are integrity and identity only, NOT cryptographic
// authenticity (signed releases arrive in Stage 2).
struct FwImageReport {
    bool ok = false;           // every check passed
    std::string error;         // first failure, human readable
    uint32_t fileBytes = 0;
    uint32_t imageBytes = 0;   // length the header/segments describe
    bool structureOk = false;  // header, segments, checksum, appended hash
    bool identityOk = false;   // SLOWPHASE_ID marker found
    std::string name;          // from the marker, e.g. "slowphaseOS"
    std::string version;       // from the marker, e.g. "0.0.14"
    std::string fileSha256;    // hex SHA-256 of the whole file
};

class FwImageChecker {
public:
    static constexpr uint16_t CHIP_ID_ESP32S3 = 9;
    static constexpr const char *ID_PREFIX = "SLOWPHASE_ID:1:";

    explicit FwImageChecker(uint32_t slotCapacity) : _capacity(slotCapacity) {}
    void consume(const uint8_t *data, size_t len);
    FwImageReport finish();

private:
    enum class State { Header, SegHeader, SegData, Pad, Checksum, Hash, Trailing, Failed };
    void fail(const char *why);
    void scanIdentity(const uint8_t *data, size_t len);

    uint32_t _capacity;
    State _state = State::Header;
    uint8_t _hdr[24] = {};
    size_t _have = 0;
    uint8_t _segCount = 0, _segIndex = 0;
    bool _hashAppended = false;
    uint32_t _segRemaining = 0;
    uint8_t _xor = 0xEF;
    uint8_t _hash[32] = {};
    uint32_t _pos = 0;
    FwSha256 _imageSha, _fileSha;
    std::string _window;
    bool _identity = false;
    std::string _name, _version;
    std::string _error;
    uint8_t _checksumByte = 0;
    uint32_t _imageEnd = 0;
};
