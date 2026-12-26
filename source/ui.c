#include "ui.h"
#include "gfx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Theme palette (matched to icon.jpg: deep navy + neon cyan + gold pins)
// ---------------------------------------------------------------------------
#define COL_BG_TOP      0x060D26
#define COL_BG_BOT      0x0B1942
#define COL_HEADER      0x081334
#define COL_CARD        0x10214B
#define COL_CARD_BORDER 0x1E3A72
#define COL_SUBCARD     0x0B1738
#define COL_SUB_BORDER  0x183060

#define COL_CYAN        0x00DCFF
#define COL_CYAN_SOFT   0x5BEBFF
#define COL_CYAN_DIM    0x0E3A5C
#define COL_BLUE_ACCENT 0x3A8DFF
#define COL_GOLD        0xF6C445
#define COL_AMBER       0xF5B731

#define COL_GOOD        0x2EE59D
#define COL_GOOD_BG     0x0D3934
#define COL_WARN        0xF5B731
#define COL_WARN_BG     0x3B2D13
#define COL_POOR        0xFF5A72
#define COL_POOR_BG     0x411629

#define COL_TEXT        0xF3F8FF
#define COL_TEXT_SUB    0x95B2DA
#define COL_TEXT_MUTED  0x617DA8
#define COL_DARK_INK    0x06122B

static const char *tr(const UiState *st, const char *ja, const char *en) {
    return (st && st->lang == UI_LANG_JA) ? ja : en;
}

static void drawBackground(void) {
    gfxClearGradient(COL_BG_TOP, COL_BG_BOT);
    gfxRadialGlow(210.0f, 180.0f, 340.0f, COL_CYAN, 20);
    gfxRadialGlow(1080.0f, 120.0f, 280.0f, COL_BLUE_ACCENT, 16);
}

static void drawCard(int x, int y, int w, int h, int radius) {
    gfxFillRoundedRect(x, y, w, h, radius, COL_CARD, 245);
    gfxStrokeRoundedRect(x, y, w, h, radius, 1.4f, COL_CARD_BORDER, 220);
}

static void drawSubCard(int x, int y, int w, int h, int radius) {
    gfxFillRoundedRect(x, y, w, h, radius, COL_SUBCARD, 255);
    gfxStrokeRoundedRect(x, y, w, h, radius, 1.0f, COL_SUB_BORDER, 200);
}

// ---------------------------------------------------------------------------
// Header bar (y = 0..74)
// ---------------------------------------------------------------------------
static void drawHeader(const UiState *st, const char *cardLabel,
                       int hasCap, double totalGiB, int showControls) {
    gfxFillRect(0, 0, GFX_W, 74, COL_HEADER, 250);
    gfxFillRect(0, 74, GFX_W, 2, COL_CARD_BORDER, 200);

    // Brand logo + title + version pill
    gfxDrawBrandLogo(24, 15, 44);
    gfxDrawTextBold(80, 17, "SDCardProbe", 28, COL_TEXT, 255, 220);

    gfxFillRoundedRect(262, 24, 62, 26, 13, COL_CYAN_DIM, 255);
    gfxStrokeRoundedRect(262, 24, 62, 26, 13, 1.0f, COL_CYAN, 170);
    gfxDrawTextBoldCenter(293, 29, "v2.0", 15, COL_CYAN_SOFT, 255);

    // Card label badge in center
    if (cardLabel && cardLabel[0]) {
        int bx = 344, by = 17, bw = 412, bh = 40;
        gfxFillRoundedRect(bx, by, bw, bh, 12, COL_SUBCARD, 255);
        gfxStrokeRoundedRect(bx, by, bw, bh, 12, 1.1f, COL_SUB_BORDER, 255);
        gfxDrawMicroSdIcon(bx + 12, by + 8, 20, 24, 0x00BBE8, 0x7CF4FF, COL_GOLD);
        gfxDrawTextBold(bx + 42, by + 10, cardLabel, 19, COL_TEXT, 255, hasCap ? 250 : 350);
        if (hasCap) {
            char capStr[48];
            snprintf(capStr, sizeof(capStr), "%.1f GiB", totalGiB);
            gfxFillRoundedRect(bx + bw - 108, by + 7, 98, 26, 10, 0x132859, 255);
            gfxDrawTextCenter(bx + bw - 59, by + 12, capStr, 15, COL_CYAN_SOFT, 255);
        }
    }

    if (showControls) {
        // Tab switcher pill (x = 784..1132, y = 17..57)
        int tx = 784, ty = 17, tw = 348, th = 40;
        gfxFillRoundedRect(tx, ty, tw, th, 20, COL_SUBCARD, 255);
        gfxStrokeRoundedRect(tx, ty, tw, th, 20, 1.2f, COL_CARD_BORDER, 255);

        int half = tw / 2;
        if (st->tab == UI_TAB_DASHBOARD) {
            gfxFillRoundedRectGradientH(tx + 3, ty + 3, half - 4, th - 6, 17, COL_CYAN, 0x2CE6C8, 255);
            gfxDrawTextBoldCenter(tx + half / 2, ty + 11,
                                  tr(st, "ダッシュボード", "Dashboard"), 17, COL_DARK_INK, 255);
            gfxDrawTextCenter(tx + half + half / 2, ty + 11,
                              tr(st, "詳細ログ", "Raw Log"), 17, COL_TEXT_SUB, 255);
        } else {
            gfxDrawTextCenter(tx + half / 2, ty + 11,
                              tr(st, "ダッシュボード", "Dashboard"), 17, COL_TEXT_SUB, 255);
            gfxFillRoundedRectGradientH(tx + half + 1, ty + 3, half - 4, th - 6, 17, COL_CYAN, 0x2CE6C8, 255);
            gfxDrawTextBoldCenter(tx + half + half / 2, ty + 11,
                                  tr(st, "詳細ログ", "Raw Log"), 17, COL_DARK_INK, 255);
        }

        // Language toggle pill (x = 1148..1256, y = 17..57)
        int lx = 1148, ly = 17, lw = 108, lh = 40;
        gfxFillRoundedRect(lx, ly, lw, lh, 20, COL_SUBCARD, 255);
        gfxStrokeRoundedRect(lx, ly, lw, lh, 20, 1.2f, COL_CYAN, 170);
        gfxDrawTextBoldCenter(lx + lw / 2, ly + 11,
                              st->lang == UI_LANG_JA ? "日本語" : "English", 16, COL_CYAN_SOFT, 255);
    } else {
        // Show language indicator on right during running / prompt
        int lx = 1156, ly = 21, lw = 100, lh = 32;
        gfxFillRoundedRect(lx, ly, lw, lh, 16, COL_SUBCARD, 255);
        gfxStrokeRoundedRect(lx, ly, lw, lh, 16, 1.0f, COL_SUB_BORDER, 220);
        gfxDrawTextCenter(lx + lw / 2, ly + 8,
                          st->lang == UI_LANG_JA ? "日本語" : "English", 15, COL_TEXT_SUB, 255);
    }
}

// ---------------------------------------------------------------------------
// Footer button guide (y = 666..720)
// ---------------------------------------------------------------------------
static int measureKeyChipWidth(const char *btn, const char *labelText) {
    int btnW = gfxMeasureText(btn, 15) + 18;
    if (btnW < 34) btnW = 34;
    int lblW = gfxMeasureText(labelText, 16);
    return btnW + 8 + lblW + 14;
}

static int drawKeyChip(int x, int y, const char *btn, const char *labelText, uint32_t accentRgb) {
    int btnW = gfxMeasureText(btn, 15) + 18;
    if (btnW < 34) btnW = 34;
    int totalW = measureKeyChipWidth(btn, labelText);

    gfxFillRoundedRect(x, y, btnW, 28, 14, 0x162C5E, 255);
    gfxStrokeRoundedRect(x, y, btnW, 28, 14, 1.1f, accentRgb, 200);
    gfxDrawTextBoldCenter(x + btnW / 2, y + 6, btn, 15, accentRgb, 255);
    gfxDrawText(x + btnW + 8, y + 6, labelText, 16, COL_TEXT_SUB, 255, 0);
    return x + totalW + 10;
}

static void drawFooterResult(const UiState *st) {
    gfxFillRect(0, 664, GFX_W, 56, COL_HEADER, 245);
    gfxFillRect(0, 664, GFX_W, 1, COL_CARD_BORDER, 200);

    int x = 24;
    int y = 678;
    x = drawKeyChip(x, y, "L / R", tr(st, "表示切替", "Switch Tab"), COL_CYAN);
    if (st->tab == UI_TAB_LOG) {
        x = drawKeyChip(x, y, "↑↓", tr(st, "スクロール", "Scroll"), COL_CYAN_SOFT);
        x = drawKeyChip(x, y, "ZL/ZR", tr(st, "ページ", "Page"), COL_CYAN_SOFT);
    }
    x = drawKeyChip(x, y, "Y", tr(st, "再測定", "Re-run"), COL_GOOD);
    x = drawKeyChip(x, y, "X", tr(st, "カード名変更", "Rename Card"), COL_GOLD);
    x = drawKeyChip(x, y, "-", tr(st, "JP / EN", "JP / EN"), COL_BLUE_ACCENT);

    // Right-aligned Exit chip
    const char *exitLbl = tr(st, "終了", "Exit");
    int exitW = measureKeyChipWidth("+", exitLbl);
    drawKeyChip(GFX_W - 24 - exitW, y, "+", exitLbl, COL_POOR);
}

// ---------------------------------------------------------------------------
// Prompt screen (shown behind swkbd while entering card name)
// ---------------------------------------------------------------------------
void uiRenderPrompt(const UiState *st, const char *presetLabel) {
    drawBackground();
    drawHeader(st, (presetLabel && presetLabel[0]) ? presetLabel : NULL, 0, 0.0, 0);

    int cx = GFX_W / 2;
    drawCard(240, 175, 800, 380, 22);
    gfxRadialGlow((float)cx, 275.0f, 150.0f, COL_CYAN, 28);

    gfxDrawBrandLogo(cx - 44, 212, 88);
    gfxDrawTextBoldCenter(cx, 322,
        tr(st, "SD カード名を入力してください", "Enter SD Card Name / Brand"),
        28, COL_TEXT, 255);
    gfxDrawTextCenter(cx, 366,
        tr(st, "ソフトウェアキーボードが開きます (例: SanDisk-512G)",
               "Opening software keyboard (e.g. SanDisk-512G)"),
        19, COL_TEXT_SUB, 255);

    char sub[128];
    const char *fallback = (presetLabel && presetLabel[0]) ? presetLabel : "unknown";
    snprintf(sub, sizeof(sub),
        tr(st, "キャンセル / 空入力時は \"%s\" を使用して測定を開始します",
               "Cancel or leave empty to continue with \"%s\""),
        fallback);
    gfxFillRoundedRect(320, 418, 640, 42, 12, COL_SUBCARD, 255);
    gfxStrokeRoundedRect(320, 418, 640, 42, 12, 1.0f, COL_SUB_BORDER, 255);
    gfxDrawTextCenter(cx, 430, sub, 16, COL_CYAN_SOFT, 255);

    gfxDrawTextCenter(cx, 492,
        tr(st, "※ 本体データへの書き込みは一切行いません（自フォルダ内の計測のみ）",
               "* Read-only to console data (writes only inside own SD folder)"),
        15, COL_TEXT_MUTED, 255);
}

// ---------------------------------------------------------------------------
// Live measurement screen
// ---------------------------------------------------------------------------
static void drawWaveformCanvas(int x, int y, int w, int h,
                               const float *samples, int count, float maxVal,
                               uint32_t lineRgb, const char *unitLbl) {
    drawSubCard(x, y, w, h, 14);

    // Subtle horizontal grid lines
    for (int g = 1; g <= 3; g++) {
        int gy = y + h * g / 4;
        gfxFillRect(x + 12, gy, w - 24, 1, 0x1A3363, 180);
    }

    // Center baseline if no samples yet
    if (count < 2 || maxVal <= 0.0f) {
        int midY = y + h / 2;
        gfxDrawLine((float)(x + 18), (float)midY, (float)(x + w - 18), (float)midY, 2.0f, lineRgb, 120);
        return;
    }

    float scaleMax = maxVal * 1.15f;
    if (scaleMax < 1.0f) scaleMax = 1.0f;

    int padL = 18, padR = 18, padT = 20, padB = 20;
    float plotW = (float)(w - padL - padR);
    float plotH = (float)(h - padT - padB);
    int nSlots = PROBE_WAVE_POINTS;
    if (count > nSlots) count = nSlots;

    // Draw soft glow + crisp waveform segments
    for (int i = 0; i < count - 1; i++) {
        float t0 = (float)i / (float)(nSlots - 1);
        float t1 = (float)(i + 1) / (float)(nSlots - 1);
        float v0 = samples[i] / scaleMax;
        float v1 = samples[i + 1] / scaleMax;
        if (v0 > 1.0f) v0 = 1.0f;
        if (v1 > 1.0f) v1 = 1.0f;
        if (v0 < 0.0f) v0 = 0.0f;
        if (v1 < 0.0f) v1 = 0.0f;

        float x0 = (float)(x + padL) + t0 * plotW;
        float y0 = (float)(y + padT) + (1.0f - v0) * plotH;
        float x1 = (float)(x + padL) + t1 * plotW;
        float y1 = (float)(y + padT) + (1.0f - v1) * plotH;

        gfxDrawLine(x0, y0, x1, y1, 6.0f, lineRgb, 40);
        gfxDrawLine(x0, y0, x1, y1, 2.4f, lineRgb, 240);
    }

    // Highlight latest point
    {
        float tLast = (float)(count - 1) / (float)(nSlots - 1);
        float vLast = samples[count - 1] / scaleMax;
        if (vLast > 1.0f) vLast = 1.0f;
        if (vLast < 0.0f) vLast = 0.0f;
        float lx = (float)(x + padL) + tLast * plotW;
        float ly = (float)(y + padT) + (1.0f - vLast) * plotH;
        gfxFillCircle(lx, ly, 7.0f, lineRgb, 75);
        gfxFillCircle(lx, ly, 3.8f, 0xFFFFFF, 255);
    }

    // Max scale hint in top-right
    char scaleTxt[48];
    snprintf(scaleTxt, sizeof(scaleTxt), "max %.0f %s", scaleMax, unitLbl);
    gfxDrawTextRight(x + w - 14, y + 6, scaleTxt, 13, COL_TEXT_MUTED, 255);
}

void uiRenderProgress(const UiState *st, const char *cardLabel, const ProbeProgress *prog) {
    drawBackground();
    drawHeader(st, cardLabel, prog->hasCapacity, prog->totalGiB, 0);

    // 4-step indicator bar (y = 92..156)
    const char *stepNamesJa[4] = {
        "1. 容量・情報", "2. 書き込み (256 MiB)", "3. 連続読込 (×3)", "4. ランダム読込 (×2000)"
    };
    const char *stepNamesEn[4] = {
        "1. Capacity & Info", "2. Write (256 MiB)", "3. Seq Read (x3)", "4. Random Read (x2000)"
    };
    int curStep = 0;
    if (prog->phase == PROBE_PHASE_WRITE) curStep = 1;
    else if (prog->phase == PROBE_PHASE_READ) curStep = 2;
    else if (prog->phase == PROBE_PHASE_RANDOM) curStep = 3;
    else if (prog->phase == PROBE_PHASE_DONE) curStep = 4;

    int stepW = 294, stepGap = 18, sx0 = 24;
    for (int i = 0; i < 4; i++) {
        int sx = sx0 + i * (stepW + stepGap);
        int sy = 94, sh = 56;
        int done = (i < curStep);
        int active = (i == curStep);
        uint32_t bg = active ? 0x132E61 : COL_CARD;
        uint32_t border = done ? COL_GOOD : (active ? COL_CYAN : COL_CARD_BORDER);
        gfxFillRoundedRect(sx, sy, stepW, sh, 14, bg, 255);
        gfxStrokeRoundedRect(sx, sy, stepW, sh, 14, active ? 2.0f : 1.2f, border, active ? 255 : 200);

        // Status dot
        uint32_t dotCol = done ? COL_GOOD : (active ? COL_CYAN : COL_TEXT_MUTED);
        gfxFillCircle((float)(sx + 22), (float)(sy + sh / 2), 6.0f, dotCol, 255);
        const char *sname = (st->lang == UI_LANG_JA) ? stepNamesJa[i] : stepNamesEn[i];
        gfxDrawTextBold(sx + 38, sy + 18, sname, 17,
                        (done || active) ? COL_TEXT : COL_TEXT_MUTED, 255, stepW - 48);
    }

    // Main live progress card (x = 24..1256, y = 168..540)
    drawCard(24, 168, 1232, 372, 20);

    const char *phaseTitle = tr(st, "SD カード情報を取得中...", "Collecting SD card info...");
    char liveMain[64] = "--";
    char liveUnit[32] = "";
    char liveSub[128] = "";
    uint32_t waveCol = COL_CYAN;
    const char *waveUnit = "MiB/s";

    if (prog->phase == PROBE_PHASE_WRITE) {
        phaseTitle = tr(st, "シーケンシャル書き込み測定中 (256 MiB)", "Measuring Sequential Write (256 MiB)");
        snprintf(liveMain, sizeof(liveMain), "%.1f", prog->liveSpeedMibs);
        snprintf(liveUnit, sizeof(liveUnit), "MiB/s");
        snprintf(liveSub, sizeof(liveSub), "%s",
                 tr(st, "1 MiB バッファで書き込み中（完了時に fsync + close を含めて算出）",
                        "Writing 1 MiB blocks (fsync + close included upon completion)"));
        waveCol = COL_GOLD;
        waveUnit = "MiB/s";
    } else if (prog->phase == PROBE_PHASE_READ) {
        phaseTitle = tr(st, "シーケンシャル読み込み測定中 (256 MiB × 3)", "Measuring Sequential Read (256 MiB x 3)");
        snprintf(liveMain, sizeof(liveMain), "%.1f", prog->liveSpeedMibs);
        snprintf(liveUnit, sizeof(liveUnit), "MiB/s");
        snprintf(liveSub, sizeof(liveSub),
                 tr(st, "パス %d / 3 を読み込み中（3 回の中央値を採用）",
                        "Reading pass %d / 3 (median of 3 passes reported)"),
                 prog->readPass > 0 ? prog->readPass : 1);
        waveCol = COL_CYAN;
        waveUnit = "MiB/s";
    } else if (prog->phase == PROBE_PHASE_RANDOM) {
        phaseTitle = tr(st, "ランダム読み応答測定中 (4 KiB × 2000)", "Measuring Random Read Response (4 KiB x 2000)");
        snprintf(liveMain, sizeof(liveMain), "%.1f", prog->liveAvgUs);
        snprintf(liveUnit, sizeof(liveUnit), "µs avg");
        snprintf(liveSub, sizeof(liveSub),
                 tr(st, "完了サンプル: %d / %d  —  kaiHEN 起動率に最も相関する重要指標",
                        "Samples: %d / %d  —  Key metric correlated with kaiHEN boot rate"),
                 prog->randDone, prog->randTotal > 0 ? prog->randTotal : 2000);
        waveCol = (prog->liveAvgUs <= 300.0) ? COL_GOOD :
                  (prog->liveAvgUs < 600.0)  ? COL_WARN : COL_POOR;
        waveUnit = "µs";
    }

    // Left panel inside main card: phase title, live hero number, progress bar
    gfxDrawTextBold(56, 194, phaseTitle, 24, COL_TEXT, 255, 620);
    gfxDrawText(56, 228, liveSub, 16, COL_TEXT_SUB, 255, 620);

    gfxDrawTextBold(56, 282, liveMain, 68, waveCol, 255, 360);
    int numW = gfxMeasureText(liveMain, 68) + 22;
    gfxDrawTextBold(56 + numW, 318, liveUnit, 24, COL_TEXT_SUB, 255, 180);

    // Phase progress bar
    int barX = 56, barY = 414, barW = 540, barH = 20;
    gfxFillRoundedRect(barX, barY, barW, barH, 10, COL_SUBCARD, 255);
    gfxStrokeRoundedRect(barX, barY, barW, barH, 10, 1.0f, COL_SUB_BORDER, 255);
    int fillW = (int)(prog->phaseProgress * (float)barW + 0.5f);
    if (fillW < 12 && prog->phaseProgress > 0.01f) fillW = 12;
    if (fillW > barW) fillW = barW;
    if (fillW > 0) {
        gfxFillRoundedRectGradientH(barX, barY, fillW, barH, 10, COL_CYAN, waveCol, 255);
    }
    char pctStr[32];
    snprintf(pctStr, sizeof(pctStr), "%d%%", (int)(prog->phaseProgress * 100.0f + 0.5f));
    gfxDrawTextBold(barX + barW + 16, barY - 1, pctStr, 20, COL_TEXT, 255, 80);

    // Overall progress text
    char ovStr[64];
    snprintf(ovStr, sizeof(ovStr), tr(st, "全体進捗: %d%%", "Overall Progress: %d%%"),
             (int)(prog->overallProgress * 100.0f + 0.5f));
    gfxDrawText(barX, barY + 34, ovStr, 16, COL_TEXT_MUTED, 255, 360);

    // Right panel inside main card: Live waveform canvas
    gfxDrawTextBold(660, 198,
                    prog->phase == PROBE_PHASE_RANDOM
                        ? tr(st, "ライブ応答波形 (µs)", "Live Latency Waveform (µs)")
                        : tr(st, "ライブ速度波形 (MiB/s)", "Live Throughput Waveform (MiB/s)"),
                    17, COL_TEXT_SUB, 255, 420);
    drawWaveformCanvas(660, 228, 564, 282, prog->wave, prog->waveCount,
                       prog->waveMax, waveCol, waveUnit);

    // Bottom live summary tiles (y = 556..648)
    int tileW = 398, tileGap = 19, ty = 556, th = 90;
    // Tile 1: Capacity
    drawCard(24, ty, tileW, th, 16);
    gfxDrawText(44, ty + 14, tr(st, "SD 容量", "SD Capacity"), 15, COL_TEXT_MUTED, 255, 200);
    if (prog->hasCapacity) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.1f GiB  (%.1f%%)", prog->totalGiB, prog->usedPct);
        gfxDrawTextBold(44, ty + 42, buf, 22, COL_TEXT, 255, tileW - 40);
    } else {
        gfxDrawText(44, ty + 44, "--", 22, COL_TEXT_MUTED, 255, 100);
    }

    // Tile 2: Write Speed
    drawCard(24 + tileW + tileGap, ty, tileW, th, 16);
    gfxDrawText(44 + tileW + tileGap, ty + 14, tr(st, "書き込み速度 (256 MiB)", "Write Speed (256 MiB)"),
                15, COL_TEXT_MUTED, 255, 280);
    if (prog->writeDone) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.2f MiB/s", prog->writeMibs);
        gfxDrawTextBold(44 + tileW + tileGap, ty + 42, buf, 24, COL_GOLD, 255, tileW - 40);
    } else {
        gfxDrawText(44 + tileW + tileGap, ty + 44,
                    prog->phase == PROBE_PHASE_WRITE ? tr(st, "測定中...", "Measuring...") : "--",
                    20, COL_TEXT_MUTED, 255, 200);
    }

    // Tile 3: Sequential Read
    int tx3 = 24 + (tileW + tileGap) * 2;
    drawCard(tx3, ty, tileW, th, 16);
    gfxDrawText(tx3 + 20, ty + 14, tr(st, "連続読み込み (中央値)", "Sequential Read (Median)"),
                15, COL_TEXT_MUTED, 255, 280);
    if (prog->readDonePasses == 3) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.2f MiB/s", prog->readMedianMibs);
        gfxDrawTextBold(tx3 + 20, ty + 42, buf, 24, COL_CYAN, 255, tileW - 40);
    } else if (prog->phase == PROBE_PHASE_READ) {
        char buf[64];
        snprintf(buf, sizeof(buf), tr(st, "パス %d / 3 測定中...", "Pass %d / 3..."), prog->readPass);
        gfxDrawText(tx3 + 20, ty + 44, buf, 20, COL_CYAN_SOFT, 255, 240);
    } else {
        gfxDrawText(tx3 + 20, ty + 44, "--", 20, COL_TEXT_MUTED, 255, 100);
    }

    // Footer status note during benchmark
    gfxFillRect(0, 664, GFX_W, 56, COL_HEADER, 245);
    gfxFillRect(0, 664, GFX_W, 1, COL_CARD_BORDER, 200);
    gfxDrawTextCenter(GFX_W / 2, 683,
        tr(st, "測定中です... 終了後に bench.tmp は自動で削除されます",
               "Benchmark in progress... bench.tmp is automatically deleted upon completion"),
        16, COL_TEXT_SUB, 255);
}

// ---------------------------------------------------------------------------
// Dashboard helpers
// ---------------------------------------------------------------------------
static uint32_t latencyColor(double avgUs) {
    if (avgUs <= 300.0) return COL_GOOD;
    if (avgUs < 600.0)  return COL_WARN;
    return COL_POOR;
}

static uint32_t latencyBgColor(double avgUs) {
    if (avgUs <= 300.0) return COL_GOOD_BG;
    if (avgUs < 600.0)  return COL_WARN_BG;
    return COL_POOR_BG;
}

static const char *latencyBadgeText(const UiState *st, double avgUs) {
    if (avgUs <= 300.0) return tr(st, "良好  (<= 300 µs)", "GOOD  (<= 300 µs)");
    if (avgUs < 600.0)  return tr(st, "境界  (~400 µs)",   "BORDERLINE  (~400 µs)");
    return tr(st, "不利  (>= 600 µs)", "POOR  (>= 600 µs)");
}

static void drawRandomGauge(const UiState *st, float cx, float cy, const ProbeResult *res) {
    const float r = 98.0f;
    const float thick = 16.0f;
    const float startDeg = 145.0f;
    const float spanDeg = 250.0f;
    const double maxScaleUs = 800.0;

    // 3 background reference zones (0-300 good, 300-600 borderline, 600-800 poor)
    float deg300 = startDeg + (float)(300.0 / maxScaleUs) * spanDeg;
    float deg600 = startDeg + (float)(600.0 / maxScaleUs) * spanDeg;
    float endDeg = startDeg + spanDeg;

    gfxDrawArc(cx, cy, r, thick, startDeg, deg300 - 2.0f, COL_GOOD, 55, 0);
    gfxDrawArc(cx, cy, r, thick, deg300 + 2.0f, deg600 - 2.0f, COL_WARN, 55, 0);
    gfxDrawArc(cx, cy, r, thick, deg600 + 2.0f, endDeg, COL_POOR, 55, 0);

    // Subtle inner tick marks (echoing icon.jpg speedometer)
    for (int t = 0; t <= 16; t++) {
        float ang = (startDeg + spanDeg * (float)t / 16.0f) * (float)(3.14159265 / 180.0);
        int major = (t % 4 == 0);
        float r0 = r - (major ? 18.0f : 14.0f);
        float r1 = r - 9.0f;
        gfxDrawLine(cx + cosf(ang) * r0, cy + sinf(ang) * r0,
                    cx + cosf(ang) * r1, cy + sinf(ang) * r1,
                    major ? 2.0f : 1.2f, COL_CYAN_SOFT, major ? 150 : 80);
    }

    if (res->randCount > 0) {
        double clamped = res->randAvgUs;
        if (clamped < 0.0) clamped = 0.0;
        if (clamped > maxScaleUs) clamped = maxScaleUs;
        float valDeg = startDeg + (float)(clamped / maxScaleUs) * spanDeg;
        uint32_t col = latencyColor(res->randAvgUs);

        // Soft glow arc + active arc
        gfxDrawArc(cx, cy, r, thick + 6.0f, startDeg, valDeg, col, 45, 1);
        gfxDrawArc(cx, cy, r, thick, startDeg, valDeg, col, 255, 1);

        // Bright indicator tip
        float tipRad = valDeg * (float)(3.14159265 / 180.0);
        float tx = cx + cosf(tipRad) * r;
        float ty = cy + sinf(tipRad) * r;
        gfxFillCircle(tx, ty, 9.5f, col, 95);
        gfxFillCircle(tx, ty, 5.0f, 0xFFFFFF, 255);

        // Center readout
        char numBuf[32];
        snprintf(numBuf, sizeof(numBuf), "%.1f", res->randAvgUs);
        gfxDrawTextBoldCenter((int)cx, (int)cy - 34, numBuf, 44, COL_TEXT, 255);
        gfxDrawTextBoldCenter((int)cx, (int)cy + 16, "µs  avg", 18, col, 255);

        // Tendency badge below gauge
        const char *badge = latencyBadgeText(st, res->randAvgUs);
        int bw = gfxMeasureText(badge, 16) + 38;
        if (bw < 194) bw = 194;
        int bx = (int)cx - bw / 2;
        int by = (int)cy + 70;
        gfxFillRoundedRect(bx, by, bw, 34, 17, latencyBgColor(res->randAvgUs), 255);
        gfxStrokeRoundedRect(bx, by, bw, 34, 17, 1.4f, col, 230);
        gfxFillCircle((float)(bx + 18), (float)(by + 17), 5.0f, col, 255);
        gfxDrawTextBold(bx + 30, by + 8, badge, 16, col, 255, bw - 36);
    } else {
        gfxDrawTextBoldCenter((int)cx, (int)cy - 18, "N/A", 36, COL_TEXT_MUTED, 255);
        gfxDrawTextCenter((int)cx, (int)cy + 26, tr(st, "取得不可", "Unavailable"), 16, COL_TEXT_MUTED, 255);
    }

    // Scale min/max labels neatly tucked inside arc ends (zero overlap with caps)
    gfxDrawTextCenter((int)(cx - 48.0f), (int)(cy + 46.0f), "0", 13, COL_TEXT_MUTED, 255);
    gfxDrawTextCenter((int)(cx + 48.0f), (int)(cy + 46.0f), "800+", 13, COL_TEXT_MUTED, 255);
}

static void drawHistogram(const UiState *st, int x, int y, int w, int h, const ProbeResult *res) {
    drawCard(x, y, w, h, 18);

    gfxDrawTextBold(x + 22, y + 16,
                    tr(st, "レイテンシ分布ヒストグラム (4 KiB × 2000)",
                           "Latency Distribution Histogram (4 KiB x 2000)"),
                    19, COL_TEXT, 255, 450);

    // Legend top right
    int lx = x + w - 210;
    gfxFillRect(lx, y + 23, 14, 3, COL_CYAN, 255);
    gfxDrawText(lx + 20, y + 16, "avg", 14, COL_CYAN_SOFT, 255, 60);
    gfxFillRect(lx + 78, y + 23, 14, 3, COL_AMBER, 255);
    gfxDrawText(lx + 98, y + 16, "p95", 14, COL_AMBER, 255, 60);

    int px = x + 28, py = y + 52, pw = w - 56, ph = h - 86;
    drawSubCard(px - 6, py - 4, pw + 12, ph + 8, 12);

    // Subtle horizontal grid
    for (int g = 1; g <= 3; g++) {
        int gy = py + ph * g / 4;
        gfxFillRect(px, gy, pw, 1, 0x1A3260, 170);
    }

    if (res->randCount > 0 && res->histMaxCount > 0) {
        int bins = PROBE_HIST_BINS;
        float slotW = (float)pw / (float)bins;
        int barW = (int)(slotW - 4.0f);
        if (barW < 4) barW = 4;

        for (int i = 0; i < bins; i++) {
            int cnt = res->histCounts[i];
            if (cnt <= 0) continue;
            float frac = (float)cnt / (float)res->histMaxCount;
            int bh = (int)(frac * (float)(ph - 8) + 0.5f);
            if (bh < 3) bh = 3;
            int bx = px + (int)((float)i * slotW + (slotW - (float)barW) * 0.5f);
            int by = py + ph - bh;

            double midUs = ((double)i + 0.5) * PROBE_HIST_STEP_US;
            uint32_t barCol = (midUs <= 300.0) ? COL_GOOD :
                              (midUs < 600.0)  ? COL_WARN : COL_POOR;
            gfxFillRoundedRect(bx, by, barW, bh, 3, barCol, 220);
        }

        // avg and p95 vertical reference markers
        double maxAxisUs = (double)PROBE_HIST_BINS * PROBE_HIST_STEP_US; // 1000 us
        double avgClamped = res->randAvgUs > maxAxisUs ? maxAxisUs : res->randAvgUs;
        double p95Clamped = res->randP95Us > maxAxisUs ? maxAxisUs : res->randP95Us;
        int avgX = px + (int)(avgClamped / maxAxisUs * (double)pw + 0.5);
        int p95X = px + (int)(p95Clamped / maxAxisUs * (double)pw + 0.5);

        gfxFillRect(avgX, py, 2, ph, COL_CYAN, 240);
        gfxFillRect(p95X, py, 2, ph, COL_AMBER, 220);
    } else {
        gfxDrawTextCenter(px + pw / 2, py + ph / 2 - 10,
                          tr(st, "ランダム読みデータなし", "No random read samples"),
                          16, COL_TEXT_MUTED, 255);
    }

    // X-axis tick labels: 0, 200, 400, 600, 800, 1000+ µs
    const char *ticks[6] = { "0", "200", "400", "600", "800", "1000+ µs" };
    for (int i = 0; i < 6; i++) {
        int tx = px + (pw * i) / 5;
        if (i == 0) gfxDrawText(tx, py + ph + 8, ticks[i], 13, COL_TEXT_MUTED, 255, 60);
        else if (i == 5) gfxDrawTextRight(px + pw, py + ph + 8, ticks[i], 13, COL_TEXT_MUTED, 255);
        else gfxDrawTextCenter(tx, py + ph + 8, ticks[i], 13, COL_TEXT_MUTED, 255);
    }
}

static void drawDashboard(const UiState *st, const ProbeResult *res) {
    // -----------------------------------------------------------------------
    // Left Column (x = 24, w = 754)
    // -----------------------------------------------------------------------
    // 1. Random Read Hero Card (y = 88, h = 342)
    drawCard(24, 88, 754, 342, 20);
    gfxDrawTextBold(46, 106,
                    tr(st, "ランダム読み応答 (4 KiB × 2000)", "Random Read Response (4 KiB x 2000)"),
                    21, COL_TEXT, 255, 470);
    gfxDrawText(46, 134,
                tr(st, "kaiHEN 起動率との相関が見られる最重要指標（低いほど高速）",
                       "Key metric correlated with kaiHEN boot rate (lower = faster)"),
                14, COL_TEXT_SUB, 255, 560);

    // Top-right "KEY METRIC" tag
    gfxFillRoundedRect(646, 104, 112, 26, 13, COL_CYAN_DIM, 255);
    gfxStrokeRoundedRect(646, 104, 112, 26, 13, 1.0f, COL_CYAN, 180);
    gfxDrawTextBoldCenter(702, 109, tr(st, "最重要指標", "KEY METRIC"), 13, COL_CYAN_SOFT, 255);

    // Gauge on the left side of the hero card
    drawRandomGauge(st, 184.0f, 274.0f, res);

    // 2x2 Metric Tiles on the right side of the hero card (x = 344..756)
    int gx = 344, gy = 166, tileW = 198, tileH = 88, gapX = 16, gapY = 14;
    struct {
        const char *titleJa;
        const char *titleEn;
        char val[32];
        const char *unit;
        uint32_t col;
    } tiles[4] = {
        { "中央値 (Median)", "Median", "--", "µs", COL_TEXT },
        { "95%点 (p95)",     "p95",    "--", "µs", COL_AMBER },
        { "最大値 (Max)",    "Max",    "--", "µs", COL_TEXT_SUB },
        { "IOPS (4 KiB)",    "IOPS (4 KiB)", "--", "ops/s", COL_CYAN }
    };
    if (res->randCount > 0) {
        snprintf(tiles[0].val, sizeof(tiles[0].val), "%.1f", res->randMedUs);
        snprintf(tiles[1].val, sizeof(tiles[1].val), "%.1f", res->randP95Us);
        snprintf(tiles[2].val, sizeof(tiles[2].val), "%.1f", res->randMaxUs);
        snprintf(tiles[3].val, sizeof(tiles[3].val), "%.0f", res->randIops);
    }

    for (int i = 0; i < 4; i++) {
        int colIdx = i % 2;
        int rowIdx = i / 2;
        int tx = gx + colIdx * (tileW + gapX);
        int ty = gy + rowIdx * (tileH + gapY);
        drawSubCard(tx, ty, tileW, tileH, 14);
        gfxDrawText(tx + 16, ty + 12,
                    (st->lang == UI_LANG_JA) ? tiles[i].titleJa : tiles[i].titleEn,
                    14, COL_TEXT_MUTED, 255, tileW - 24);
        gfxDrawTextBold(tx + 16, ty + 38, tiles[i].val, 28, tiles[i].col, 255, tileW - 70);
        gfxDrawTextRight(tx + tileW - 14, ty + 50, tiles[i].unit, 14, COL_TEXT_MUTED, 255);
    }

    // Reference legend & disclaimer box (x = 344..756, y = 366..416)
    drawSubCard(344, 366, 412, 50, 12);
    gfxFillCircle(360.0f, 381.0f, 4.0f, COL_GOOD, 255);
    gfxDrawText(370, 373, tr(st, "<=300µs 良好", "<=300µs Good"), 13, COL_GOOD, 255, 118);
    gfxFillCircle(492.0f, 381.0f, 4.0f, COL_WARN, 255);
    gfxDrawText(502, 373, tr(st, "~400µs 境界", "~400µs Border"), 13, COL_WARN, 255, 122);
    gfxFillCircle(628.0f, 381.0f, 4.0f, COL_POOR, 255);
    gfxDrawText(638, 373, tr(st, ">=600µs 不利", ">=600µs Poor"), 13, COL_POOR, 255, 112);

    gfxDrawText(356, 395,
                tr(st, "※ 実測に基づく傾向であり起動保証ではありません",
                       "* Boot-rate tendency only, not a guarantee"),
                12, COL_TEXT_MUTED, 255, 392);

    // 2. Latency Histogram Card (y = 444, h = 208)
    drawHistogram(st, 24, 444, 754, 208, res);

    // -----------------------------------------------------------------------
    // Right Column (x = 794, w = 462)
    // -----------------------------------------------------------------------
    // 3. Sequential Speed Card (y = 88, h = 264)
    drawCard(794, 88, 462, 264, 20);
    gfxDrawTextBold(816, 106,
                    tr(st, "シーケンシャル速度 (256 MiB)", "Sequential Speed (256 MiB)"),
                    20, COL_TEXT, 255, 420);

    // Sequential Read block
    gfxDrawText(816, 144, tr(st, "読み込み (3 回中央値)", "Seq Read (Median of 3)"),
                15, COL_TEXT_SUB, 255, 220);
    if (res->readOkCount == 3) {
        char rbuf[48];
        snprintf(rbuf, sizeof(rbuf), "%.2f MiB/s", res->readMedianMibs);
        gfxDrawTextBoldRight(1234, 138, rbuf, 24, COL_CYAN, 255);
    } else {
        gfxDrawTextRight(1234, 142, tr(st, "取得不可", "Unavailable"), 18, COL_TEXT_MUTED, 255);
    }

    // Read progress bar (0..800 MiB/s scale)
    int sbX = 816, sbW = 418;
    gfxFillRoundedRect(sbX, 174, sbW, 14, 7, COL_SUBCARD, 255);
    if (res->readOkCount == 3) {
        float frac = (float)(res->readMedianMibs / 800.0);
        if (frac > 1.0f) frac = 1.0f;
        if (frac < 0.04f) frac = 0.04f;
        gfxFillRoundedRectGradientH(sbX, 174, (int)(frac * (float)sbW), 14, 7,
                                    COL_BLUE_ACCENT, COL_CYAN, 255);
    }

    // Pass 1 / 2 / 3 mini chips
    int chipW = 132, chipGap = 11;
    for (int p = 0; p < 3; p++) {
        int cxp = sbX + p * (chipW + chipGap);
        drawSubCard(cxp, 198, chipW, 30, 8);
        char ptxt[40];
        if (p < res->readOkCount) {
            snprintf(ptxt, sizeof(ptxt), "P%d: %.1f", p + 1, res->readMibs[p]);
            gfxDrawTextCenter(cxp + chipW / 2, 205, ptxt, 14, COL_TEXT_SUB, 255);
        } else {
            snprintf(ptxt, sizeof(ptxt), "P%d: --", p + 1);
            gfxDrawTextCenter(cxp + chipW / 2, 205, ptxt, 14, COL_TEXT_MUTED, 255);
        }
    }

    // Sequential Write block
    gfxDrawText(816, 246, tr(st, "書き込み (fsync+close 込)", "Write (fsync+close)"),
                15, COL_TEXT_SUB, 255, 240);
    if (res->writeOk) {
        char wbuf[48];
        snprintf(wbuf, sizeof(wbuf), "%.2f MiB/s", res->writeMibs);
        gfxDrawTextBoldRight(1234, 240, wbuf, 24, COL_GOLD, 255);
    } else {
        gfxDrawTextRight(1234, 244,
                         res->benchSkippedLowSpace
                             ? tr(st, "空き容量不足", "Low space")
                             : tr(st, "取得不可", "Unavailable"),
                         18, COL_POOR, 255);
    }

    gfxFillRoundedRect(sbX, 276, sbW, 14, 7, COL_SUBCARD, 255);
    if (res->writeOk) {
        float frac = (float)(res->writeMibs / 400.0);
        if (frac > 1.0f) frac = 1.0f;
        if (frac < 0.04f) frac = 0.04f;
        gfxFillRoundedRectGradientH(sbX, 276, (int)(frac * (float)sbW), 14, 7,
                                    0xD98A1A, COL_GOLD, 255);
    }

    gfxDrawText(816, 310,
                tr(st, "※ 概算値。連続読込速度と起動率の相関は確認されていません",
                       "* Approx. Sequential read shows no relation to boot rate"),
                13, COL_TEXT_MUTED, 255, 420);

    // 4. SD Card Info & Capacity Card (y = 368, h = 284)
    drawCard(794, 368, 462, 284, 20);
    gfxDrawTextBold(816, 386, tr(st, "SD カード情報・容量", "SD Card Info & Storage"),
                    20, COL_TEXT, 255, 420);

    // Capacity bar
    if (res->hasCapacity) {
        char capL[64], capR[64];
        double usedGiB = res->totalGiB - res->freeGiB;
        if (usedGiB < 0.0) usedGiB = 0.0;
        snprintf(capL, sizeof(capL), tr(st, "使用 %.1f / %.1f GiB", "Used %.1f / %.1f GiB"),
                 usedGiB, res->totalGiB);
        snprintf(capR, sizeof(capR), tr(st, "空き %.1f GiB (%.1f%%)", "Free %.1f GiB (%.1f%%)"),
                 res->freeGiB, res->usedPct);
        gfxDrawText(816, 420, capL, 14, COL_TEXT_SUB, 255, 210);
        gfxDrawTextRight(1234, 420, capR, 14, COL_CYAN_SOFT, 255);

        gfxFillRoundedRect(sbX, 444, sbW, 12, 6, COL_SUBCARD, 255);
        float frac = (float)(res->usedPct / 100.0);
        if (frac > 1.0f) frac = 1.0f;
        if (frac < 0.02f && res->usedPct > 0.0) frac = 0.02f;
        uint32_t capCol = res->usedPct > 90.0 ? COL_POOR : (res->usedPct > 75.0 ? COL_WARN : COL_CYAN);
        if (frac > 0.0f) {
            gfxFillRoundedRect(sbX, 444, (int)(frac * (float)sbW), 12, 6, capCol, 255);
        }
    } else {
        gfxDrawText(816, 424, tr(st, "容量: 取得不可", "Capacity: unavailable"), 15, COL_TEXT_MUTED, 255, 300);
    }

    // Metadata key-value rows
    int ry = 472;
    const int rowStep = 31;

    // Row 1: Format
    const char *fmtVal = tr(st, "取得不可 (API なし)", "Unavailable (no API)");
    uint32_t fmtCol = COL_TEXT_MUTED;
    if (res->formatEvidence == FORMAT_EXFAT_OVER_4G_FILE) {
        fmtVal = tr(st, "exFAT (4GiB超ファイル検出)", "exFAT (>4 GiB file)");
        fmtCol = COL_CYAN_SOFT;
    } else if (res->formatEvidence == FORMAT_EXFAT_OVER_2T_VOL) {
        fmtVal = tr(st, "exFAT (2TiB超容量)", "exFAT (>2 TiB volume)");
        fmtCol = COL_CYAN_SOFT;
    }
    gfxDrawText(816, ry, tr(st, "フォーマット", "Format"), 15, COL_TEXT_MUTED, 255, 140);
    gfxDrawTextRight(1234, ry, fmtVal, 15, fmtCol, 255);
    gfxFillRect(816, ry + 24, sbW, 1, 0x1A3260, 150);
    ry += rowStep;

    // Row 2: Cluster size
    char clusBuf[64];
    if (res->hasClusterSize) {
        snprintf(clusBuf, sizeof(clusBuf), "%lu B", res->clusterSize);
    } else {
        snprintf(clusBuf, sizeof(clusBuf), "%s", tr(st, "取得不可 (fsdev 制限)", "Unavailable (fsdev)"));
    }
    gfxDrawText(816, ry, tr(st, "クラスタサイズ", "Cluster Size"), 15, COL_TEXT_MUTED, 255, 150);
    gfxDrawTextRight(1234, ry, clusBuf, 15, res->hasClusterSize ? COL_TEXT : COL_TEXT_MUTED, 255);
    gfxFillRect(816, ry + 24, sbW, 1, 0x1A3260, 150);
    ry += rowStep;

    // Row 3: Bench file cleanup status
    const char *benchVal = tr(st, "未使用", "Not created");
    uint32_t benchCol = COL_TEXT_MUTED;
    if (res->benchDeleted == 1) {
        benchVal = tr(st, "削除済み (deleted)", "Deleted safely");
        benchCol = COL_GOOD;
    } else if (res->benchDeleted == 0) {
        benchVal = tr(st, "削除失敗 (DELETE FAILED)", "DELETE FAILED");
        benchCol = COL_POOR;
    }
    gfxDrawText(816, ry, tr(st, "ベンチ一時ファイル", "Bench Temp File"), 15, COL_TEXT_MUTED, 255, 170);
    gfxDrawTextRight(1234, ry, benchVal, 15, benchCol, 255);
    gfxFillRect(816, ry + 24, sbW, 1, 0x1A3260, 150);
    ry += rowStep;

    // Row 4: Label source
    const char *srcShort = tr(st, "未指定 (unknown)", "None (unknown)");
    if (res->labelSrcKind == LABEL_SRC_KEYBOARD)
        srcShort = tr(st, "キーボード入力 (保存済)", "Keyboard (saved)");
    else if (res->labelSrcKind == LABEL_SRC_CARD_TXT)
        srcShort = tr(st, "card.txt プリセット", "card.txt preset");
    gfxDrawText(816, ry, tr(st, "カード名取得元", "Label Source"), 15, COL_TEXT_MUTED, 255, 150);
    gfxDrawTextRight(1234, ry, srcShort, 15, COL_TEXT_SUB, 255);

    // Log file pill at bottom of Info card
    drawSubCard(816, 600, sbW, 38, 10);
    gfxFillRoundedRect(824, 608, 44, 22, 6, COL_CYAN_DIM, 255);
    gfxDrawTextBoldCenter(846, 611, "LOG", 13, COL_CYAN_SOFT, 255);
    gfxDrawText(878, 611, res->logFileName[0] ? res->logFileName : "(not saved)",
                14, COL_TEXT_SUB, 255, sbW - 72);
}

// ---------------------------------------------------------------------------
// Raw Log Viewer tab
// ---------------------------------------------------------------------------
int uiLogMaxScroll(const ProbeResult *res) {
    if (!res) return 0;
    int maxS = res->logLineCount - UI_LOG_VISIBLE_ROWS;
    return maxS > 0 ? maxS : 0;
}

static void drawRawLog(const UiState *st, const ProbeResult *res) {
    drawCard(24, 88, 1232, 564, 18);

    // Top metadata bar inside log card
    gfxFillRoundedRect(40, 102, 1200, 38, 10, COL_SUBCARD, 255);
    gfxDrawTextBold(56, 112, "LOG:", 15, COL_CYAN, 255, 50);
    gfxDrawText(104, 112, res->logPath[0] ? res->logPath : "(no log file)",
                15, COL_TEXT_SUB, 255, 920);

    int top = st->logScroll;
    int maxS = uiLogMaxScroll(res);
    if (top < 0) top = 0;
    if (top > maxS) top = maxS;
    int shownEnd = top + UI_LOG_VISIBLE_ROWS;
    if (shownEnd > res->logLineCount) shownEnd = res->logLineCount;

    char posTxt[64];
    snprintf(posTxt, sizeof(posTxt), "%d-%d / %d",
             res->logLineCount > 0 ? top + 1 : 0, shownEnd, res->logLineCount);
    gfxDrawTextRight(1224, 112, posTxt, 15, COL_CYAN_SOFT, 255);

    // Log lines container
    int lx = 40, ly = 152, lw = 1178, lh = 484;
    drawSubCard(lx, ly, lw, lh, 12);

    const int rowH = 23;
    for (int i = 0; i < UI_LOG_VISIBLE_ROWS && (top + i) < res->logLineCount; i++) {
        int lineIdx = top + i;
        const char *line = res->logLines[lineIdx];
        int ry = ly + 12 + i * rowH;

        uint32_t textCol = COL_TEXT;
        if (strstr(line, "avg:") != NULL) {
            gfxFillRoundedRect(lx + 8, ry - 2, lw - 16, rowH - 1, 5, COL_CYAN_DIM, 180);
            textCol = COL_CYAN_SOFT;
        } else if (strstr(line, "SD card diagnostics") != NULL ||
                   strstr(line, "SDCardProbe v") != NULL ||
                   strstr(line, "====") != NULL) {
            textCol = COL_CYAN;
        } else if (strstr(line, "Reference") != NULL) {
            textCol = COL_AMBER;
        } else if (strstr(line, "Bench file: deleted") != NULL || strcmp(line, "Done.") == 0) {
            textCol = COL_GOOD;
        } else if (strstr(line, "DELETE FAILED") != NULL) {
            textCol = COL_POOR;
        } else if (strstr(line, "unavailable") != NULL) {
            textCol = COL_TEXT_MUTED;
        }

        char numStr[12];
        snprintf(numStr, sizeof(numStr), "%2d", lineIdx + 1);
        gfxDrawTextRight(lx + 38, ry + 3, numStr, 13, COL_TEXT_MUTED, 200);
        gfxDrawText(lx + 52, ry + 2, line, 14, textCol, 255, lw - 66);
    }

    // Visual scrollbar on the right
    int sbX = lx + lw + 10;
    int sbY = ly + 4;
    int sbH = lh - 8;
    gfxFillRoundedRect(sbX, sbY, 10, sbH, 5, COL_SUBCARD, 255);
    if (res->logLineCount > 0) {
        float visRatio = (float)UI_LOG_VISIBLE_ROWS / (float)res->logLineCount;
        if (visRatio > 1.0f) visRatio = 1.0f;
        int thumbH = (int)(visRatio * (float)sbH);
        if (thumbH < 28) thumbH = 28;
        int thumbY = sbY;
        if (maxS > 0) {
            thumbY = sbY + (int)((float)top / (float)maxS * (float)(sbH - thumbH));
        }
        gfxFillRoundedRect(sbX, thumbY, 10, thumbH, 5, COL_CYAN, 210);
    }
}

void uiRenderResult(const UiState *st, const ProbeResult *res) {
    drawBackground();
    drawHeader(st, res->cardLabel, res->hasCapacity, res->totalGiB, 1);

    if (st->tab == UI_TAB_DASHBOARD) {
        drawDashboard(st, res);
    } else {
        drawRawLog(st, res);
    }

    drawFooterResult(st);
}

// ---------------------------------------------------------------------------
// Touch hit-testing on result screen (1280x720) -- exact match to drawn chips
// ---------------------------------------------------------------------------
UiAction uiHitTestResult(const UiState *st, int tx, int ty) {
    // Header tab switcher (784..1132, 17..57) and language pill (1148..1256)
    if (ty >= 12 && ty <= 64) {
        if (tx >= 784 && tx < 958) return UI_ACTION_TAB_DASHBOARD;
        if (tx >= 958 && tx <= 1132) return UI_ACTION_TAB_LOG;
        if (tx >= 1148 && tx <= 1256) return UI_ACTION_TOGGLE_LANG;
    }

    // Footer chips (exact width match with drawFooterResult)
    if (ty >= 664) {
        const char *exitLbl = tr(st, "終了", "Exit");
        int exitW = measureKeyChipWidth("+", exitLbl);
        if (tx >= GFX_W - 24 - exitW - 6) return UI_ACTION_EXIT;

        int x = 24;
        int w;
        w = measureKeyChipWidth("L / R", tr(st, "表示切替", "Switch Tab"));
        if (tx >= x && tx < x + w) {
            return (st->tab == UI_TAB_DASHBOARD) ? UI_ACTION_TAB_LOG : UI_ACTION_TAB_DASHBOARD;
        }
        x += w + 10;

        if (st->tab == UI_TAB_LOG) {
            x += measureKeyChipWidth("↑↓", tr(st, "スクロール", "Scroll")) + 10;
            x += measureKeyChipWidth("ZL/ZR", tr(st, "ページ", "Page")) + 10;
        }

        w = measureKeyChipWidth("Y", tr(st, "再測定", "Re-run"));
        if (tx >= x && tx < x + w) return UI_ACTION_RERUN;
        x += w + 10;

        w = measureKeyChipWidth("X", tr(st, "カード名変更", "Rename Card"));
        if (tx >= x && tx < x + w) return UI_ACTION_RENAME;
        x += w + 10;

        w = measureKeyChipWidth("-", tr(st, "JP / EN", "JP / EN"));
        if (tx >= x && tx < x + w) return UI_ACTION_TOGGLE_LANG;
    }

    // Log area top/bottom tap scroll
    if (st->tab == UI_TAB_LOG && ty >= 152 && ty <= 636) {
        if (ty < 394) return UI_ACTION_LOG_UP;
        return UI_ACTION_LOG_DOWN;
    }

    return UI_ACTION_NONE;
}
