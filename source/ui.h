#ifndef SDCARDPROBE_UI_H
#define SDCARDPROBE_UI_H

#include "probe.h"

typedef enum {
    UI_LANG_JA = 0,
    UI_LANG_EN = 1
} UiLang;

typedef enum {
    UI_TAB_DASHBOARD = 0,
    UI_TAB_LOG = 1
} UiTab;

typedef enum {
    UI_ACTION_NONE = 0,
    UI_ACTION_TAB_DASHBOARD,
    UI_ACTION_TAB_LOG,
    UI_ACTION_TOGGLE_LANG,
    UI_ACTION_RERUN,
    UI_ACTION_RENAME,
    UI_ACTION_EXIT,
    UI_ACTION_LOG_UP,
    UI_ACTION_LOG_DOWN
} UiAction;

#define UI_LOG_VISIBLE_ROWS 20

typedef struct {
    UiLang lang;
    UiTab tab;
    int logScroll;
    int animFrame;
} UiState;

// Render screens into gfxFramebuffer()
void uiRenderPrompt(const UiState *st, const char *presetLabel);
void uiRenderProgress(const UiState *st, const char *cardLabel, const ProbeProgress *prog);
void uiRenderResult(const UiState *st, const ProbeResult *res);

// Hit-testing for touch screen (1280x720 coordinates) on the result screen
UiAction uiHitTestResult(const UiState *st, int tx, int ty);

// Compute max scroll offset for the raw log viewer
int uiLogMaxScroll(const ProbeResult *res);

#endif // SDCARDPROBE_UI_H
