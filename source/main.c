// SDCardProbe v2.0 -- Graphical Nintendo Switch 2 (kaiHEN) microSD card
// speed & random-read latency measurement tool.
//
// Rendering: libnx standard Framebuffer (1280x720 RGBA8888) + software 2D
// renderer + stb_truetype with RomFS fonts (Outfit.ttf + ipagp.ttf).
// Zero external portlibs required (links only -lnx -lm).
//
// Safety / write policy (unchanged from v1.x):
//   - Never calls any console-data write/create/delete/commit/setter API.
//   - Only reads system language (read-only set) and local time (read-only time)
//     plus SD card capacity (fsOpenSdCardFileSystem + GetTotalSpace/GetFreeSpace).
//   - Only writes inside this tool's own SD folder: log file, card.txt, and
//     one temporary 256 MiB bench.tmp that is always deleted after measurement.

#include "gfx.h"
#include "probe.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>

typedef struct {
    Framebuffer *fb;
    UiState *ui;
    const char *cardLabel;
} SwitchLiveCtx;

static void presentFrame(Framebuffer *fb) {
    u32 stride = 0;
    u32 *dst = (u32 *)framebufferBegin(fb, &stride);
    if (!dst) return;
    const uint32_t *src = gfxFramebuffer();
    u32 stridePx = stride / (u32)sizeof(u32);
    for (int y = 0; y < GFX_H; y++) {
        memcpy(dst + (size_t)y * stridePx, src + (size_t)y * GFX_W, GFX_W * sizeof(uint32_t));
    }
    framebufferEnd(fb);
}

static void presentBothBuffers(Framebuffer *fb) {
    presentFrame(fb);
    presentFrame(fb);
}

static int switchProgressCallback(const ProbeProgress *prog, void *userData) {
    SwitchLiveCtx *ctx = (SwitchLiveCtx *)userData;
    if (!appletMainLoop()) return 0;
    uiRenderProgress(ctx->ui, ctx->cardLabel, prog);
    presentFrame(ctx->fb);
    return 1;
}

// Keep the startup prompt screen visible for ~2 seconds before the
// software keyboard opens, so the splash is actually readable. Any fresh
// button press or touch skips straight to the keyboard.
static void holdPromptScreen(Framebuffer *fb, PadState *pad) {
    const u64 kHoldNs = 5000000000ULL; // ~5 seconds
    u64 freq = armGetSystemTickFreq();
    if (freq == 0) freq = 19200000ULL;

    // Discard the initial pad state so a button still held from the
    // hbmenu launch does not count as a skip press.
    padUpdate(pad);
    u64 startTick = armGetSystemTick();

    int wasTouched = 0;
    while (appletMainLoop()) {
        padUpdate(pad);
        if (padGetButtonsDown(pad) != 0) break;

        HidTouchScreenState ts;
        memset(&ts, 0, sizeof(ts));
        hidGetTouchScreenStates(&ts, 1);
        if (ts.count > 0 && !wasTouched) break;
        wasTouched = (ts.count > 0);

        presentFrame(fb);

        u64 elapsedNs = (armGetSystemTick() - startTick) * 1000000000ULL / freq;
        if (elapsedNs >= kHoldNs) break;
        svcSleepThread(16000000ULL); // ~60 Hz
    }
}

static int runCardNamePrompt(Framebuffer *fb, PadState *pad, const UiState *ui,
                             const char *selfDir, char *outEntered, size_t outSize,
                             int holdFirst) {
    char preset[32];
    int havePreset = probeReadCardTxt(selfDir, preset, sizeof(preset));
    uiRenderPrompt(ui, havePreset ? preset : NULL);
    presentBothBuffers(fb);
    if (holdFirst) holdPromptScreen(fb, pad);
    return probePromptCardLabelSwkbd(havePreset ? preset : NULL,
                                     ui->lang == UI_LANG_JA,
                                     outEntered, outSize);
}

int main(int argc, char **argv) {
    const char *selfPath = NULL;
    if (argc > 0 && argv && argv[0] && strchr(argv[0], '/')) {
        selfPath = argv[0];
    }

    char selfDir[640];
    probeDeriveSelfDir(selfPath, selfDir, sizeof(selfDir));

    int haveRomfs = R_SUCCEEDED(romfsInit());

    NWindow *win = nwindowGetDefault();
    Framebuffer fb;
    if (R_FAILED(framebufferCreate(&fb, win, GFX_W, GFX_H, PIXEL_FORMAT_RGBA_8888, 2))) {
        if (haveRomfs) romfsExit();
        return 1;
    }
    framebufferMakeLinear(&fb);

    gfxInit("romfs:/Outfit.ttf", "romfs:/ipagp.ttf");

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();

    UiState ui;
    memset(&ui, 0, sizeof(ui));
    ui.lang = probeDetectJapaneseSystem() ? UI_LANG_JA : UI_LANG_EN;
    ui.tab = UI_TAB_DASHBOARD;

    ProbeResult res;
    memset(&res, 0, sizeof(res));

    // Startup card label prompt (swkbd > card.txt > unknown).
    // The prompt screen is held for ~2 s first so it can be seen
    // before the keyboard opens (any button press skips the wait).
    {
        char entered[32];
        int ok = runCardNamePrompt(&fb, &pad, &ui, selfDir, entered, sizeof(entered), 1);
        probeSetCardLabel(&res, selfDir, entered, ok);
    }

    // Run initial probe with live graphical feedback
    SwitchLiveCtx liveCtx = { &fb, &ui, res.cardLabel };
    probeRun(&res, selfDir, switchProgressCallback, &liveCtx);

    if (res.aborted) {
        gfxShutdown();
        framebufferClose(&fb);
        if (haveRomfs) romfsExit();
        return 0;
    }

    ui.tab = UI_TAB_DASHBOARD;
    ui.logScroll = 0;
    int dirty = 2; // render both front & back buffers on state changes
    int heldFrames = 0;
    int wasTouched = 0;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);

        if (down & HidNpadButton_Plus) break;

        UiAction action = UI_ACTION_NONE;
        int scrollDelta = 0;

        if (down & (HidNpadButton_L | HidNpadButton_R)) {
            action = (ui.tab == UI_TAB_DASHBOARD) ? UI_ACTION_TAB_LOG : UI_ACTION_TAB_DASHBOARD;
        } else if (down & HidNpadButton_Minus) {
            action = UI_ACTION_TOGGLE_LANG;
        } else if (down & HidNpadButton_Y) {
            action = UI_ACTION_RERUN;
        } else if (down & HidNpadButton_X) {
            action = UI_ACTION_RENAME;
        } else if (down & HidNpadButton_ZL) {
            if (ui.tab == UI_TAB_LOG) scrollDelta = -10;
            else action = UI_ACTION_TAB_LOG;
        } else if (down & HidNpadButton_ZR) {
            if (ui.tab == UI_TAB_LOG) scrollDelta = 10;
            else action = UI_ACTION_TAB_LOG;
        }

        // Scroll in raw log tab (D-pad or Left Stick up/down with auto-repeat)
        if (ui.tab == UI_TAB_LOG) {
            int dir = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) ? 1 :
                      (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) ? -1 : 0;
            if (dir != 0) {
                heldFrames++;
                if (heldFrames == 1 || (heldFrames > 20 && (heldFrames - 20) % 3 == 0)) {
                    scrollDelta = dir;
                }
            } else {
                heldFrames = 0;
            }
        } else {
            heldFrames = 0;
        }

        // Touch screen support
        HidTouchScreenState ts;
        memset(&ts, 0, sizeof(ts));
        hidGetTouchScreenStates(&ts, 1);
        if (ts.count > 0 && !wasTouched) {
            action = uiHitTestResult(&ui, (int)ts.touches[0].x, (int)ts.touches[0].y);
        }
        wasTouched = (ts.count > 0);

        // Execute actions
        if (action == UI_ACTION_EXIT) {
            break;
        } else if (action == UI_ACTION_TAB_DASHBOARD && ui.tab != UI_TAB_DASHBOARD) {
            ui.tab = UI_TAB_DASHBOARD;
            dirty = 2;
        } else if (action == UI_ACTION_TAB_LOG && ui.tab != UI_TAB_LOG) {
            ui.tab = UI_TAB_LOG;
            dirty = 2;
        } else if (action == UI_ACTION_TOGGLE_LANG) {
            ui.lang = (ui.lang == UI_LANG_JA) ? UI_LANG_EN : UI_LANG_JA;
            dirty = 2;
        } else if (action == UI_ACTION_LOG_UP) {
            scrollDelta = -5;
        } else if (action == UI_ACTION_LOG_DOWN) {
            scrollDelta = 5;
        } else if (action == UI_ACTION_RERUN) {
            liveCtx.cardLabel = res.cardLabel;
            probeRun(&res, selfDir, switchProgressCallback, &liveCtx);
            if (res.aborted) break;
            ui.tab = UI_TAB_DASHBOARD;
            ui.logScroll = 0;
            dirty = 2;
        } else if (action == UI_ACTION_RENAME) {
            char entered[32];
            if (runCardNamePrompt(&fb, &pad, &ui, selfDir, entered, sizeof(entered), 0)) {
                probeSetCardLabel(&res, selfDir, entered, 1);
                liveCtx.cardLabel = res.cardLabel;
                probeRun(&res, selfDir, switchProgressCallback, &liveCtx);
                if (res.aborted) break;
                ui.tab = UI_TAB_DASHBOARD;
                ui.logScroll = 0;
            }
            dirty = 2;
        }

        if (scrollDelta != 0 && ui.tab == UI_TAB_LOG) {
            int maxS = uiLogMaxScroll(&res);
            int next = ui.logScroll + scrollDelta;
            if (next < 0) next = 0;
            if (next > maxS) next = maxS;
            if (next != ui.logScroll) {
                ui.logScroll = next;
                dirty = 2;
            }
        }

        if (dirty > 0) {
            uiRenderResult(&ui, &res);
            presentFrame(&fb);
            dirty--;
        } else {
            svcSleepThread(16000000ULL); // ~60 Hz idle polling
        }
    }

    gfxShutdown();
    framebufferClose(&fb);
    if (haveRomfs) romfsExit();
    return 0;
}

#else
// ---------------------------------------------------------------------------
// Desktop preview & verification harness (builds with plain gcc -lm)
// ---------------------------------------------------------------------------
static int saveScreen(const char *dir, const char *name) {
    char path[768];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    int ok = gfxSaveBmp(path);
    printf("Saved %s (%s)\n", path, ok ? "ok" : "FAILED");
    return ok;
}

int main(int argc, char **argv) {
    // Optional real bench verification on local filesystem (--real-bench <dir>)
    if (argc >= 3 && strcmp(argv[1], "--real-bench") == 0) {
        const char *benchDir = argv[2];
        ProbeResult realRes;
        memset(&realRes, 0, sizeof(realRes));
        probeSetCardLabel(&realRes, benchDir, "LinuxTest-256GB", 1);
        probeRun(&realRes, benchDir, NULL, NULL);
        printf("Real bench done: write=%.2f MiB/s readMed=%.2f MiB/s randAvg=%.1f us deleted=%d log=%s\n",
               realRes.writeMibs, realRes.readMedianMibs, realRes.randAvgUs,
               realRes.benchDeleted, realRes.logPath);
        if (realRes.benchDeleted != 1 || !realRes.writeOk || realRes.readOkCount != 3 || realRes.randCount != 2000) {
            fprintf(stderr, "Real bench sanity check failed!\n");
            return 3;
        }
        return 0;
    }

    const char *outDir = ".";
    if (argc >= 3 && strcmp(argv[1], "--preview") == 0) {
        outDir = argv[2];
    }

    if (!gfxInit("romfs/Outfit.ttf", "romfs/ipagp.ttf")) {
        fprintf(stderr, "Failed to load fonts from romfs/\n");
        return 1;
    }

    UiState ui;
    memset(&ui, 0, sizeof(ui));
    ProbeResult res;
    ProbeProgress prog;

    // 1. Dashboard - Good (<=300us, Japanese)
    ui.lang = UI_LANG_JA;
    ui.tab = UI_TAB_DASHBOARD;
    probeFillSampleResult(&res, 0);
    uiRenderResult(&ui, &res);
    saveScreen(outDir, "dashboard_good_ja.bmp");

    // 2. Dashboard - Borderline (~400us, Japanese)
    probeFillSampleResult(&res, 1);
    uiRenderResult(&ui, &res);
    saveScreen(outDir, "dashboard_borderline_ja.bmp");

    // 3. Dashboard - Poor (>=600us, English)
    ui.lang = UI_LANG_EN;
    probeFillSampleResult(&res, 2);
    uiRenderResult(&ui, &res);
    saveScreen(outDir, "dashboard_poor_en.bmp");

    // 4. Dashboard - Good (English)
    probeFillSampleResult(&res, 0);
    uiRenderResult(&ui, &res);
    saveScreen(outDir, "dashboard_good_en.bmp");

    // 5. Raw Log Viewer (Japanese, borderline sample)
    ui.lang = UI_LANG_JA;
    ui.tab = UI_TAB_LOG;
    ui.logScroll = 0;
    probeFillSampleResult(&res, 1);
    uiRenderResult(&ui, &res);
    saveScreen(outDir, "rawlog_ja.bmp");

    // 6. Live Progress - Write phase (Japanese)
    ui.lang = UI_LANG_JA;
    probeFillSampleProgress(&prog, PROBE_PHASE_WRITE);
    uiRenderProgress(&ui, "Samsung-256GB", &prog);
    saveScreen(outDir, "progress_write_ja.bmp");

    // 7. Live Progress - Random Read phase (Japanese)
    probeFillSampleProgress(&prog, PROBE_PHASE_RANDOM);
    uiRenderProgress(&ui, "Samsung-256GB", &prog);
    saveScreen(outDir, "progress_random_ja.bmp");

    // 8. Live Progress - Random Read phase (English)
    ui.lang = UI_LANG_EN;
    uiRenderProgress(&ui, "Samsung-256GB", &prog);
    saveScreen(outDir, "progress_random_en.bmp");

    // 9. Startup Prompt Screen (Japanese)
    ui.lang = UI_LANG_JA;
    uiRenderPrompt(&ui, "Samsung-256GB");
    saveScreen(outDir, "prompt_ja.bmp");

    // Verify touch hit-test coordinates
    ui.tab = UI_TAB_DASHBOARD;
    if (uiHitTestResult(&ui, 1020, 36) != UI_ACTION_TAB_LOG ||
        uiHitTestResult(&ui, 860, 36) != UI_ACTION_TAB_DASHBOARD ||
        uiHitTestResult(&ui, 1200, 36) != UI_ACTION_TOGGLE_LANG ||
        uiHitTestResult(&ui, 1210, 690) != UI_ACTION_EXIT) {
        fprintf(stderr, "Touch hit-test verification failed!\n");
        gfxShutdown();
        return 2;
    }

    gfxShutdown();
    return 0;
}
#endif
