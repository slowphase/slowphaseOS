#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>

// SHA-256 for firmware checks. Uses the ESP32-S3 hardware-accelerated mbedTLS
// implementation on the device and a portable implementation on the host (tests).
class FwSha256 {
public:
    FwSha256();
    ~FwSha256();
    FwSha256(const FwSha256 &) = delete;
    FwSha256 &operator=(const FwSha256 &) = delete;
    void update(const uint8_t *data, size_t len);
    void finish(uint8_t out[32]);
    static std::string hex(const uint8_t digest[32]);

private:
#if defined(ARDUINO)
    void *_ctx;
#else
    uint32_t _h[8];
    uint64_t _bits;
    uint8_t _buf[64];
    size_t _used;
    void block(const uint8_t *p);
#endif
};
