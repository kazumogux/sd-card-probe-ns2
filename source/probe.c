#ifndef __SWITCH__
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "probe.h"

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#ifdef __SWITCH__
#include <switch.h>
#else
#include <time.h>
#endif

// ---------------------------------------------------------------------------
// Internal logging helper: writes both to g_logFile and ProbeResult.logLines
// ---------------------------------------------------------------------------
typedef struct {
    FILE *fp;
    ProbeResult *res;
    char partial[PROBE_LOG_LINE_LEN];
    int partialLen;
} LogSink;

static void logSinkPushLine(LogSink *sink, const char *s, int len) {
    if (!sink || !sink->res) return;
    if (sink->res->logLineCount >= PROBE_LOG_MAX_LINES) return;
    if (len >= PROBE_LOG_LINE_LEN) len = PROBE_LOG_LINE_LEN - 1;
    memcpy(sink->res->logLines[sink->res->logLineCount], s, (size_t)len);
    sink->res->logLines[sink->res->logLineCount][len] = '\0';
    sink->res->logLineCount++;
}

static void logSinkEmit(LogSink *sink, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (sink && sink->fp) {
        fputs(buf, sink->fp);
        fflush(sink->fp);
    }
    if (!sink || !sink->res) return;

    for (const char *p = buf; *p; p++) {
        char c = *p;
        if (c == '\n') {
            logSinkPushLine(sink, sink->partial, sink->partialLen);
            sink->partialLen = 0;
            sink->partial[0] = '\0';
            continue;
        }
        if (sink->partialLen >= PROBE_LOG_LINE_LEN - 1) {
            logSinkPushLine(sink, sink->partial, sink->partialLen);
            sink->partialLen = 0;
            sink->partial[0] = '\0';
        }
        sink->partial[sink->partialLen++] = c;
        sink->partial[sink->partialLen] = '\0';
    }
}

static void logSinkFlush(LogSink *sink) {
    if (sink && sink->partialLen > 0) {
        logSinkPushLine(sink, sink->partial, sink->partialLen);
        sink->partialLen = 0;
        sink->partial[0] = '\0';
    }
}

// ---------------------------------------------------------------------------
// Timing helpers (monotonic nanoseconds)
// ---------------------------------------------------------------------------
static uint64_t getNowTicks(void) {
#ifdef __SWITCH__
    return armGetSystemTick();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

static uint64_t ticksToNs(uint64_t ticks) {
#ifdef __SWITCH__
    return armTicksToNs(ticks);
#else
    return ticks;
#endif
}

// ---------------------------------------------------------------------------
// Utility functions (identical rules to v1.2)
// ---------------------------------------------------------------------------
void probeDeriveSelfDir(const char *argv0, char *outDir, size_t outSize) {
    if (!outDir || outSize == 0) return;
    snprintf(outDir, outSize, "%s", PROBE_SD_DIR_FALLBACK);
    if (argv0) {
        const char *slash = strrchr(argv0, '/');
        if (slash && slash != argv0 && (size_t)(slash - argv0) < outSize) {
            memcpy(outDir, argv0, (size_t)(slash - argv0));
            outDir[slash - argv0] = '\0';
        }
    }
}

void probeSanitizeLabel(const char *in, char *out, size_t outSize) {
    if (!out || outSize == 0) return;
    size_t max = outSize - 1;
    if (max > 24) max = 24;
    size_t w = 0;
    for (size_t i = 0; in && in[i] && w < max; i++) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out[w++] = (char)c;
        }
    }
    out[w] = '\0';
}

int probeReadCardTxt(const char *dir, char *out, size_t outSize) {
    if (outSize) out[0] = '\0';
    char path[768];
    snprintf(path, sizeof(path), "%s/card.txt", dir ? dir : PROBE_SD_DIR_FALLBACK);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    char *got = fgets(line, sizeof(line), f);
    fclose(f);
    if (!got) return 0;
    probeSanitizeLabel(line, out, outSize);
    return out[0] != '\0';
}

void probeSaveCardTxt(const char *dir, const char *label) {
    if (!label || !label[0]) return;
    char path[768];
    snprintf(path, sizeof(path), "%s/card.txt", dir ? dir : PROBE_SD_DIR_FALLBACK);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%s\n", label);
    fclose(f);
}

int probeDetectJapaneseSystem(void) {
#ifdef __SWITCH__
    if (R_FAILED(setInitialize())) return 0;
    int isJa = 0;
    u64 code = 0;
    SetLanguage lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setGetSystemLanguage(&code)) &&
        R_SUCCEEDED(setMakeLanguage(code, &lang)) &&
        lang == SetLanguage_JA) {
        isJa = 1;
    }
    setExit();
    return isJa;
#else
    return 1;
#endif
}

int probePromptCardLabelSwkbd(const char *preset, int isJapanese, char *out, size_t outSize) {
    if (out && outSize) out[0] = '\0';
#ifdef __SWITCH__
    SwkbdConfig c;
    Result rc = swkbdCreate(&c, 0);
    if (R_FAILED(rc)) return 0;
    swkbdConfigMakePresetDefault(&c);
    swkbdConfigSetGuideText(&c, isJapanese
        ? "SDカード名・ブランドを入力してください (例: SanDisk-512G)"
        : "Enter SD card name / brand (e.g. SanDisk-512G)");
    if (preset && preset[0]) {
        swkbdConfigSetInitialText(&c, preset);
    }
    swkbdConfigSetStringLenMax(&c, 24);
    char raw[256];
    raw[0] = '\0';
    rc = swkbdShow(&c, raw, sizeof(raw));
    swkbdClose(&c);
    if (R_FAILED(rc)) return 0;
    probeSanitizeLabel(raw, out, outSize);
    return out[0] != '\0';
#else
    (void)preset;
    (void)isJapanese;
    return 0;
#endif
}

void probeSetCardLabel(ProbeResult *res, const char *dir,
                       const char *enteredLabel, int hasEntered) {
    char preset[32];
    int havePreset = probeReadCardTxt(dir, preset, sizeof(preset));
    if (hasEntered && enteredLabel && enteredLabel[0]) {
        probeSanitizeLabel(enteredLabel, res->cardLabel, sizeof(res->cardLabel));
        if (res->cardLabel[0]) {
            res->haveCardLabel = 1;
            res->labelSrcKind = LABEL_SRC_KEYBOARD;
            probeSaveCardTxt(dir, res->cardLabel);
            snprintf(res->labelSource, sizeof(res->labelSource),
                     "software keyboard input (saved to card.txt)");
            return;
        }
    }
    if (havePreset) {
        snprintf(res->cardLabel, sizeof(res->cardLabel), "%s", preset);
        res->haveCardLabel = 1;
        res->labelSrcKind = LABEL_SRC_CARD_TXT;
        snprintf(res->labelSource, sizeof(res->labelSource),
                 "card.txt (keyboard cancelled, empty or unavailable)");
    } else {
        snprintf(res->cardLabel, sizeof(res->cardLabel), "unknown");
        res->haveCardLabel = 0;
        res->labelSrcKind = LABEL_SRC_NONE;
        snprintf(res->labelSource, sizeof(res->labelSource),
                 "none (no keyboard input, no card.txt)");
    }
}

static void getTimestampStr(char *out, size_t outSize) {
    snprintf(out, outSize, "00000000-000000");
#ifdef __SWITCH__
    if (R_FAILED(timeInitialize())) return;
    u64 ts = 0;
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &ts))) {
        TimeCalendarTime cal;
        TimeCalendarAdditionalInfo info;
        if (R_SUCCEEDED(timeToCalendarTimeWithMyRule(ts, &cal, &info))) {
            snprintf(out, outSize, "%04u%02u%02u-%02u%02u%02u",
                     cal.year, cal.month, cal.day,
                     cal.hour, cal.minute, cal.second);
        }
    }
    timeExit();
#else
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);
    if (tmv) {
        snprintf(out, outSize, "%04d%02d%02d-%02d%02d%02d",
                 tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday,
                 tmv->tm_hour, tmv->tm_min, tmv->tm_sec);
    }
#endif
}

static unsigned long long sdTotalGiBRounded(const char *rootPath) {
    struct statvfs sv;
    if (statvfs(rootPath, &sv) != 0) return 0;
    unsigned long long total = (unsigned long long)sv.f_blocks * sv.f_frsize;
    const unsigned long long gib = 1024ULL * 1024ULL * 1024ULL;
    return (total + gib / 2) / gib;
}

static unsigned long long largestFileInDir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    size_t dlen = strlen(dir);
    int needSlash = (dlen == 0 || dir[dlen - 1] != '/');
    unsigned long long best = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char full[768];
        if (snprintf(full, sizeof(full), "%s%s%s", dir, needSlash ? "/" : "", e->d_name) >= (int)sizeof(full))
            continue;
        struct stat st;
        if (stat(full, &st) == 0 && S_ISREG(st.st_mode) &&
            (unsigned long long)st.st_size > best) {
            best = (unsigned long long)st.st_size;
        }
    }
    closedir(d);
    return best;
}

static int cmpU64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void pushWaveSample(ProbeProgress *prog, float val) {
    if (prog->waveCount < PROBE_WAVE_POINTS) {
        prog->wave[prog->waveCount++] = val;
    } else {
        memmove(&prog->wave[0], &prog->wave[1], sizeof(float) * (PROBE_WAVE_POINTS - 1));
        prog->wave[PROBE_WAVE_POINTS - 1] = val;
    }
    if (val > prog->waveMax) prog->waveMax = val;
}

// Helper to invoke progress callback while subtracting UI draw time from I/O timer.
static int notifyProgress(ProbeProgressCb cb, const ProbeProgress *prog, void *userData, uint64_t *excludedTicks) {
    if (!cb) return 1;
    uint64_t u0 = getNowTicks();
    int cont = cb(prog, userData);
    uint64_t u1 = getNowTicks();
    if (excludedTicks) *excludedTicks += (u1 - u0);
    return cont;
}

// ---------------------------------------------------------------------------
// Main SD Card diagnostics & benchmark routine
// ---------------------------------------------------------------------------
void probeRun(ProbeResult *res, const char *selfDir, ProbeProgressCb progressCb, void *userData) {
    // Preserve card label info already resolved by caller
    char savedLabel[32];
    int savedHaveLabel = res->haveCardLabel;
    LabelSourceKind savedSrcKind = res->labelSrcKind;
    char savedSrc[96];
    snprintf(savedLabel, sizeof(savedLabel), "%s", res->cardLabel[0] ? res->cardLabel : "unknown");
    snprintf(savedSrc, sizeof(savedSrc), "%s", res->labelSource);

    memset(res, 0, sizeof(*res));
    snprintf(res->selfDir, sizeof(res->selfDir), "%s", selfDir ? selfDir : PROBE_SD_DIR_FALLBACK);
    snprintf(res->cardLabel, sizeof(res->cardLabel), "%s", savedLabel);
    res->haveCardLabel = savedHaveLabel;
    res->labelSrcKind = savedSrcKind;
    snprintf(res->labelSource, sizeof(res->labelSource), "%s", savedSrc);
    res->benchDeleted = -1;

#ifdef __SWITCH__
    const char *sdRoot = "sdmc:/";
    const char *sdSwitch = "sdmc:/switch";
#else
    const char *sdRoot = res->selfDir;
    const char *sdSwitch = res->selfDir;
#endif

    getTimestampStr(res->timestamp, sizeof(res->timestamp));
    unsigned long long gibRounded = sdTotalGiBRounded(sdRoot);
    snprintf(res->logFileName, sizeof(res->logFileName),
             "SDCardProbe_%s_%s_%llu.log",
             res->timestamp, res->cardLabel, gibRounded);
    snprintf(res->logPath, sizeof(res->logPath),
             "%s/%s", res->selfDir, res->logFileName);

    LogSink sink;
    memset(&sink, 0, sizeof(sink));
    sink.res = res;
    sink.fp = fopen(res->logPath, "w");
    res->logWritten = (sink.fp != NULL);

    ProbeProgress prog;
    memset(&prog, 0, sizeof(prog));
    prog.phase = PROBE_PHASE_INFO;
    prog.phaseProgress = 0.2f;
    prog.overallProgress = 0.03f;
    if (!notifyProgress(progressCb, &prog, userData, NULL)) {
        res->aborted = 1;
        // Nothing has been emitted yet (the log header is written after
        // this callback), so drop the still-empty log file instead of
        // leaving a 0-byte log behind.
        if (sink.fp) fclose(sink.fp);
        remove(res->logPath);
        res->logWritten = 0;
        return;
    }

    logSinkEmit(&sink,
        "SDCardProbe v%s (SD-only build of ConsoleInfoProbe v3.2; own-folder writes: log, card.txt, one bench file deleted after use)\n",
        PROBE_VERSION);
    logSinkEmit(&sink, "============================\n");
    if (sink.fp) { fprintf(sink.fp, "\n"); fflush(sink.fp); }

    logSinkEmit(&sink, "SD card diagnostics\n");
    logSinkEmit(&sink, "  Card label (user input): %s (source: %s)\n",
                res->cardLabel, res->labelSource);

    // --- raw statvfs evidence ---
    struct statvfs sv;
    memset(&sv, 0, sizeof(sv));
    res->haveStatvfs = (statvfs(sdRoot, &sv) == 0);
    if (res->haveStatvfs) {
        res->f_frsize = sv.f_frsize;
        logSinkEmit(&sink,
            "  statvfs raw: f_bsize=%lu f_frsize=%lu f_blocks=%llu f_bfree=%llu "
            "f_bavail=%llu f_files=%llu f_ffree=%llu f_fsid=%lu f_flag=%lu f_namemax=%lu\n",
            sv.f_bsize, sv.f_frsize,
            (unsigned long long)sv.f_blocks, (unsigned long long)sv.f_bfree,
            (unsigned long long)sv.f_bavail, (unsigned long long)sv.f_files,
            (unsigned long long)sv.f_ffree, sv.f_fsid, sv.f_flag, sv.f_namemax);
        logSinkEmit(&sink,
            "  note: f_namemax is not written by fsdev on this stack; treat its value as unreliable\n");
    } else {
        logSinkEmit(&sink, "  statvfs raw: unavailable\n");
    }

    // --- cluster size ---
    if (res->haveStatvfs && sv.f_frsize > 1) {
        res->hasClusterSize = 1;
        res->clusterSize = sv.f_frsize;
        logSinkEmit(&sink, "  Cluster size: %lu bytes (statvfs f_frsize)\n", sv.f_frsize);
    } else {
        res->hasClusterSize = 0;
        logSinkEmit(&sink,
            "  Cluster size: unavailable (fsdev statvfs reports block size as 1 byte on this stack, not the real cluster size; no other userland source)\n");
    }

    // --- format (FAT32 / exFAT indirect evidence) ---
    unsigned long long largest = largestFileInDir(sdRoot);
    unsigned long long l2 = largestFileInDir(sdSwitch);
    if (l2 > largest) largest = l2;
    res->largestFileBytes = largest;
    if (largest > 0) {
        logSinkEmit(&sink, "  Largest single file in sdmc:/ and sdmc:/switch: %llu bytes\n", largest);
    }

    unsigned long long totalSvBytes = res->haveStatvfs
        ? ((unsigned long long)sv.f_blocks * sv.f_frsize) : 0ULL;
    if (largest > 0xFFFFFFFFULL) {
        res->formatEvidence = FORMAT_EXFAT_OVER_4G_FILE;
        logSinkEmit(&sink,
            "  Format: exFAT (strong indirect evidence: a single file over 4 GiB - 1 exists, which FAT32 cannot hold; not a direct determination)\n");
    } else if (totalSvBytes > 2199023255552ULL) {
        res->formatEvidence = FORMAT_EXFAT_OVER_2T_VOL;
        logSinkEmit(&sink,
            "  Format: exFAT (strong indirect evidence: volume exceeds the 2 TiB FAT32 limit; not a direct determination)\n");
    } else {
        res->formatEvidence = FORMAT_UNAVAILABLE;
        logSinkEmit(&sink,
            "  Format (FAT32/exFAT): unavailable (no userland determination method on this stack: boot sector is not readable, no fs-type API exists, and statvfs carries no cluster size)\n");
    }

    // --- volume label ---
    logSinkEmit(&sink, "  Volume label: unavailable (no userland API to read the SD volume label)\n");

    // --- capacity summary ---
#ifdef __SWITCH__
    FsFileSystem fs;
    Result rc = fsOpenSdCardFileSystem(&fs);
    if (R_SUCCEEDED(rc)) {
        s64 total = 0, freeb = 0;
        Result rcT = fsFsGetTotalSpace(&fs, "/", &total);
        Result rcF = fsFsGetFreeSpace(&fs, "/", &freeb);
        if (R_SUCCEEDED(rcT) && R_SUCCEEDED(rcF) && total > 0) {
            double gib = 1024.0 * 1024.0 * 1024.0;
            res->hasCapacity = 1;
            res->totalBytes = (unsigned long long)total;
            res->freeBytes = (unsigned long long)freeb;
            res->totalGiB = (double)total / gib;
            res->freeGiB = (double)freeb / gib;
            res->usedPct = 100.0 * (double)(total - freeb) / (double)total;
            logSinkEmit(&sink,
                "  Capacity summary: total=%lld bytes (%.2f GiB), free=%lld bytes (%.2f GiB), used=%.1f%%\n",
                (long long)total, res->totalGiB,
                (long long)freeb, res->freeGiB, res->usedPct);
        } else {
            logSinkEmit(&sink, "  Capacity summary: unavailable (rcT=0x%x rcF=0x%x)\n", rcT, rcF);
        }
        fsFsClose(&fs);
    } else {
        logSinkEmit(&sink, "  Capacity summary (SD file system): unavailable (rc=0x%x)\n", rc);
    }
#else
    if (res->haveStatvfs && sv.f_blocks > 0) {
        unsigned long long total = (unsigned long long)sv.f_blocks * sv.f_frsize;
        unsigned long long freeb = (unsigned long long)sv.f_bavail * sv.f_frsize;
        double gib = 1024.0 * 1024.0 * 1024.0;
        res->hasCapacity = 1;
        res->totalBytes = total;
        res->freeBytes = freeb;
        res->totalGiB = (double)total / gib;
        res->freeGiB = (double)freeb / gib;
        res->usedPct = 100.0 * (double)(total - freeb) / (double)total;
        logSinkEmit(&sink,
            "  Capacity summary: total=%llu bytes (%.2f GiB), free=%llu bytes (%.2f GiB), used=%.1f%%\n",
            total, res->totalGiB, freeb, res->freeGiB, res->usedPct);
    } else {
        logSinkEmit(&sink, "  Capacity summary: unavailable\n");
    }
#endif

    prog.hasCapacity = res->hasCapacity;
    prog.totalGiB = res->totalGiB;
    prog.freeGiB = res->freeGiB;
    prog.usedPct = res->usedPct;
    prog.phaseProgress = 1.0f;
    prog.overallProgress = 0.08f;
    if (!notifyProgress(progressCb, &prog, userData, NULL)) {
        res->aborted = 1;
        // Terminate the log with the same ending as every other path
        // (last line + exactly one blank line + "Done."), as in v1.2.
        logSinkEmit(&sink, "\nDone.\n");
        logSinkFlush(&sink);
        if (sink.fp) fclose(sink.fp);
        return;
    }

    // --- speed test (bench) ---
    char benchPath[768];
    snprintf(benchPath, sizeof(benchPath), "%s/bench.tmp", res->selfDir);

    logSinkEmit(&sink,
        "  Speed test method: bench file in own folder, 256 MiB, 1 MiB buffer; "
        "write x1 (fsync+close included), read back x3, median reported (approx.)\n");

    if (res->haveStatvfs) {
        unsigned long long avail = (unsigned long long)sv.f_bavail * sv.f_frsize;
        if (avail < (300ULL << 20)) {
            res->benchSkippedLowSpace = 1;
            logSinkEmit(&sink,
                "  Speed test: unavailable (not enough free space for the 256 MiB bench file)\n\nDone.\n");
            logSinkFlush(&sink);
            if (sink.fp) fclose(sink.fp);
            return;
        }
    }

    remove(benchPath);

    const size_t chunk = 1u << 20; // 1 MiB buffer
    const int chunks = 256;        // 256 MiB total
    const unsigned long long bytes = (unsigned long long)chunk * (unsigned)chunks;
    char *buf = (char *)malloc(chunk);
    if (!buf) {
        res->benchSkippedOom = 1;
        logSinkEmit(&sink, "  Speed test: unavailable (out of memory)\n\nDone.\n");
        logSinkFlush(&sink);
        if (sink.fp) fclose(sink.fp);
        return;
    }
    for (size_t i = 0; i < chunk; i++) buf[i] = (char)(i * 31u + 7u);

    // --- Write pass (256 MiB, fsync + close included; UI draw ticks excluded) ---
    prog.phase = PROBE_PHASE_WRITE;
    prog.phaseProgress = 0.0f;
    prog.overallProgress = 0.10f;
    prog.liveSpeedMibs = 0.0;
    prog.waveCount = 0;
    prog.waveMax = 100.0f;
    notifyProgress(progressCb, &prog, userData, NULL);

    int fd = open(benchPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        free(buf);
        res->benchSkippedOpen = 1;
        logSinkEmit(&sink,
            "  Speed test: unavailable (cannot create bench file in own folder)\n\nDone.\n");
        logSinkFlush(&sink);
        if (sink.fp) fclose(sink.fp);
        return;
    }
    res->benchCreated = 1;

    int ok = 1;
    uint64_t uiExcludedTicks = 0;
    uint64_t t0 = getNowTicks();
    uint64_t prevChunkTick = t0;
    int prevChunkIdx = 0;

    for (int i = 0; i < chunks && ok; i++) {
        size_t off = 0;
        while (off < chunk) {
            ssize_t n = write(fd, buf + off, chunk - off);
            if (n <= 0) { ok = 0; break; }
            off += (size_t)n;
        }
        if (ok && (((i + 1) % 8 == 0) || (i + 1 == chunks))) {
            uint64_t now = getNowTicks();
            uint64_t segTicks = now - prevChunkTick;
            uint64_t segNs = ticksToNs(segTicks);
            int segChunks = (i + 1) - prevChunkIdx;
            double segMibs = segNs > 0 ? ((double)segChunks / ((double)segNs / 1.0e9)) : 0.0;

            uint64_t ioTicks = (now - t0) - uiExcludedTicks;
            uint64_t ioNs = ticksToNs(ioTicks);
            double cumMibs = ioNs > 0 ? ((double)(i + 1) / ((double)ioNs / 1.0e9)) : 0.0;

            prog.phaseProgress = (float)(i + 1) / (float)chunks;
            prog.overallProgress = 0.10f + 0.30f * prog.phaseProgress;
            prog.liveSpeedMibs = cumMibs;
            pushWaveSample(&prog, (float)segMibs);

            uint64_t drawTicks = 0;
            if (!notifyProgress(progressCb, &prog, userData, &drawTicks)) {
                res->aborted = 1;
                ok = 0;
                break;
            }
            uiExcludedTicks += drawTicks;
            prevChunkTick = getNowTicks();
            prevChunkIdx = i + 1;
        }
    }
    if (ok) fsync(fd);
    close(fd);
    uint64_t t1 = getNowTicks();

    if (ok) {
        uint64_t totalTicks = (t1 - t0) > uiExcludedTicks ? ((t1 - t0) - uiExcludedTicks) : 0;
        uint64_t ns = ticksToNs(totalTicks);
        if (ns > 0) {
            res->writeOk = 1;
            res->writeMibs = ((double)bytes / (1024.0 * 1024.0)) / ((double)ns / 1.0e9);
            prog.writeDone = 1;
            prog.writeMibs = res->writeMibs;
        } else {
            ok = 0;
        }
    }

    // --- Sequential read-back passes x3 ---
    if (ok && !res->aborted) {
        fd = open(benchPath, O_RDONLY);
        if (fd >= 0) {
            prog.phase = PROBE_PHASE_READ;
            prog.waveCount = 0;
            prog.waveMax = 200.0f;

            for (int p = 0; p < 3 && !res->aborted; p++) {
                lseek(fd, 0, SEEK_SET);
                unsigned long long got = 0;
                ssize_t n = 0;
                int chunkIdx = 0;
                uint64_t readExcluded = 0;
                uint64_t r0 = getNowTicks();
                uint64_t segT0 = r0;
                int segStartChunk = 0;

                prog.readPass = p + 1;
                while ((n = read(fd, buf, chunk)) > 0) {
                    got += (unsigned long long)n;
                    chunkIdx++;
                    if (chunkIdx % 16 == 0 || got == bytes) {
                        uint64_t now = getNowTicks();
                        uint64_t segNs = ticksToNs(now - segT0);
                        int segN = chunkIdx - segStartChunk;
                        double segMibs = segNs > 0 ? ((double)segN / ((double)segNs / 1.0e9)) : 0.0;

                        uint64_t ioTicks = (now - r0) > readExcluded ? ((now - r0) - readExcluded) : 0;
                        uint64_t ioNs = ticksToNs(ioTicks);
                        double cumMibs = ioNs > 0
                            ? (((double)got / (1024.0 * 1024.0)) / ((double)ioNs / 1.0e9)) : 0.0;

                        float passFrac = (float)got / (float)bytes;
                        prog.phaseProgress = ((float)p + passFrac) / 3.0f;
                        prog.overallProgress = 0.40f + 0.30f * prog.phaseProgress;
                        prog.liveSpeedMibs = cumMibs;
                        pushWaveSample(&prog, (float)segMibs);

                        uint64_t drawTicks = 0;
                        if (!notifyProgress(progressCb, &prog, userData, &drawTicks)) {
                            res->aborted = 1;
                            break;
                        }
                        readExcluded += drawTicks;
                        segT0 = getNowTicks();
                        segStartChunk = chunkIdx;
                    }
                }
                uint64_t r1 = getNowTicks();
                if (res->aborted) break;
                uint64_t ioTicks = (r1 - r0) > readExcluded ? ((r1 - r0) - readExcluded) : 0;
                uint64_t ns = ticksToNs(ioTicks);
                if (n < 0 || got != bytes || ns == 0) break;
                res->readMibs[p] = ((double)got / (1024.0 * 1024.0)) / ((double)ns / 1.0e9);
                res->readOkCount++;
                prog.readDonePasses = res->readOkCount;
                prog.readMibs[p] = res->readMibs[p];
            }

            if (res->readOkCount == 3) {
                double v[3] = { res->readMibs[0], res->readMibs[1], res->readMibs[2] };
                for (int i = 0; i < 2; i++)
                    for (int j = i + 1; j < 3; j++)
                        if (v[j] < v[i]) { double t = v[i]; v[i] = v[j]; v[j] = t; }
                res->readMedianMibs = v[1];
                prog.readMedianMibs = v[1];
            }

            // --- Random read latency (4 KiB x 2000, fixed-seed Knuth MMIX LCG) ---
            if (!res->aborted) {
                const int samples = 2000;
                const unsigned long long blk = 4096;
                const unsigned long long nBlocks = bytes / blk; // 65536
                uint64_t *lat = (uint64_t *)malloc(sizeof(uint64_t) * (size_t)samples);
                if (lat) {
                    prog.phase = PROBE_PHASE_RANDOM;
                    prog.phaseProgress = 0.0f;
                    prog.overallProgress = 0.70f;
                    prog.randDone = 0;
                    prog.randTotal = samples;
                    prog.liveAvgUs = 0.0;
                    prog.waveCount = 0;
                    prog.waveMax = 600.0f;
                    notifyProgress(progressCb, &prog, userData, NULL);

                    uint64_t lcg = 0x9E3779B97F4A7C15ULL;
                    int done = 0;
                    uint64_t runningSumNs = 0;
                    uint64_t batchSumNs = 0;
                    int batchCount = 0;

                    for (int i = 0; i < samples; i++) {
                        lcg = lcg * 6364136223846793005ULL + 1442695040888963407ULL;
                        unsigned long long off = ((unsigned long long)(lcg >> 33) % nBlocks) * blk;

                        // Per-sample timing (UI draw happens outside q0..q1 so zero interference)
                        uint64_t q0 = getNowTicks();
                        if (lseek(fd, (off_t)off, SEEK_SET) < 0) break;
                        size_t gotr = 0;
                        int bad = 0;
                        while (gotr < blk) {
                            ssize_t nr = read(fd, buf + gotr, blk - gotr);
                            if (nr <= 0) { bad = 1; break; }
                            gotr += (size_t)nr;
                        }
                        uint64_t q1 = getNowTicks();
                        if (bad) break;

                        uint64_t sampleNs = ticksToNs(q1 - q0);
                        lat[done++] = sampleNs;
                        runningSumNs += sampleNs;
                        batchSumNs += sampleNs;
                        batchCount++;

                        // Update live waveform every ~25 samples and redraw every 50 samples
                        if (batchCount >= 25) {
                            float batchAvgUs = (float)((double)batchSumNs / (double)batchCount / 1000.0);
                            pushWaveSample(&prog, batchAvgUs);
                            batchSumNs = 0;
                            batchCount = 0;
                        }
                        if (done % 50 == 0 || done == samples) {
                            prog.randDone = done;
                            prog.phaseProgress = (float)done / (float)samples;
                            prog.overallProgress = 0.70f + 0.28f * prog.phaseProgress;
                            prog.liveAvgUs = ((double)runningSumNs / (double)done) / 1000.0;
                            if (!notifyProgress(progressCb, &prog, userData, NULL)) {
                                res->aborted = 1;
                                break;
                            }
                        }
                    }

                    if (done > 0 && !res->aborted) {
                        // Save waveform snapshot into final result
                        res->waveCount = prog.waveCount;
                        res->waveMax = prog.waveMax;
                        memcpy(res->wave, prog.wave, sizeof(res->wave));

                        // Build histogram before sorting
                        for (int i = 0; i < done; i++) {
                            double us = (double)lat[i] / 1000.0;
                            int bin = (int)(us / PROBE_HIST_STEP_US);
                            if (bin < 0) bin = 0;
                            if (bin >= PROBE_HIST_BINS) bin = PROBE_HIST_BINS - 1;
                            res->histCounts[bin]++;
                            if (res->histCounts[bin] > res->histMaxCount)
                                res->histMaxCount = res->histCounts[bin];
                        }

                        qsort(lat, (size_t)done, sizeof(uint64_t), cmpU64);
                        uint64_t sum = 0;
                        for (int i = 0; i < done; i++) sum += lat[i];
                        double avgNs = (double)sum / (double)done;
                        res->randCount = done;
                        res->randAvgUs = avgNs / 1000.0;
                        res->randMedUs = (double)lat[done / 2] / 1000.0;
                        res->randP95Us = (double)lat[(done * 95) / 100] / 1000.0;
                        res->randMaxUs = (double)lat[done - 1] / 1000.0;
                        res->randIops = avgNs > 0.0 ? 1.0e9 / avgNs : 0.0;
                    }
                    free(lat);
                }
            }
            close(fd);
        }
    }

    // Bench file is ALWAYS deleted on every path (success, error, or abort).
    int del = remove(benchPath);
    res->benchDeleted = (del == 0) ? 1 : 0;
    free(buf);

    if (res->aborted) {
        logSinkEmit(&sink, "  Speed test: aborted by user (bench file %s)\n\nDone.\n",
                    del == 0 ? "deleted" : "DELETE FAILED");
        logSinkFlush(&sink);
        if (sink.fp) fclose(sink.fp);
        return;
    }

    if (!res->writeOk) {
        logSinkEmit(&sink, "  Write speed: unavailable (bench write failed; bench file %s)\n\nDone.\n",
                    del == 0 ? "deleted" : "DELETE FAILED");
        logSinkFlush(&sink);
        if (sink.fp) fclose(sink.fp);
        return;
    }

    logSinkEmit(&sink,
        "  Write speed: %llu bytes (256 MiB) bench file in own folder, %.2f MiB/s (approx.)\n",
        bytes, res->writeMibs);
    if (res->readOkCount == 3) {
        logSinkEmit(&sink,
            "  Read speed: pass1=%.2f pass2=%.2f pass3=%.2f MiB/s, median=%.2f MiB/s (approx.)\n",
            res->readMibs[0], res->readMibs[1], res->readMibs[2], res->readMedianMibs);
    } else {
        logSinkEmit(&sink,
            "  Read speed: unavailable (read-back completed %d/3 passes)\n", res->readOkCount);
    }
    logSinkEmit(&sink,
        "  Random read method: 4 KiB blocks x2000, fixed-seed LCG offsets over the whole bench file, seek+read per sample, per-read timing (approx.)\n");
    if (res->randCount > 0) {
        logSinkEmit(&sink, "  Random read response (4 KiB x %d):\n", res->randCount);
        logSinkEmit(&sink, "    avg:    %.1f us   <- key figure (lower = faster response)\n", res->randAvgUs);
        logSinkEmit(&sink, "    median: %.1f us\n", res->randMedUs);
        logSinkEmit(&sink, "    p95:    %.1f us\n", res->randP95Us);
        logSinkEmit(&sink, "    max:    %.1f us\n", res->randMaxUs);
        logSinkEmit(&sink, "    IOPS:   %.0f\n", res->randIops);
        logSinkEmit(&sink,
            "    Reference (boot-rate tendency, not a guarantee): <=300us good / ~400us borderline / >=600us poor\n");
    } else {
        logSinkEmit(&sink, "  Random read response (4 KiB): unavailable (no completed samples)\n");
    }
    logSinkEmit(&sink, "  Bench file: %s\n\n", del == 0 ? "deleted" : "DELETE FAILED");
    logSinkEmit(&sink, "Done.\n");
    logSinkFlush(&sink);
    if (sink.fp) fclose(sink.fp);

    prog.phase = PROBE_PHASE_DONE;
    prog.phaseProgress = 1.0f;
    prog.overallProgress = 1.0f;
    notifyProgress(progressCb, &prog, userData, NULL);
}

// ---------------------------------------------------------------------------
// Realistic sample data generators for desktop preview / automated visual checks
// ---------------------------------------------------------------------------
void probeFillSampleResult(ProbeResult *res, int preset) {
    memset(res, 0, sizeof(*res));
    snprintf(res->selfDir, sizeof(res->selfDir), "sdmc:/switch/sd-card-probe");
    res->haveCardLabel = 1;
    res->labelSrcKind = LABEL_SRC_KEYBOARD;
    snprintf(res->labelSource, sizeof(res->labelSource), "software keyboard input (saved to card.txt)");
    snprintf(res->timestamp, sizeof(res->timestamp), "20261225-214215");

    res->haveStatvfs = 1;
    res->f_frsize = 1;
    res->hasClusterSize = 0;
    res->largestFileBytes = 21403221ULL;
    res->formatEvidence = FORMAT_UNAVAILABLE;

    res->hasCapacity = 1;
    res->benchCreated = 1;
    res->benchDeleted = 1;
    res->writeOk = 1;
    res->readOkCount = 3;
    res->randCount = 2000;
    res->logWritten = 1;

    double mean = 252.0;
    double sigma = 48.0;
    if (preset == 0) {
        // Good card (<= 300 us)
        snprintf(res->cardLabel, sizeof(res->cardLabel), "SanDisk-EX-512GB");
        res->totalBytes = 511705088000ULL;
        res->freeBytes = 389120000000ULL;
        res->writeMibs = 248.40;
        res->readMibs[0] = 612.84;
        res->readMibs[1] = 615.12;
        res->readMibs[2] = 614.05;
        res->readMedianMibs = 614.05;
        res->randAvgUs = 248.6;
        res->randMedUs = 236.4;
        res->randP95Us = 342.8;
        res->randMaxUs = 684.2;
        mean = 238.0; sigma = 52.0;
    } else if (preset == 1) {
        // Borderline card (~400 us, matches existing screenshot-result.jpg)
        snprintf(res->cardLabel, sizeof(res->cardLabel), "Samsung-256GB");
        res->totalBytes = 256288751616ULL;
        res->freeBytes = 254533435392ULL;
        res->writeMibs = 86.62;
        res->readMibs[0] = 601.98;
        res->readMibs[1] = 602.50;
        res->readMibs[2] = 607.27;
        res->readMedianMibs = 602.50;
        res->randAvgUs = 398.0;
        res->randMedUs = 385.9;
        res->randP95Us = 531.6;
        res->randMaxUs = 895.4;
        mean = 388.0; sigma = 76.0;
    } else {
        // Poor card (>= 600 us)
        snprintf(res->cardLabel, sizeof(res->cardLabel), "Hi-Disk-128GB");
        res->totalBytes = 127865454592ULL;
        res->freeBytes = 84210000000ULL;
        res->writeMibs = 201.46;
        res->readMibs[0] = 598.12;
        res->readMibs[1] = 599.91;
        res->readMibs[2] = 601.04;
        res->readMedianMibs = 599.91;
        res->randAvgUs = 634.5;
        res->randMedUs = 612.0;
        res->randP95Us = 842.7;
        res->randMaxUs = 1480.3;
        mean = 615.0; sigma = 118.0;
    }
    res->randIops = 1.0e6 / res->randAvgUs;

    double gib = 1024.0 * 1024.0 * 1024.0;
    res->totalGiB = (double)res->totalBytes / gib;
    res->freeGiB = (double)res->freeBytes / gib;
    res->usedPct = 100.0 * (double)(res->totalBytes - res->freeBytes) / (double)res->totalBytes;
    unsigned long long gibRound = (res->totalBytes + (1ULL << 29)) / (1ULL << 30);
    snprintf(res->logFileName, sizeof(res->logFileName),
             "SDCardProbe_%s_%s_%llu.log", res->timestamp, res->cardLabel, gibRound);
    snprintf(res->logPath, sizeof(res->logPath), "%s/%s", res->selfDir, res->logFileName);

    // Deterministic synthetic histogram matching the distribution shape
    uint64_t seed = 0x123456789ABCDEFULL ^ (uint64_t)(preset + 1) * 0x9E3779B9ULL;
    for (int i = 0; i < 2000; i++) {
        // Box-Muller-like sum of 6 uniforms
        double u = 0.0;
        for (int k = 0; k < 6; k++) {
            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            u += (double)((seed >> 33) & 0xFFFF) / 65536.0;
        }
        double z = (u - 3.0) * 1.41421356;
        double us = mean + z * sigma;
        if (i % 47 == 0) us += sigma * 2.1; // right tail spikes
        if (us < 40.0) us = 40.0;
        int bin = (int)(us / PROBE_HIST_STEP_US);
        if (bin >= PROBE_HIST_BINS) bin = PROBE_HIST_BINS - 1;
        res->histCounts[bin]++;
        if (res->histCounts[bin] > res->histMaxCount) res->histMaxCount = res->histCounts[bin];
    }

    // Build realistic raw log lines matching actual output
    LogSink sink;
    memset(&sink, 0, sizeof(sink));
    sink.res = res;
    logSinkEmit(&sink,
        "SDCardProbe v%s (SD-only build of ConsoleInfoProbe v3.2; own-folder writes: log, card.txt, one bench file deleted after use)\n",
        PROBE_VERSION);
    logSinkEmit(&sink, "============================\n");
    logSinkEmit(&sink, "SD card diagnostics\n");
    logSinkEmit(&sink, "  Card label (user input): %s (source: %s)\n", res->cardLabel, res->labelSource);
    logSinkEmit(&sink,
        "  statvfs raw: f_bsize=1 f_frsize=1 f_blocks=%llu f_bfree=%llu f_bavail=%llu f_files=0 f_ffree=0 f_fsid=0 f_flag=2 f_namemax=0\n",
        res->totalBytes, res->freeBytes, res->freeBytes);
    logSinkEmit(&sink, "  note: f_namemax is not written by fsdev on this stack; treat its value as unreliable\n");
    logSinkEmit(&sink, "  Cluster size: unavailable (fsdev statvfs reports block size as 1 byte on this stack, not the real cluster size; no other userland source)\n");
    logSinkEmit(&sink, "  Largest single file in sdmc:/ and sdmc:/switch: %llu bytes\n", res->largestFileBytes);
    logSinkEmit(&sink, "  Format (FAT32/exFAT): unavailable (no userland determination method on this stack: boot sector is not readable, no fs-type API exists, and statvfs carries no cluster size)\n");
    logSinkEmit(&sink, "  Volume label: unavailable (no userland API to read the SD volume label)\n");
    logSinkEmit(&sink, "  Capacity summary: total=%llu bytes (%.2f GiB), free=%llu bytes (%.2f GiB), used=%.1f%%\n",
                res->totalBytes, res->totalGiB, res->freeBytes, res->freeGiB, res->usedPct);
    logSinkEmit(&sink, "  Speed test method: bench file in own folder, 256 MiB, 1 MiB buffer; write x1 (fsync+close included), read back x3, median reported (approx.)\n");
    logSinkEmit(&sink, "  Write speed: 268435456 bytes (256 MiB) bench file in own folder, %.2f MiB/s (approx.)\n", res->writeMibs);
    logSinkEmit(&sink, "  Read speed: pass1=%.2f pass2=%.2f pass3=%.2f MiB/s, median=%.2f MiB/s (approx.)\n",
                res->readMibs[0], res->readMibs[1], res->readMibs[2], res->readMedianMibs);
    logSinkEmit(&sink, "  Random read method: 4 KiB blocks x2000, fixed-seed LCG offsets over the whole bench file, seek+read per sample, per-read timing (approx.)\n");
    logSinkEmit(&sink, "  Random read response (4 KiB x %d):\n", res->randCount);
    logSinkEmit(&sink, "    avg:    %.1f us   <- key figure (lower = faster response)\n", res->randAvgUs);
    logSinkEmit(&sink, "    median: %.1f us\n", res->randMedUs);
    logSinkEmit(&sink, "    p95:    %.1f us\n", res->randP95Us);
    logSinkEmit(&sink, "    max:    %.1f us\n", res->randMaxUs);
    logSinkEmit(&sink, "    IOPS:   %.0f\n", res->randIops);
    logSinkEmit(&sink, "    Reference (boot-rate tendency, not a guarantee): <=300us good / ~400us borderline / >=600us poor\n");
    logSinkEmit(&sink, "  Bench file: deleted\n\n");
    logSinkEmit(&sink, "Done.\n");
    logSinkEmit(&sink, "Log: %s\n", res->logPath);
    logSinkFlush(&sink);
}

void probeFillSampleProgress(ProbeProgress *prog, ProbePhase phase) {
    memset(prog, 0, sizeof(*prog));
    prog->phase = phase;
    prog->hasCapacity = 1;
    prog->totalGiB = 238.69;
    prog->freeGiB = 237.05;
    prog->usedPct = 0.7;
    if (phase == PROBE_PHASE_WRITE) {
        prog->phaseProgress = 0.56f;
        prog->overallProgress = 0.27f;
        prog->liveSpeedMibs = 142.8;
        prog->waveMax = 220.0f;
        for (int i = 0; i < 48; i++) {
            float v = 138.0f + sinf((float)i * 0.45f) * 18.0f + ((i % 7 == 0) ? -22.0f : 6.0f);
            pushWaveSample(prog, v);
        }
    } else if (phase == PROBE_PHASE_READ) {
        prog->writeDone = 1;
        prog->writeMibs = 148.35;
        prog->readPass = 2;
        prog->readDonePasses = 1;
        prog->readMibs[0] = 601.98;
        prog->phaseProgress = 0.55f;
        prog->overallProgress = 0.57f;
        prog->liveSpeedMibs = 604.2;
        prog->waveMax = 720.0f;
        for (int i = 0; i < 64; i++) {
            float v = 602.0f + sinf((float)i * 0.35f) * 12.0f + ((i % 11 == 0) ? -18.0f : 4.0f);
            pushWaveSample(prog, v);
        }
    } else {
        prog->phase = PROBE_PHASE_RANDOM;
        prog->writeDone = 1;
        prog->writeMibs = 86.62;
        prog->readDonePasses = 3;
        prog->readMibs[0] = 601.98;
        prog->readMibs[1] = 602.50;
        prog->readMibs[2] = 607.27;
        prog->readMedianMibs = 602.50;
        prog->randDone = 1350;
        prog->randTotal = 2000;
        prog->phaseProgress = 0.675f;
        prog->overallProgress = 0.89f;
        prog->liveAvgUs = 284.6;
        prog->waveMax = 620.0f;
        for (int i = 0; i < 64; i++) {
            float v = 278.0f + sinf((float)i * 0.6f) * 38.0f + ((i % 9 == 0) ? 145.0f : 0.0f);
            pushWaveSample(prog, v);
        }
    }
}
