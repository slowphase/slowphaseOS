#pragma once
#include "Arduino.h"
typedef struct png_file_tag { int32_t iPos, iSize; uint8_t *pData; void *fHandle; } PNGFILE;
typedef struct png_draw_tag { int y, iWidth, iPitch, iPixelType, iBpp, iHasAlpha; uint8_t *pPixels; uint8_t *pPalette; void *pUser; } PNGDRAW;
#define PNG_SUCCESS 0
#ifndef jpg_min
#define jpg_min(a, b) ((a) < (b) ? (a) : (b))
#endif
#define PNG_RGB565_LITTLE_ENDIAN 0
#define PNG_RGB565_BIG_ENDIAN 1
typedef void *(PNG_OPEN_CALLBACK)(const char *, int32_t *); typedef void (PNG_CLOSE_CALLBACK)(void *); typedef int32_t (PNG_READ_CALLBACK)(PNGFILE *, uint8_t *, int32_t); typedef int32_t (PNG_SEEK_CALLBACK)(PNGFILE *, int32_t); typedef int (PNG_DRAW_CALLBACK)(PNGDRAW *);
class PNG { public: int open(const char *, PNG_OPEN_CALLBACK *, PNG_CLOSE_CALLBACK *, PNG_READ_CALLBACK *, PNG_SEEK_CALLBACK *, PNG_DRAW_CALLBACK *) { return 1; } int decode(void *, int) { return 1; } void close() {} int getWidth() { return 0; } int getHeight() { return 0; } void getLineAsRGB565(PNGDRAW *, uint16_t *, int, uint32_t) {} int getLastError() { return 1; } };
