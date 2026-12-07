#include "fw_image.h"

#include <string.h>

void FwImageChecker::fail(const char *why) {
    if (_state == State::Failed) return;
    _state = State::Failed;
    _error = why;
}

void FwImageChecker::scanIdentity(const uint8_t *data, size_t len) {
    if (_identity) return;
    _window.append(reinterpret_cast<const char *>(data), len);
    const size_t at = _window.find(ID_PREFIX);
    if (at != std::string::npos) {
        // Marker: SLOWPHASE_ID:1:<name>:<version>:  (both fields printable, <= 24 chars)
        size_t p = at + strlen(ID_PREFIX);
        const size_t c1 = _window.find(':', p);
        const size_t c2 = c1 == std::string::npos ? std::string::npos : _window.find(':', c1 + 1);
        if (c2 != std::string::npos) {
            std::string name = _window.substr(p, c1 - p), version = _window.substr(c1 + 1, c2 - c1 - 1);
            bool printable = !name.empty() && !version.empty() && name.size() <= 24 && version.size() <= 24;
            for (char ch : name + version) printable = printable && ch > 32 && ch < 127;
            if (printable) {
                _identity = true;
                _name = name;
                _version = version;
                _window.clear();
                return;
            }
        } else if (_window.size() - at < 80) {
            _window.erase(0, at); // marker may continue in the next chunk
            return;
        }
    }
    if (_window.size() > 64) _window.erase(0, _window.size() - 64);
}

void FwImageChecker::consume(const uint8_t *data, size_t len) {
    _fileSha.update(data, len);
    if (_state != State::Failed) scanIdentity(data, len);
    // Bytes up to and including the checksum byte are covered by the appended SHA-256.
    size_t runStart = 0;
    bool inRun = _state != State::Hash && _state != State::Trailing && _state != State::Failed;
    for (size_t i = 0; i < len && _state != State::Failed; ++i) {
        const uint8_t b = data[i];
        switch (_state) {
            case State::Header:
                _hdr[_have++] = b;
                if (_have == 24) {
                    const uint16_t chip = _hdr[12] | (_hdr[13] << 8);
                    _segCount = _hdr[1];
                    _hashAppended = _hdr[23] == 1;
                    if (_hdr[0] != 0xE9) fail("not an ESP firmware image (bad magic)");
                    else if (chip != CHIP_ID_ESP32S3) fail("image is not built for the ESP32-S3");
                    else if (_segCount == 0 || _segCount > 16) fail("invalid segment count");
                    else if (!_hashAppended) fail("image has no appended SHA-256");
                    else { _have = 0; _state = State::SegHeader; }
                }
                break;
            case State::SegHeader:
                _hdr[_have++] = b;
                if (_have == 8) {
                    _segRemaining = _hdr[4] | (_hdr[5] << 8) | (_hdr[6] << 16) | ((uint32_t)_hdr[7] << 24);
                    _have = 0;
                    if (_segRemaining > _capacity) fail("segment length out of range");
                    else if (_segRemaining) _state = State::SegData;
                    else if (++_segIndex == _segCount) _state = State::Pad;
                }
                break;
            case State::SegData:
                _xor ^= b;
                if (--_segRemaining == 0) _state = (++_segIndex == _segCount) ? State::Pad : State::SegHeader;
                break;
            case State::Pad:
                if (_pos % 16 == 15) { // this byte is the checksum
                    if (b != _xor) fail("image checksum mismatch");
                    else { _state = State::Hash; _have = 0; }
                }
                break;
            case State::Hash:
                _hash[_have++] = b;
                if (_have == 32) { _state = State::Trailing; _imageEnd = _pos + 1; }
                break;
            case State::Trailing: fail("extra data after the end of the image"); break;
            default: break;
        }
        ++_pos;
        if (inRun && (_state == State::Hash || _state == State::Failed)) {
            // Close the hashed run: it ends with this byte (the checksum) unless we failed.
            if (_state == State::Hash) _imageSha.update(data + runStart, i + 1 - runStart);
            inRun = false;
        }
    }
    if (inRun) _imageSha.update(data + runStart, len - runStart);
}

FwImageReport FwImageChecker::finish() {
    FwImageReport r;
    uint8_t fileDigest[32];
    _fileSha.finish(fileDigest);
    r.fileSha256 = FwSha256::hex(fileDigest);
    r.fileBytes = _pos;
    r.imageBytes = _imageEnd;
    r.identityOk = _identity;
    r.name = _name;
    r.version = _version;
    if (_state == State::Failed) {
        r.error = _error;
    } else if (_state != State::Trailing) {
        r.error = "image is truncated (incomplete file)";
    } else {
        uint8_t imageDigest[32];
        _imageSha.finish(imageDigest);
        if (memcmp(imageDigest, _hash, 32) != 0) r.error = "image SHA-256 mismatch (corrupt image)";
        else r.structureOk = true;
    }
    if (r.structureOk && r.imageBytes > _capacity) { r.structureOk = false; r.error = "image is larger than the firmware slot"; }
    if (r.structureOk && !_identity) r.error = "not a slowphaseOS image (identity marker missing)";
    else if (r.structureOk && _name != "slowphaseOS") r.error = "identity marker names a different firmware";
    r.ok = r.structureOk && _identity && _name == "slowphaseOS";
    return r;
}
