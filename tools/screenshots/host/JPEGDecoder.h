#pragma once
#include "Arduino.h"
struct JPEGDecoder { int width = 0, height = 0, MCUWidth = 0, MCUHeight = 0, MCUx = 0, MCUy = 0; uint16_t *pImage = nullptr; int decodeFsFile(const char *) { return 0; } template <class T> int decodeSdFile(T) { return 0; } int decodeArray(const uint8_t *, uint32_t) { return 0; } int read() { return 0; } int readSwappedBytes() { return 0; } void abort() {} };
extern JPEGDecoder JpegDec;
#ifndef jpg_min
#define jpg_min(a, b) ((a) < (b) ? (a) : (b))
#endif
