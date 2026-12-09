#pragma once
#include "Arduino.h"
class IPAddress { public: uint8_t b[4] = {0,0,0,0}; IPAddress() {} IPAddress(uint32_t a) { b[0]=a; b[1]=a>>8; b[2]=a>>16; b[3]=a>>24; } IPAddress(uint8_t a, uint8_t c, uint8_t d, uint8_t e) { b[0]=a;b[1]=c;b[2]=d;b[3]=e; }
    String toString() const { char s[20]; snprintf(s, sizeof s, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); return String(s); }
    uint8_t operator[](int i) const { return b[i]; } bool fromString(const char *) { return true; } bool fromString(const String &) { return true; } operator uint32_t() const { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; } };
class UDP : public Stream { public: virtual uint8_t begin(uint16_t) { return 0; } virtual void stop() {} virtual int beginPacket(IPAddress, uint16_t) { return 0; } virtual int beginPacket(const char *, uint16_t) { return 0; } virtual int endPacket() { return 0; }
    size_t write(uint8_t) override { return 1; } virtual int parsePacket() { return 0; } int available() override { return 0; } int read() override { return -1; } virtual int read(unsigned char *, size_t) { return 0; } virtual int read(char *, size_t) { return 0; } int peek() override { return -1; } void flush() override {} virtual IPAddress remoteIP() { return IPAddress(); } virtual uint16_t remotePort() { return 0; } };
