#pragma once
#include <cstdint>
typedef struct gif_file_tag { int32_t iPos, iSize; uint8_t *pData; void *fHandle; } GIFFILE;
typedef struct gif_draw_tag { int iX, iY, y, iWidth, iCanvasWidth; uint8_t *pPixels; uint16_t *pPalette; uint8_t ucTransparent, ucHasTransparency, ucDisposalMethod, ucBackground; void *pUser; } GIFDRAW;
typedef void *(GIF_OPEN_CALLBACK)(const char *, int32_t *); typedef void (GIF_CLOSE_CALLBACK)(void *);
typedef int32_t (GIF_READ_CALLBACK)(GIFFILE *, uint8_t *, int32_t); typedef int32_t (GIF_SEEK_CALLBACK)(GIFFILE *, int32_t); typedef void (GIF_DRAW_CALLBACK)(GIFDRAW *);
#define GIF_PALETTE_RGB565_LE 0
#define GIF_PALETTE_RGB565_BE 1
#define BIG_ENDIAN_PIXELS 2
#define LITTLE_ENDIAN_PIXELS 0
typedef struct gif_info_tag { int32_t iFrameCount, iDuration, iMaxDelay, iMinDelay; } GIFINFO;
class AnimatedGIF { public: int getInfo(GIFINFO *) { return 0; } void begin(unsigned char = 0) {} int open(const char *, GIF_OPEN_CALLBACK *, GIF_CLOSE_CALLBACK *, GIF_READ_CALLBACK *, GIF_SEEK_CALLBACK *, GIF_DRAW_CALLBACK *) { return 0; }
    void close() {} int playFrame(bool, int *, void * = nullptr) { return 0; } int getCanvasWidth() { return 0; } int getCanvasHeight() { return 0; } void reset() {} int getLastError() { return 0; } };
