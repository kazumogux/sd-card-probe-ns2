#ifndef SDCARDPROBE_GFX_H
#define SDCARDPROBE_GFX_H

#include <stdint.h>
#include <stddef.h>

#define GFX_W 1280
#define GFX_H 720

// Pack R, G, B, A into libnx PIXEL_FORMAT_RGBA_8888 (little-endian).
static inline uint32_t gfxRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

int gfxInit(const char *latinFontPath, const char *jpFontPath);
void gfxShutdown(void);

uint32_t *gfxFramebuffer(void);

// Background & glow
void gfxClearGradient(uint32_t topRgb, uint32_t botRgb);
void gfxRadialGlow(float cx, float cy, float radius, uint32_t rgb, uint8_t maxAlpha);

// Basic AA shapes
void gfxFillRect(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha);
void gfxFillRectGradientH(int x, int y, int w, int h, uint32_t leftRgb, uint32_t rightRgb, uint8_t alpha);
void gfxFillRoundedRect(int x, int y, int w, int h, int radius, uint32_t rgb, uint8_t alpha);
void gfxFillRoundedRectGradientH(int x, int y, int w, int h, int radius, uint32_t leftRgb, uint32_t rightRgb, uint8_t alpha);
void gfxStrokeRoundedRect(int x, int y, int w, int h, int radius, float thickness, uint32_t rgb, uint8_t alpha);
void gfxFillCircle(float cx, float cy, float radius, uint32_t rgb, uint8_t alpha);
void gfxDrawLine(float x0, float y0, float x1, float y1, float thickness, uint32_t rgb, uint8_t alpha);
void gfxDrawArc(float cx, float cy, float radius, float thickness,
                float startDeg, float endDeg, uint32_t rgb, uint8_t alpha, int roundCaps);

// Custom vector icons
void gfxDrawMicroSdIcon(int x, int y, int w, int h, uint32_t bodyRgb, uint32_t accentRgb, uint32_t pinRgb);
void gfxDrawBrandLogo(int x, int y, int size);

// Text rendering (UTF-8, top-aligned y coordinate)
int gfxMeasureText(const char *utf8, int sizePx);
void gfxDrawText(int x, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha, int maxWidth);
void gfxDrawTextBold(int x, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha, int maxWidth);
void gfxDrawTextRight(int rightX, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha);
void gfxDrawTextBoldRight(int rightX, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha);
void gfxDrawTextCenter(int cx, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha);
void gfxDrawTextBoldCenter(int cx, int y, const char *utf8, int sizePx, uint32_t rgb, uint8_t alpha);

// Save framebuffer as 24-bit BMP (used by desktop preview/tests).
int gfxSaveBmp(const char *path);

#endif // SDCARDPROBE_GFX_H
