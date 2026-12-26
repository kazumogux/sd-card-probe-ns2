#include "gfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint32_t g_fb[GFX_W * GFX_H];

static unsigned char *g_latinData = NULL;
static unsigned char *g_jpData = NULL;
static stbtt_fontinfo g_latinFont;
static stbtt_fontinfo g_jpFont;
static int g_hasLatin = 0;
static int g_hasJp = 0;

// ---------------------------------------------------------------------------
// Glyph bitmap cache (open addressing hash table)
// ---------------------------------------------------------------------------
#define GLYPH_CACHE_CAP 2048

typedef struct {
    uint64_t key; // (codepoint << 16) | (sizePx << 1) | isJp
    int used;
    int w, h;
    int xoff, yoff;
    int advance;
    unsigned char *bmp;
} GlyphEntry;

static GlyphEntry g_cache[GLYPH_CACHE_CAP];

static void cacheClear(void) {
    for (int i = 0; i < GLYPH_CACHE_CAP; i++) {
        if (g_cache[i].bmp) {
            free(g_cache[i].bmp);
            g_cache[i].bmp = NULL;
        }
        g_cache[i].used = 0;
        g_cache[i].key = 0;
    }
}

static unsigned char *loadFileBytes(const char *path, size_t *outSize) {
    if (!path || !path[0]) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); return NULL; }
    if (outSize) *outSize = got;
    return buf;
}

int gfxInit(const char *latinFontPath, const char *jpFontPath) {
    memset(g_fb, 0, sizeof(g_fb));
    cacheClear();

    size_t sz = 0;
    g_latinData = loadFileBytes(latinFontPath, &sz);
    if (g_latinData && stbtt_InitFont(&g_latinFont, g_latinData, 0)) {
        g_hasLatin = 1;
    }
    g_jpData = loadFileBytes(jpFontPath, &sz);
    if (g_jpData && stbtt_InitFont(&g_jpFont, g_jpData, 0)) {
        g_hasJp = 1;
    }
    return (g_hasLatin || g_hasJp) ? 1 : 0;
}

void gfxShutdown(void) {
    cacheClear();
    free(g_latinData);
    free(g_jpData);
    g_latinData = NULL;
    g_jpData = NULL;
    g_hasLatin = 0;
    g_hasJp = 0;
}

uint32_t *gfxFramebuffer(void) {
    return g_fb;
}

// ---------------------------------------------------------------------------
// Pixel blending helpers
// ---------------------------------------------------------------------------
static inline void blendPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H || a == 0) return;
    uint32_t *dst = &g_fb[y * GFX_W + x];
    if (a == 255) {
        *dst = gfxRgba(r, g, b, 255);
        return;
    }
    uint32_t d = *dst;
    uint32_t dr = d & 0xFFu;
    uint32_t dg = (d >> 8) & 0xFFu;
    uint32_t db = (d >> 16) & 0xFFu;
    uint32_t inv = 255u - (uint32_t)a;
    uint32_t nr = ((uint32_t)r * a + dr * inv + 127u) / 255u;
    uint32_t ng = ((uint32_t)g * a + dg * inv + 127u) / 255u;
    uint32_t nb = ((uint32_t)b * a + db * inv + 127u) / 255u;
    *dst = gfxRgba((uint8_t)nr, (uint8_t)ng, (uint8_t)nb, 255);
}

static inline void rgbSplit(uint32_t rgb, uint8_t *r, uint8_t *g, uint8_t *b) {
    *r = (uint8_t)((rgb >> 16) & 0xFFu);
    *g = (uint8_t)((rgb >> 8) & 0xFFu);
    *b = (uint8_t)(rgb & 0xFFu);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// ---------------------------------------------------------------------------
// Background & glow
// ---------------------------------------------------------------------------
void gfxClearGradient(uint32_t topRgb, uint32_t botRgb) {
    uint8_t tr, tg, tb, br, bg, bb;
    rgbSplit(topRgb, &tr, &tg, &tb);
    rgbSplit(botRgb, &br, &bg, &bb);
    for (int y = 0; y < GFX_H; y++) {
        float t = (float)y / (float)(GFX_H - 1);
        uint8_t r = (uint8_t)(tr + (br - tr) * t + 0.5f);
        uint8_t g = (uint8_t)(tg + (bg - tg) * t + 0.5f);
        uint8_t b = (uint8_t)(tb + (bb - tb) * t + 0.5f);
        uint32_t px = gfxRgba(r, g, b, 255);
        uint32_t *row = &g_fb[y * GFX_W];
        for (int x = 0; x < GFX_W; x++) row[x] = px;
    }
}

void gfxRadialGlow(float cx, float cy, float radius, uint32_t rgb, uint8_t maxAlpha) {
    if (radius <= 1.0f || maxAlpha == 0) return;
    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);
    int x0 = (int)floorf(cx - radius);
    int y0 = (int)floorf(cy - radius);
    int x1 = (int)ceilf(cx + radius);
    int y1 = (int)ceilf(cy + radius);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= GFX_W) x1 = GFX_W - 1;
    if (y1 >= GFX_H) y1 = GFX_H - 1;
    float invR = 1.0f / radius;
    for (int y = y0; y <= y1; y++) {
        float dy = ((float)y + 0.5f - cy) * invR;
        float dy2 = dy * dy;
        for (int x = x0; x <= x1; x++) {
            float dx = ((float)x + 0.5f - cx) * invR;
            float d2 = dx * dx + dy2;
            if (d2 >= 1.0f) continue;
            float f = 1.0f - sqrtf(d2);
            float falloff = f * f;
            uint8_t a = (uint8_t)(falloff * (float)maxAlpha + 0.5f);
            if (a > 0) blendPixel(x, y, cr, cg, cb, a);
        }
    }
}

// ---------------------------------------------------------------------------
// Rectangles & rounded rectangles (SDF anti-aliased)
// ---------------------------------------------------------------------------
void gfxFillRect(int x, int y, int w, int h, uint32_t rgb, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > GFX_W ? GFX_W : x + w;
    int y1 = y + h > GFX_H ? GFX_H : y + h;
    uint8_t r, g, b;
    rgbSplit(rgb, &r, &g, &b);
    if (alpha == 255) {
        uint32_t px = gfxRgba(r, g, b, 255);
        for (int py = y0; py < y1; py++) {
            uint32_t *row = &g_fb[py * GFX_W];
            for (int pxIdx = x0; pxIdx < x1; pxIdx++) row[pxIdx] = px;
        }
    } else {
        for (int py = y0; py < y1; py++) {
            for (int pxIdx = x0; pxIdx < x1; pxIdx++) {
                blendPixel(pxIdx, py, r, g, b, alpha);
            }
        }
    }
}

void gfxFillRectGradientH(int x, int y, int w, int h, uint32_t leftRgb, uint32_t rightRgb, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    uint8_t lr, lg, lb, rr, rg, rb;
    rgbSplit(leftRgb, &lr, &lg, &lb);
    rgbSplit(rightRgb, &rr, &rg, &rb);
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > GFX_W ? GFX_W : x + w;
    int y1 = y + h > GFX_H ? GFX_H : y + h;
    float denom = w > 1 ? (float)(w - 1) : 1.0f;
    for (int px = x0; px < x1; px++) {
        float t = clampf((float)(px - x) / denom, 0.0f, 1.0f);
        uint8_t r = (uint8_t)(lr + (rr - lr) * t + 0.5f);
        uint8_t g = (uint8_t)(lg + (rg - lg) * t + 0.5f);
        uint8_t b = (uint8_t)(lb + (rb - lb) * t + 0.5f);
        for (int py = y0; py < y1; py++) {
            blendPixel(px, py, r, g, b, alpha);
        }
    }
}

static inline float sdRoundedBox(float px, float py, float hw, float hh, float r) {
    float qx = fabsf(px) - (hw - r);
    float qy = fabsf(py) - (hh - r);
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float inside = qx > qy ? qx : qy;
    if (inside > 0.0f) inside = 0.0f;
    return sqrtf(mx * mx + my * my) + inside - r;
}

void gfxFillRoundedRect(int x, int y, int w, int h, int radius, uint32_t rgb, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (radius <= 0) {
        gfxFillRect(x, y, w, h, rgb, alpha);
        return;
    }
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;

    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);

    float cx = (float)x + (float)w * 0.5f;
    float cy = (float)y + (float)h * 0.5f;
    float hw = (float)w * 0.5f;
    float hh = (float)h * 0.5f;
    float rf = (float)radius;

    // Fast path for interior strip away from rounded corners
    int x0 = x - 1 < 0 ? 0 : x - 1;
    int y0 = y - 1 < 0 ? 0 : y - 1;
    int x1 = x + w + 1 > GFX_W ? GFX_W : x + w + 1;
    int y1 = y + h + 1 > GFX_H ? GFX_H : y + h + 1;

    int midY0 = y + radius;
    int midY1 = y + h - radius;
    if (midY0 < y0) midY0 = y0;
    if (midY1 > y1) midY1 = y1;

    for (int py = y0; py < y1; py++) {
        if (py >= midY0 && py < midY1) {
            int ix0 = x < 0 ? 0 : x;
            int ix1 = x + w > GFX_W ? GFX_W : x + w;
            if (alpha == 255) {
                uint32_t pxVal = gfxRgba(cr, cg, cb, 255);
                uint32_t *row = &g_fb[py * GFX_W];
                for (int px = ix0; px < ix1; px++) row[px] = pxVal;
            } else {
                for (int px = ix0; px < ix1; px++) blendPixel(px, py, cr, cg, cb, alpha);
            }
            continue;
        }
        float fy = (float)py + 0.5f - cy;
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f - cx;
            float d = sdRoundedBox(fx, fy, hw, hh, rf);
            if (d <= -0.5f) {
                blendPixel(px, py, cr, cg, cb, alpha);
            } else if (d < 0.5f) {
                float cov = 0.5f - d;
                uint8_t a = (uint8_t)(cov * (float)alpha + 0.5f);
                blendPixel(px, py, cr, cg, cb, a);
            }
        }
    }
}

void gfxFillRoundedRectGradientH(int x, int y, int w, int h, int radius,
                                 uint32_t leftRgb, uint32_t rightRgb, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius < 0) radius = 0;

    uint8_t lr, lg, lb, rr, rg, rb;
    rgbSplit(leftRgb, &lr, &lg, &lb);
    rgbSplit(rightRgb, &rr, &rg, &rb);

    float cx = (float)x + (float)w * 0.5f;
    float cy = (float)y + (float)h * 0.5f;
    float hw = (float)w * 0.5f;
    float hh = (float)h * 0.5f;
    float rf = (float)radius;
    float denom = w > 1 ? (float)(w - 1) : 1.0f;

    int x0 = x - 1 < 0 ? 0 : x - 1;
    int y0 = y - 1 < 0 ? 0 : y - 1;
    int x1 = x + w + 1 > GFX_W ? GFX_W : x + w + 1;
    int y1 = y + h + 1 > GFX_H ? GFX_H : y + h + 1;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f - cy;
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f - cx;
            float d = sdRoundedBox(fx, fy, hw, hh, rf);
            if (d >= 0.5f) continue;
            float cov = d <= -0.5f ? 1.0f : (0.5f - d);
            float t = clampf((float)(px - x) / denom, 0.0f, 1.0f);
            uint8_t r = (uint8_t)(lr + (rr - lr) * t + 0.5f);
            uint8_t g = (uint8_t)(lg + (rg - lg) * t + 0.5f);
            uint8_t b = (uint8_t)(lb + (rb - lb) * t + 0.5f);
            uint8_t a = (uint8_t)(cov * (float)alpha + 0.5f);
            blendPixel(px, py, r, g, b, a);
        }
    }
}

void gfxStrokeRoundedRect(int x, int y, int w, int h, int radius,
                          float thickness, uint32_t rgb, uint8_t alpha) {
    if (w <= 0 || h <= 0 || thickness <= 0.0f || alpha == 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius < 0) radius = 0;

    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);

    float cx = (float)x + (float)w * 0.5f;
    float cy = (float)y + (float)h * 0.5f;
    float hw = (float)w * 0.5f - thickness * 0.5f;
    float hh = (float)h * 0.5f - thickness * 0.5f;
    float rf = (float)radius - thickness * 0.5f;
    if (rf < 0.0f) rf = 0.0f;
    float halfT = thickness * 0.5f;

    int pad = (int)ceilf(thickness) + 2;
    int x0 = x - pad < 0 ? 0 : x - pad;
    int y0 = y - pad < 0 ? 0 : y - pad;
    int x1 = x + w + pad > GFX_W ? GFX_W : x + w + pad;
    int y1 = y + h + pad > GFX_H ? GFX_H : y + h + pad;

    int inX0 = x + radius + pad;
    int inX1 = x + w - radius - pad;
    int inY0 = y + radius + pad;
    int inY1 = y + h - radius - pad;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f - cy;
        int skipMid = (py >= inY0 && py < inY1 && inX0 < inX1);
        for (int px = x0; px < x1; px++) {
            if (skipMid && px >= inX0 && px < inX1) {
                px = inX1 - 1;
                continue;
            }
            float fx = (float)px + 0.5f - cx;
            float d = fabsf(sdRoundedBox(fx, fy, hw, hh, rf)) - halfT;
            if (d <= -0.5f) {
                blendPixel(px, py, cr, cg, cb, alpha);
            } else if (d < 0.5f) {
                float cov = 0.5f - d;
                uint8_t a = (uint8_t)(cov * (float)alpha + 0.5f);
                blendPixel(px, py, cr, cg, cb, a);
            }
        }
    }
}

void gfxFillCircle(float cx, float cy, float radius, uint32_t rgb, uint8_t alpha) {
    if (radius <= 0.0f || alpha == 0) return;
    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);
    int x0 = (int)floorf(cx - radius - 1.0f);
    int y0 = (int)floorf(cy - radius - 1.0f);
    int x1 = (int)ceilf(cx + radius + 1.0f);
    int y1 = (int)ceilf(cy + radius + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= GFX_W) x1 = GFX_W - 1;
    if (y1 >= GFX_H) y1 = GFX_H - 1;
    for (int py = y0; py <= y1; py++) {
        float dy = (float)py + 0.5f - cy;
        for (int px = x0; px <= x1; px++) {
            float dx = (float)px + 0.5f - cx;
            float d = sqrtf(dx * dx + dy * dy) - radius;
            if (d <= -0.5f) {
                blendPixel(px, py, cr, cg, cb, alpha);
            } else if (d < 0.5f) {
                uint8_t a = (uint8_t)((0.5f - d) * (float)alpha + 0.5f);
                blendPixel(px, py, cr, cg, cb, a);
            }
        }
    }
}

void gfxDrawLine(float x0, float y0, float x1, float y1,
                 float thickness, uint32_t rgb, uint8_t alpha) {
    if (thickness <= 0.0f || alpha == 0) return;
    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);

    float halfT = thickness * 0.5f;
    float minX = (x0 < x1 ? x0 : x1) - halfT - 1.5f;
    float maxX = (x0 > x1 ? x0 : x1) + halfT + 1.5f;
    float minY = (y0 < y1 ? y0 : y1) - halfT - 1.5f;
    float maxY = (y0 > y1 ? y0 : y1) + halfT + 1.5f;

    int ix0 = (int)floorf(minX); if (ix0 < 0) ix0 = 0;
    int iy0 = (int)floorf(minY); if (iy0 < 0) iy0 = 0;
    int ix1 = (int)ceilf(maxX);  if (ix1 >= GFX_W) ix1 = GFX_W - 1;
    int iy1 = (int)ceilf(maxY);  if (iy1 >= GFX_H) iy1 = GFX_H - 1;

    float vx = x1 - x0;
    float vy = y1 - y0;
    float len2 = vx * vx + vy * vy;

    for (int py = iy0; py <= iy1; py++) {
        float fy = (float)py + 0.5f;
        for (int px = ix0; px <= ix1; px++) {
            float fx = (float)px + 0.5f;
            float t = len2 > 1e-6f ? clampf(((fx - x0) * vx + (fy - y0) * vy) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = fx - (x0 + vx * t);
            float dy = fy - (y0 + vy * t);
            float d = sqrtf(dx * dx + dy * dy) - halfT;
            if (d <= -0.5f) {
                blendPixel(px, py, cr, cg, cb, alpha);
            } else if (d < 0.5f) {
                uint8_t a = (uint8_t)((0.5f - d) * (float)alpha + 0.5f);
                blendPixel(px, py, cr, cg, cb, a);
            }
        }
    }
}

// Angles in degrees: 0 = 3 o'clock, increases clockwise (screen coordinates).
void gfxDrawArc(float cx, float cy, float radius, float thickness,
                float startDeg, float endDeg, uint32_t rgb, uint8_t alpha, int roundCaps) {
    if (radius <= 0.0f || thickness <= 0.0f || alpha == 0 || endDeg <= startDeg) return;
    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);

    float halfT = thickness * 0.5f;
    float outer = radius + halfT + 1.5f;
    float inner = radius - halfT - 1.5f;
    if (inner < 0.0f) inner = 0.0f;

    int x0 = (int)floorf(cx - outer); if (x0 < 0) x0 = 0;
    int y0 = (int)floorf(cy - outer); if (y0 < 0) y0 = 0;
    int x1 = (int)ceilf(cx + outer);  if (x1 >= GFX_W) x1 = GFX_W - 1;
    int y1 = (int)ceilf(cy + outer);  if (y1 >= GFX_H) y1 = GFX_H - 1;

    float sRad = startDeg * (float)(M_PI / 180.0);
    float eRad = endDeg * (float)(M_PI / 180.0);
    float span = endDeg - startDeg;
    if (span >= 360.0f) span = 360.0f;

    float sx = cx + cosf(sRad) * radius;
    float sy = cy + sinf(sRad) * radius;
    float ex = cx + cosf(eRad) * radius;
    float ey = cy + sinf(eRad) * radius;

    float outer2 = outer * outer;
    float inner2 = inner * inner;

    for (int py = y0; py <= y1; py++) {
        float dy = (float)py + 0.5f - cy;
        float dy2 = dy * dy;
        for (int px = x0; px <= x1; px++) {
            float dx = (float)px + 0.5f - cx;
            float r2 = dx * dx + dy2;
            if (r2 > outer2 || r2 < inner2) continue;

            float distR = sqrtf(r2);
            float ang = atan2f(dy, dx) * (float)(180.0 / M_PI);
            float rel = fmodf(ang - startDeg, 360.0f);
            if (rel < 0.0f) rel += 360.0f;

            float d;
            if (rel <= span) {
                d = fabsf(distR - radius) - halfT;
            } else if (roundCaps) {
                float dsx = (float)px + 0.5f - sx;
                float dsy = (float)py + 0.5f - sy;
                float dex = (float)px + 0.5f - ex;
                float dey = (float)py + 0.5f - ey;
                float d0 = sqrtf(dsx * dsx + dsy * dsy) - halfT;
                float d1 = sqrtf(dex * dex + dey * dey) - halfT;
                d = d0 < d1 ? d0 : d1;
            } else {
                // Soft angular edge AA when caps are flat
                float angDistDeg = rel - span;
                float toStartDeg = 360.0f - rel;
                float minAngDeg = angDistDeg < toStartDeg ? angDistDeg : toStartDeg;
                float arcDist = minAngDeg * (float)(M_PI / 180.0) * distR;
                float radDist = fabsf(distR - radius) - halfT;
                d = arcDist > radDist ? arcDist : radDist;
            }

            if (d <= -0.5f) {
                blendPixel(px, py, cr, cg, cb, alpha);
            } else if (d < 0.5f) {
                uint8_t a = (uint8_t)((0.5f - d) * (float)alpha + 0.5f);
                blendPixel(px, py, cr, cg, cb, a);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Vector icons (inspired by icon.jpg)
// ---------------------------------------------------------------------------
void gfxDrawMicroSdIcon(int x, int y, int w, int h,
                        uint32_t bodyRgb, uint32_t accentRgb, uint32_t pinRgb) {
    // Card body
    int r = w / 7;
    if (r < 2) r = 2;
    gfxFillRoundedRect(x, y, w, h, r, bodyRgb, 255);
    // Subtle top highlight strip
    gfxFillRoundedRect(x + 2, y + 2, w - 4, h / 5, r > 2 ? r - 1 : 1, accentRgb, 70);
    // Side notch on the right edge
    int notchW = w / 5;
    int notchH = h / 4;
    if (notchW < 2) notchW = 2;
    gfxFillRect(x + w - notchW, y + h / 3, notchW + 1, notchH, 0x0A1538, 255);
    // Gold contact pins at the bottom
    int pinCount = 6;
    int padX = w / 7;
    int usableW = w - padX * 2;
    int pinW = usableW / (pinCount * 2 - 1);
    if (pinW < 2) pinW = 2;
    int pinH = h / 4;
    if (pinH < 4) pinH = 4;
    int pinY = y + h - pinH - 2;
    for (int i = 0; i < pinCount; i++) {
        int px = x + padX + (usableW - pinW) * i / (pinCount - 1);
        gfxFillRect(px, pinY, pinW, pinH, pinRgb, 255);
    }
}

void gfxDrawBrandLogo(int x, int y, int size) {
    // Dark navy rounded badge with cyan border, mini gauge arc, waveform & SD card
    int r = size / 4;
    gfxFillRoundedRect(x, y, size, size, r, 0x0A163D, 255);
    gfxStrokeRoundedRect(x, y, size, size, r, 1.8f, 0x00D8FF, 200);

    float cx = (float)x + (float)size * 0.5f;
    float cy = (float)y + (float)size * 0.44f;
    float gr = (float)size * 0.32f;
    gfxDrawArc(cx, cy, gr, 2.2f, 155.0f, 385.0f, 0x00DCFF, 230, 1);

    // Needle pointing up-right
    gfxDrawLine(cx, cy, cx + gr * 0.65f, cy - gr * 0.62f, 2.0f, 0xFFFFFF, 240);
    gfxFillCircle(cx, cy, 2.5f, 0x00DCFF, 255);

    // Mini pulse waveform across middle
    float wy = (float)y + (float)size * 0.60f;
    float pts[][2] = {
        {0.10f, 0.00f}, {0.22f, 0.00f}, {0.28f, -0.18f}, {0.35f, 0.16f},
        {0.44f, -0.06f}, {0.56f, 0.00f}, {0.65f, -0.14f}, {0.73f, 0.12f},
        {0.80f, 0.00f}, {0.90f, 0.00f}
    };
    int n = (int)(sizeof(pts) / sizeof(pts[0]));
    for (int i = 0; i < n - 1; i++) {
        gfxDrawLine((float)x + pts[i][0] * size, wy + pts[i][1] * size,
                    (float)x + pts[i + 1][0] * size, wy + pts[i + 1][1] * size,
                    1.6f, 0x26E8FF, 235);
    }

    // Mini gold SD pins at bottom center
    int pw = (int)(size * 0.44f);
    int ph = (int)(size * 0.18f);
    int px0 = x + (size - pw) / 2;
    int py0 = y + size - ph - (int)(size * 0.10f);
    gfxFillRoundedRect(px0, py0, pw, ph, 2, 0x00B8E6, 220);
    for (int i = 0; i < 4; i++) {
        int gx = px0 + 3 + i * ((pw - 6) / 4);
        gfxFillRect(gx, py0 + 2, 2, ph - 3, 0xF6C445, 255);
    }
}

// ---------------------------------------------------------------------------
// UTF-8 decoding & glyph cache
// ---------------------------------------------------------------------------
static int nextCodepoint(const unsigned char **pp) {
    const unsigned char *p = *pp;
    unsigned char c = *p++;
    int cp = c;
    if (c >= 0xC0) {
        int extra = (c < 0xE0) ? 1 : (c < 0xF0) ? 2 : 3;
        cp = c & ((1 << (6 - extra)) - 1);
        while (extra-- > 0 && (*p & 0xC0) == 0x80) {
            cp = (cp << 6) | (*p++ & 0x3F);
        }
    }
    *pp = p;
    return cp;
}

static const GlyphEntry *getGlyph(int cp, int sizePx) {
    if (sizePx < 8) sizePx = 8;
    if (sizePx > 120) sizePx = 120;

    int isJp = 0;
    int glyphIdx = 0;
    stbtt_fontinfo *fi = NULL;

    // Prefer Latin font for ASCII / Latin / common symbols if glyph exists
    if (g_hasLatin) {
        glyphIdx = stbtt_FindGlyphIndex(&g_latinFont, cp);
        if (glyphIdx != 0) {
            fi = &g_latinFont;
            isJp = 0;
        }
    }
    if (!fi && g_hasJp) {
        glyphIdx = stbtt_FindGlyphIndex(&g_jpFont, cp);
        if (glyphIdx != 0) {
            fi = &g_jpFont;
            isJp = 1;
        }
    }
    if (!fi) {
        fi = g_hasLatin ? &g_latinFont : (g_hasJp ? &g_jpFont : NULL);
        if (!fi) return NULL;
        isJp = (fi == &g_jpFont);
        glyphIdx = 0;
    }

    uint64_t key = ((uint64_t)(uint32_t)cp << 16) | ((uint64_t)(uint32_t)sizePx << 1) | (uint64_t)isJp;
    uint32_t h = (uint32_t)((key * 2654435761ULL) >> 21) & (GLYPH_CACHE_CAP - 1);

    for (int probe = 0; probe < 16; probe++) {
        uint32_t idx = (h + (uint32_t)probe) & (GLYPH_CACHE_CAP - 1);
        if (g_cache[idx].used && g_cache[idx].key == key) {
            return &g_cache[idx];
        }
        if (!g_cache[idx].used) {
            GlyphEntry *e = &g_cache[idx];
            float scale = stbtt_ScaleForPixelHeight(fi, (float)sizePx);
            // Slightly adjust IPA Gothic visual size to harmonize with Outfit
            if (isJp) scale = stbtt_ScaleForPixelHeight(fi, (float)sizePx * 0.92f);
            int adv = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(fi, glyphIdx, &adv, &lsb);
            int w = 0, gh = 0, xoff = 0, yoff = 0;
            unsigned char *bmp = stbtt_GetGlyphBitmap(fi, scale, scale, glyphIdx, &w, &gh, &xoff, &yoff);
            e->key = key;
            e->used = 1;
            e->w = w;
            e->h = gh;
            e->xoff = xoff;
            e->yoff = yoff;
            e->advance = (int)(adv * scale + 0.5f);
            e->bmp = bmp;
            return e;
        }
    }

    // Evict slot h when crowded
    GlyphEntry *e = &g_cache[h];
    if (e->bmp) { free(e->bmp); e->bmp = NULL; }
    float scale = stbtt_ScaleForPixelHeight(fi, isJp ? (float)sizePx * 0.92f : (float)sizePx);
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(fi, glyphIdx, &adv, &lsb);
    int w = 0, gh = 0, xoff = 0, yoff = 0;
    unsigned char *bmp = stbtt_GetGlyphBitmap(fi, scale, scale, glyphIdx, &w, &gh, &xoff, &yoff);
    e->key = key;
    e->used = 1;
    e->w = w;
    e->h = gh;
    e->xoff = xoff;
    e->yoff = yoff;
    e->advance = (int)(adv * scale + 0.5f);
    e->bmp = bmp;
    return e;
}

static int fontAscentPx(int sizePx) {
    stbtt_fontinfo *fi = g_hasLatin ? &g_latinFont : (g_hasJp ? &g_jpFont : NULL);
    if (!fi) return sizePx;
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(fi, &ascent, &descent, &lineGap);
    float scale = stbtt_ScaleForPixelHeight(fi, (float)sizePx);
    return (int)(ascent * scale + 0.5f);
}

int gfxMeasureText(const char *utf8, int sizePx) {
    if (!utf8 || !utf8[0]) return 0;
    const unsigned char *p = (const unsigned char *)utf8;
    int w = 0;
    while (*p) {
        int cp = nextCodepoint(&p);
        const GlyphEntry *e = getGlyph(cp, sizePx);
        if (e) w += e->advance;
    }
    return w;
}

static void drawTextInternal(int x, int y, const char *utf8, int sizePx,
                             uint32_t rgb, uint8_t alpha, int maxWidth, int bold) {
    if (!utf8 || !utf8[0] || alpha == 0) return;
    uint8_t cr, cg, cb;
    rgbSplit(rgb, &cr, &cg, &cb);

    int baseline = y + fontAscentPx(sizePx);
    int ellW = 0;
    int needEllipsis = 0;
    if (maxWidth > 0) {
        int fullW = gfxMeasureText(utf8, sizePx);
        if (fullW > maxWidth) {
            needEllipsis = 1;
            ellW = gfxMeasureText("...", sizePx);
        }
    }

    int curX = x;
    int limitX = maxWidth > 0 ? (x + maxWidth - (needEllipsis ? ellW : 0)) : 999999;

    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) {
        int cp = nextCodepoint(&p);
        const GlyphEntry *e = getGlyph(cp, sizePx);
        if (!e) continue;
        if (maxWidth > 0 && curX + e->advance > limitX) {
            if (needEllipsis) {
                const char *dots = "...";
                const unsigned char *dp = (const unsigned char *)dots;
                while (*dp) {
                    int dcp = nextCodepoint(&dp);
                    const GlyphEntry *de = getGlyph(dcp, sizePx);
                    if (!de) continue;
                    if (de->bmp) {
                        for (int j = 0; j < de->h; j++) {
                            int py = baseline + de->yoff + j;
                            if ((unsigned)py >= GFX_H) continue;
                            for (int i = 0; i < de->w; i++) {
                                uint8_t ga = de->bmp[j * de->w + i];
                                if (!ga) continue;
                                uint8_t a = (uint8_t)(((uint32_t)ga * alpha + 127u) / 255u);
                                blendPixel(curX + de->xoff + i, py, cr, cg, cb, a);
                            }
                        }
                    }
                    curX += de->advance;
                }
            }
            break;
        }
        if (e->bmp) {
            for (int j = 0; j < e->h; j++) {
                int py = baseline + e->yoff + j;
                if ((unsigned)py >= GFX_H) continue;
                for (int i = 0; i < e->w; i++) {
                    uint8_t ga = e->bmp[j * e->w + i];
                    if (!ga) continue;
                    uint8_t a = (uint8_t)(((uint32_t)ga * alpha + 127u) / 255u);
                    int px = curX + e->xoff + i;
                    blendPixel(px, py, cr, cg, cb, a);
                    if (bold) {
                        uint8_t a2 = (uint8_t)((uint32_t)a * 170u / 255u);
                        blendPixel(px + 1, py, cr, cg, cb, a2);
                    }
                }
            }
        }
        curX += e->advance + (bold ? 1 : 0);
    }
}

void gfxDrawText(int x, int y, const char *utf8, int sizePx,
                 uint32_t rgb, uint8_t alpha, int maxWidth) {
    drawTextInternal(x, y, utf8, sizePx, rgb, alpha, maxWidth, 0);
}

void gfxDrawTextBold(int x, int y, const char *utf8, int sizePx,
                     uint32_t rgb, uint8_t alpha, int maxWidth) {
    drawTextInternal(x, y, utf8, sizePx, rgb, alpha, maxWidth, 1);
}

void gfxDrawTextRight(int rightX, int y, const char *utf8, int sizePx,
                      uint32_t rgb, uint8_t alpha) {
    int w = gfxMeasureText(utf8, sizePx);
    drawTextInternal(rightX - w, y, utf8, sizePx, rgb, alpha, 0, 0);
}

void gfxDrawTextBoldRight(int rightX, int y, const char *utf8, int sizePx,
                          uint32_t rgb, uint8_t alpha) {
    int w = gfxMeasureText(utf8, sizePx);
    int extra = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) { nextCodepoint(&p); extra++; }
    drawTextInternal(rightX - (w + extra), y, utf8, sizePx, rgb, alpha, 0, 1);
}

void gfxDrawTextCenter(int cx, int y, const char *utf8, int sizePx,
                       uint32_t rgb, uint8_t alpha) {
    int w = gfxMeasureText(utf8, sizePx);
    drawTextInternal(cx - w / 2, y, utf8, sizePx, rgb, alpha, 0, 0);
}

void gfxDrawTextBoldCenter(int cx, int y, const char *utf8, int sizePx,
                           uint32_t rgb, uint8_t alpha) {
    int w = gfxMeasureText(utf8, sizePx);
    // Approximate extra width from +1px bold tracking
    int extra = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) { nextCodepoint(&p); extra++; }
    drawTextInternal(cx - (w + extra) / 2, y, utf8, sizePx, rgb, alpha, 0, 1);
}

// ---------------------------------------------------------------------------
// 24-bit BMP writer for desktop preview / visual verification
// ---------------------------------------------------------------------------
int gfxSaveBmp(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;

    uint32_t rowBytes = (uint32_t)(GFX_W * 3);
    uint32_t imgSize = rowBytes * GFX_H;
    uint32_t fileSize = 54 + imgSize;

    unsigned char hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (unsigned char)(fileSize & 0xFF);
    hdr[3] = (unsigned char)((fileSize >> 8) & 0xFF);
    hdr[4] = (unsigned char)((fileSize >> 16) & 0xFF);
    hdr[5] = (unsigned char)((fileSize >> 24) & 0xFF);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (unsigned char)(GFX_W & 0xFF);
    hdr[19] = (unsigned char)((GFX_W >> 8) & 0xFF);
    hdr[22] = (unsigned char)(GFX_H & 0xFF);
    hdr[23] = (unsigned char)((GFX_H >> 8) & 0xFF);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (unsigned char)(imgSize & 0xFF);
    hdr[35] = (unsigned char)((imgSize >> 8) & 0xFF);
    hdr[36] = (unsigned char)((imgSize >> 16) & 0xFF);
    hdr[37] = (unsigned char)((imgSize >> 24) & 0xFF);

    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) { fclose(f); return 0; }

    unsigned char row[GFX_W * 3];
    for (int y = GFX_H - 1; y >= 0; y--) {
        const uint32_t *src = &g_fb[y * GFX_W];
        for (int x = 0; x < GFX_W; x++) {
            uint32_t px = src[x];
            row[x * 3 + 0] = (unsigned char)((px >> 16) & 0xFF); // B
            row[x * 3 + 1] = (unsigned char)((px >> 8) & 0xFF);  // G
            row[x * 3 + 2] = (unsigned char)(px & 0xFF);         // R
        }
        if (fwrite(row, 1, sizeof(row), f) != sizeof(row)) { fclose(f); return 0; }
    }
    fclose(f);
    return 1;
}
