// SDCardProbe v1.2 -- SD-card-test-only build of ConsoleInfoProbe
// v3.2. (v1.1: keyboard guide text follows the console language,
// the "[9]" section number was dropped from the heading, and the
// random-read result is printed as its own response block with a
// boot-rate reference line. See DESIGN.md, "SD専用版 v1.1変更点".
// v1.2: hbmenu icon added (icon.jpg); no functional changes.
// See DESIGN.md, "SD専用版 v1.2変更点".)
//
// Kazuma runs a same-console card-swap experiment (licensed Samsung
// vs Hi-Disk on the Zelda unit) to test whether the SD card affects
// the Civ/kaiHEN boot rate. The full probe takes time to run all of
// sections [1]-[8]; this build keeps ONLY the SD diagnostics (the
// former section [9] of the full probe) so each card swap is quick:
//
//   - software-keyboard card label at startup (card.txt preset,
//     confirmed label saved back to card.txt, cancel falls back to
//     card.txt, then "unknown") -- identical to v3.1/v3.2,
//   - SD diagnostics: statvfs, capacity, 256 MiB bench (write x1
//     with fsync+close, read back x3, median), 4 KiB random-read
//     latency x2000 (avg/median/p95/max/IOPS), bench file always
//     deleted, cluster/format/volume-label stay "unavailable" with
//     their reasons,
//   - the scrollable result viewer (same as v3.2),
//   - a generated log file name:
//       SDCardProbe_YYYYMMDD-HHMMSS_<card label>_<total GiB>.log
//     inside this tool's own SD folder
//     (sdmc:/switch/sd-card-probe/).
//
// Sections [1]-[8] of ConsoleInfoProbe (console info, battery,
// storage summary, clock, users, play history, network, save-data
// counts) are NOT present here and their services (psm, acc,
// pdm:qry, nifm, set:cal) are never initialized. Besides the SD file
// system, time is initialized solely to stamp the log file name
// (same as v3.1+), and -- since v1.1 -- set is initialized briefly
// in read-only fashion (setGetSystemLanguage / setMakeLanguage
// only, never any setsysSet* call) to pick the keyboard guide
// language, then exited again before the keyboard opens.
//
// Write policy (unchanged): this program never calls any write /
// create / delete / commit / setter API against console data. The
// only files it writes are its own outputs, all inside its own SD
// folder: the log file, card.txt (when a label is confirmed), and
// ONE bench file that is always deleted right after the measurement.
// See DESIGN.md ("SD専用版" chapter).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <switch.h>

static FILE *g_log = NULL;

// Card label state (resolved in main before the probe runs).
static char g_logPath[768];
static char g_cardLabel[32];
static int g_haveCardLabel = 0;
static char g_labelSource[96];

// ------------------------------------------------------------------
// On-screen log viewer (v3.2, unchanged). Every line printed through
// P() is also kept in a memory line buffer (wrapped to the console
// width), so after the probe finishes the user can scroll back
// through the whole output. The log file content is unchanged; the
// viewer is a screen-only addition. Safety caps: at most
// VIEW_MAX_LINES wrapped rows are kept; when the buffer fills, the
// oldest rows are dropped in chunks.
// ------------------------------------------------------------------
#define VIEW_MAX_LINES 1024
#define VIEW_LINE_LEN 128
#define VIEW_DROP_CHUNK 128

static char g_viewLines[VIEW_MAX_LINES][VIEW_LINE_LEN];
static int g_viewCount = 0;
static char g_viewPartial[VIEW_LINE_LEN];
static int g_viewPartialLen = 0;
static int g_viewWrap = 0; // wrap column, lazily read from the console

static int viewWrapCols(void) {
    if (g_viewWrap <= 0) {
        int w = 79;
        PrintConsole *con = consoleGetDefault();
        if (con && con->windowWidth >= 40)
            w = con->windowWidth - 1;
        if (w > VIEW_LINE_LEN - 1) w = VIEW_LINE_LEN - 1;
        g_viewWrap = w;
    }
    return g_viewWrap;
}

static void viewPushLineN(const char *s, size_t n) {
    if (g_viewCount >= VIEW_MAX_LINES) {
        int drop = VIEW_DROP_CHUNK;
        memmove(&g_viewLines[0], &g_viewLines[drop],
                (size_t)(g_viewCount - drop) * VIEW_LINE_LEN);
        g_viewCount -= drop;
    }
    if (n > VIEW_LINE_LEN - 1) n = VIEW_LINE_LEN - 1;
    memcpy(g_viewLines[g_viewCount], s, n);
    g_viewLines[g_viewCount][n] = '\0';
    g_viewCount++;
}

// Push one logical line, wrapped at the console width (an empty
// line pushes one blank row).
static void viewPushWrapped(const char *s, size_t len) {
    int wrap = viewWrapCols();
    if (len == 0) { viewPushLineN("", 0); return; }
    while (len > 0) {
        size_t n = len > (size_t)wrap ? (size_t)wrap : len;
        viewPushLineN(s, n);
        s += n;
        len -= n;
    }
}

static void viewFlushPartial(void) {
    if (g_viewPartialLen > 0) {
        viewPushWrapped(g_viewPartial, (size_t)g_viewPartialLen);
        g_viewPartialLen = 0;
        g_viewPartial[0] = '\0';
    }
}

// Feed formatted output into the line buffer. Text is split on
// '\n'; a trailing partial line is kept pending and continued by
// the next call, so consecutive P() calls compose in the buffer
// like they do on screen.
static void viewAddText(const char *text) {
    for (const char *p = text; ; p++) {
        char c = *p;
        if (c == '\0') return;
        if (c == '\n') {
            viewPushWrapped(g_viewPartial, (size_t)g_viewPartialLen);
            g_viewPartialLen = 0;
            g_viewPartial[0] = '\0';
            continue;
        }
        if (g_viewPartialLen >= VIEW_LINE_LEN - 1) {
            viewPushWrapped(g_viewPartial, (size_t)g_viewPartialLen);
            g_viewPartialLen = 0;
            g_viewPartial[0] = '\0';
        }
        g_viewPartial[g_viewPartialLen++] = c;
        g_viewPartial[g_viewPartialLen] = '\0';
    }
}

#define P(...) do { \
    char pbuf[1024]; \
    snprintf(pbuf, sizeof(pbuf), __VA_ARGS__); \
    viewAddText(pbuf); \
    printf("%s", pbuf); \
    if (g_log) { fprintf(g_log, "%s", pbuf); fflush(g_log); } \
    consoleUpdate(NULL); \
} while (0)

#define UNAVAIL(what, rc) P("  %s: unavailable (rc=0x%x)\n", what, rc)

// ------------------------------------------------------------------
// SD card diagnostics (from ConsoleInfoProbe v3.2 section [9],
//    unchanged except for this build's own folder; the "[9]"
//    numbering itself was dropped from the heading in v1.1)
//
// Format / cluster size: there is no userland route to the real
// values on this stack -- the boot sector cannot be read through the
// fs service, libnx/libounce expose no "get file system type" API,
// and fsdev's statvfs hardcodes f_bsize/f_frsize to 1 (verified by
// disassembling fsdev_statvfs in the shipped libounce binary and in
// the v1 ELF of ConsoleInfoProbe: blocks are counted in bytes, not
// in clusters). Those items therefore log "unavailable" plus the
// reason; one indirect piece of evidence IS collected (a single file
// larger than 4 GiB - 1 cannot exist on FAT32).
//
// Speed test (v3): one 256 MiB bench file inside this tool's own SD
// folder: write it once (fsync + close included), read it back 3
// times and report each pass plus the median. v3.2 adds a 4 KiB
// random-read latency test: sequential throughput did not separate
// cards whose kaiHEN boot rates differ, so per-read latency is
// measured instead. The bench file is the single exception to this
// tool's read-only rule and is always deleted right after the
// measurement. It never touches save data or any system area. Only
// POSIX calls (open/write/fsync/close/remove) are used, and the
// path is a single fixed location inside this program's own folder.
// ------------------------------------------------------------------
#define SD_DIR_FALLBACK "sdmc:/switch/sd-card-probe"

// Largest regular file directly inside a directory (non-recursive),
// used as FAT32/exFAT evidence. Returns 0 when nothing is found.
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
            (unsigned long long)st.st_size > best)
            best = (unsigned long long)st.st_size;
    }
    closedir(d);
    return best;
}

static int cmpU64(const void *a, const void *b) {
    u64 x = *(const u64 *)a, y = *(const u64 *)b;
    return (x > y) - (x < y);
}

// Bench: one 256 MiB bench file inside this tool's own folder.
// Write it once (fsync + close included in the timing), then read
// the same file back 3 times and report each pass plus the median,
// then run the v3.2 random-read latency test on the same file. The
// bench file is always deleted afterwards, on every path, and the
// deletion result is logged.
static void sdBenchTest(const char *selfDir) {
    char benchPath[768];
    snprintf(benchPath, sizeof(benchPath), "%s/bench.tmp",
             selfDir ? selfDir : SD_DIR_FALLBACK);

    P("  Speed test method: bench file in own folder, 256 MiB, 1 MiB buffer; "
      "write x1 (fsync+close included), read back x3, median reported (approx.)\n");

    // The bench file needs 256 MiB plus slack on the card.
    struct statvfs sv;
    if (statvfs("sdmc:/", &sv) == 0) {
        unsigned long long avail = (unsigned long long)sv.f_bavail * sv.f_frsize;
        if (avail < (300ull << 20)) {
            P("  Speed test: unavailable (not enough free space for the 256 MiB bench file)\n");
            return;
        }
    }

    remove(benchPath); // clear a stale file from an interrupted run

    const size_t chunk = 1u << 20;   // 1 MiB buffer
    const int chunks = 256;          // 256 MiB total
    const unsigned long long bytes = (unsigned long long)chunk * (unsigned)chunks;
    char *buf = (char *)malloc(chunk);
    if (!buf) {
        P("  Speed test: unavailable (out of memory)\n");
        return;
    }
    for (size_t i = 0; i < chunk; i++) buf[i] = (char)(i * 31u + 7u);

    // --- write pass (fsync + close included) ------------------------
    int fd = open(benchPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        free(buf);
        P("  Speed test: unavailable (cannot create bench file in own folder)\n");
        return;
    }
    int ok = 1;
    u64 t0 = armGetSystemTick();
    for (int i = 0; i < chunks && ok; i++) {
        size_t off = 0;
        while (off < chunk) {
            ssize_t n = write(fd, buf + off, chunk - off);
            if (n <= 0) { ok = 0; break; }
            off += (size_t)n;
        }
    }
    if (ok) fsync(fd);
    close(fd);
    u64 t1 = armGetSystemTick();

    double writeMibs = 0.0;
    if (ok) {
        u64 ns = armTicksToNs(t1 - t0);
        if (ns > 0)
            writeMibs = ((double)bytes / (1024.0 * 1024.0)) / ((double)ns / 1.0e9);
        else
            ok = 0;
    }

    // --- read-back passes x3 -----------------------------------------
    double readMibs[3] = {0.0, 0.0, 0.0};
    int readOk = 0;
    // v3.2 random-read latency results (filled below; randCount stays
    // 0 when no sample completed).
    int randCount = 0;
    double randAvgUs = 0.0, randMedUs = 0.0, randP95Us = 0.0;
    double randMaxUs = 0.0, randIops = 0.0;
    if (ok) {
        fd = open(benchPath, O_RDONLY);
        if (fd >= 0) {
            for (int p = 0; p < 3; p++) {
                lseek(fd, 0, SEEK_SET);
                unsigned long long got = 0;
                ssize_t n = 0;
                u64 r0 = armGetSystemTick();
                while ((n = read(fd, buf, chunk)) > 0)
                    got += (unsigned long long)n;
                u64 r1 = armGetSystemTick();
                u64 ns = armTicksToNs(r1 - r0);
                if (n < 0 || got != bytes || ns == 0) break;
                readMibs[p] = ((double)got / (1024.0 * 1024.0)) / ((double)ns / 1.0e9);
                readOk++;
            }

            // --- random read latency (v3.2) --------------------------
            // Sequential throughput did not separate cards whose
            // kaiHEN boot rates differ (licensed Samsung read ~592
            // MiB/s vs Hi-Disk ~600 MiB/s), but the FS race reads
            // many small files on a precise schedule, so per-read
            // latency is the metric that might. 2000 reads of 4 KiB
            // at offsets from a fixed-seed LCG (Knuth MMIX constants)
            // spread over the whole bench file, so the pattern is
            // reproducible run to run. Each sample is one seek+read,
            // timed individually with armGetSystemTick; the latency
            // array is then sorted for median / p95.
            {
                const int samples = 2000;
                const unsigned long long blk = 4096;
                const unsigned long long nBlocks = bytes / blk; // 65536
                u64 *lat = (u64 *)malloc(sizeof(u64) * (size_t)samples);
                if (lat) {
                    u64 lcg = 0x9E3779B97F4A7C15ULL; // fixed seed
                    int done = 0;
                    for (int i = 0; i < samples; i++) {
                        lcg = lcg * 6364136223846793005ULL + 1442695040888963407ULL;
                        unsigned long long off =
                            ((unsigned long long)(lcg >> 33) % nBlocks) * blk;
                        u64 q0 = armGetSystemTick();
                        if (lseek(fd, (off_t)off, SEEK_SET) < 0) break;
                        size_t gotr = 0;
                        int bad = 0;
                        while (gotr < blk) {
                            ssize_t n = read(fd, buf + gotr, blk - gotr);
                            if (n <= 0) { bad = 1; break; }
                            gotr += (size_t)n;
                        }
                        u64 q1 = armGetSystemTick();
                        if (bad) break;
                        lat[done++] = armTicksToNs(q1 - q0);
                    }
                    if (done > 0) {
                        qsort(lat, (size_t)done, sizeof(u64), cmpU64);
                        u64 sum = 0;
                        for (int i = 0; i < done; i++) sum += lat[i];
                        double avgNs = (double)sum / (double)done;
                        randCount = done;
                        randAvgUs = avgNs / 1000.0;
                        randMedUs = (double)lat[done / 2] / 1000.0;
                        randP95Us = (double)lat[(done * 95) / 100] / 1000.0;
                        randMaxUs = (double)lat[done - 1] / 1000.0;
                        randIops = avgNs > 0.0 ? 1.0e9 / avgNs : 0.0;
                    }
                    free(lat);
                }
            }
            close(fd);
        }
    }

    int del = remove(benchPath); // always attempted, success or failure
    free(buf);

    if (!ok) {
        P("  Write speed: unavailable (bench write failed; bench file %s)\n",
          del == 0 ? "deleted" : "DELETE FAILED");
        return;
    }
    P("  Write speed: %llu bytes (256 MiB) bench file in own folder, %.2f MiB/s (approx.)\n",
      bytes, writeMibs);
    if (readOk == 3) {
        double v[3] = {readMibs[0], readMibs[1], readMibs[2]};
        for (int i = 0; i < 2; i++)
            for (int j = i + 1; j < 3; j++)
                if (v[j] < v[i]) { double t = v[i]; v[i] = v[j]; v[j] = t; }
        P("  Read speed: pass1=%.2f pass2=%.2f pass3=%.2f MiB/s, median=%.2f MiB/s (approx.)\n",
          readMibs[0], readMibs[1], readMibs[2], v[1]);
    } else {
        P("  Read speed: unavailable (read-back completed %d/3 passes)\n", readOk);
    }
    P("  Random read method: 4 KiB blocks x2000, fixed-seed LCG offsets over the whole bench file, seek+read per sample, per-read timing (approx.)\n");
    if (randCount > 0) {
        // v1.1: the response figures get their own block instead of
        // one packed summary line, so the avg -- the figure the
        // boot-rate comparison actually keys on -- stands out in
        // excerpts. The Reference line carries the rough tendency
        // observed in the 2026-12-24 card/boot-rate measurements;
        // it is a tendency from a small sample, not a guarantee.
        P("  Random read response (4 KiB x %d):\n", randCount);
        P("    avg:    %.1f us   <- key figure (lower = faster response)\n", randAvgUs);
        P("    median: %.1f us\n", randMedUs);
        P("    p95:    %.1f us\n", randP95Us);
        P("    max:    %.1f us\n", randMaxUs);
        P("    IOPS:   %.0f\n", randIops);
        P("    Reference (boot-rate tendency, not a guarantee): <=300us good / ~400us borderline / >=600us poor\n");
    } else {
        P("  Random read response (4 KiB): unavailable (no completed samples)\n");
    }
    P("  Bench file: %s\n", del == 0 ? "deleted" : "DELETE FAILED");
}

static void probeSdDiagnostics(const char *selfPath) {
    P("SD card diagnostics\n");
    // v3.2: repeat the card label inside this section itself, so an
    // excerpt of just this section (the part users actually share)
    // still says which card was measured.
    P("  Card label (user input): %s (source: %s)\n", g_cardLabel, g_labelSource);

    // Derive this tool's own folder from argv[0] when possible.
    char selfDir[640];
    const char *dir = SD_DIR_FALLBACK;
    if (selfPath) {
        const char *slash = strrchr(selfPath, '/');
        if (slash && slash != selfPath && (size_t)(slash - selfPath) < sizeof(selfDir)) {
            memcpy(selfDir, selfPath, (size_t)(slash - selfPath));
            selfDir[slash - selfPath] = '\0';
            dir = selfDir;
        }
    }

    // --- raw statvfs evidence --------------------------------------
    struct statvfs sv;
    memset(&sv, 0, sizeof(sv));
    int haveSv = (statvfs("sdmc:/", &sv) == 0);
    if (haveSv) {
        P("  statvfs raw: f_bsize=%lu f_frsize=%lu f_blocks=%llu f_bfree=%llu "
          "f_bavail=%llu f_files=%llu f_ffree=%llu f_fsid=%lu f_flag=%lu f_namemax=%lu\n",
          sv.f_bsize, sv.f_frsize,
          (unsigned long long)sv.f_blocks, (unsigned long long)sv.f_bfree,
          (unsigned long long)sv.f_bavail, (unsigned long long)sv.f_files,
          (unsigned long long)sv.f_ffree, sv.f_fsid, sv.f_flag, sv.f_namemax);
        P("  note: f_namemax is not written by fsdev on this stack; treat its value as unreliable\n");
    } else {
        P("  statvfs raw: unavailable\n");
    }

    // --- cluster size ----------------------------------------------
    if (haveSv && sv.f_frsize > 1) {
        P("  Cluster size: %lu bytes (statvfs f_frsize)\n", sv.f_frsize);
    } else {
        P("  Cluster size: unavailable (fsdev statvfs reports block size as 1 byte on this stack, not the real cluster size; no other userland source)\n");
    }

    // --- format (FAT32 / exFAT) ------------------------------------
    unsigned long long largest = largestFileInDir("sdmc:/");
    unsigned long long l2 = largestFileInDir("sdmc:/switch");
    if (l2 > largest) largest = l2;
    if (largest > 0)
        P("  Largest single file in sdmc:/ and sdmc:/switch: %llu bytes\n", largest);

    unsigned long long totalBytes = 0;
    if (haveSv) totalBytes = (unsigned long long)sv.f_blocks * sv.f_frsize;
    if (largest > 0xFFFFFFFFull) {
        P("  Format: exFAT (strong indirect evidence: a single file over 4 GiB - 1 exists, which FAT32 cannot hold; not a direct determination)\n");
    } else if (totalBytes > 2199023255552ull) { // 2 TiB
        P("  Format: exFAT (strong indirect evidence: volume exceeds the 2 TiB FAT32 limit; not a direct determination)\n");
    } else {
        P("  Format (FAT32/exFAT): unavailable (no userland determination method on this stack: boot sector is not readable, no fs-type API exists, and statvfs carries no cluster size)\n");
    }

    // --- volume label ------------------------------------------------
    P("  Volume label: unavailable (no userland API to read the SD volume label)\n");

    // --- capacity summary --------------------------------------------
    FsFileSystem fs;
    Result rc = fsOpenSdCardFileSystem(&fs);
    if (R_SUCCEEDED(rc)) {
        s64 total = 0, freeb = 0;
        Result rcT = fsFsGetTotalSpace(&fs, "/", &total);
        Result rcF = fsFsGetFreeSpace(&fs, "/", &freeb);
        if (R_SUCCEEDED(rcT) && R_SUCCEEDED(rcF) && total > 0) {
            double gib = 1024.0 * 1024.0 * 1024.0;
            double usedPct = 100.0 * (double)(total - freeb) / (double)total;
            P("  Capacity summary: total=%lld bytes (%.2f GiB), free=%lld bytes (%.2f GiB), used=%.1f%%\n",
              (long long)total, (double)total / gib,
              (long long)freeb, (double)freeb / gib, usedPct);
        } else {
            P("  Capacity summary: unavailable (rcT=0x%x rcF=0x%x)\n", rcT, rcF);
        }
        fsFsClose(&fs);
    } else UNAVAIL("Capacity summary (SD file system)", rc);

    // --- speed test (bench) ------------------------------------------
    sdBenchTest(dir);

    P("\n");
}

// ------------------------------------------------------------------
// Log file naming:
//   <own folder>/SDCardProbe_YYYYMMDD-HHMMSS_<label>_<GiB>.log
// The timestamp is the console's local time (time service) and the
// GiB figure is the SD total capacity from statvfs (rounded to the
// nearest GiB). "Own folder" always means the folder this NRO was
// launched from, derived from argv[0] -- never a hard-coded path --
// so renaming the folder and the NRO together keeps everything
// (card.txt, bench.tmp, log) in the renamed folder.
//
// Card label resolution (there is no API to detect the card brand,
// so the user supplies the label; identical to ConsoleInfoProbe
// v3.1/v3.2):
//   1. card.txt in this tool's own folder is read as the preset.
//   2. The software keyboard (swkbd applet) opens before the log is
//      created, pre-filled with the preset, and asks for the label.
//   3. A confirmed, non-empty input wins: it is sanitized the same
//      way as card.txt (only [A-Za-z0-9_-], max 24 chars) and saved
//      back to card.txt so it becomes the next run's preset.
//   4. Cancel / empty input / swkbd failure falls back to the
//      card.txt preset, and with no preset either, to "unknown".
// ------------------------------------------------------------------
// Keep only filename-safe characters [A-Za-z0-9_-], max 24 chars.
static void sanitizeLabel(const char *in, char *out, size_t outSize) {
    size_t max = outSize - 1;
    if (max > 24) max = 24;
    size_t w = 0;
    for (size_t i = 0; in && in[i] && w < max; i++) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_')
            out[w++] = (char)c;
    }
    out[w] = '\0';
}

// Read and sanitize the first line of card.txt. Returns 1 when a
// non-empty label was found.
static int readCardTxt(const char *dir, char *out, size_t outSize) {
    if (outSize) out[0] = '\0';
    char path[768];
    snprintf(path, sizeof(path), "%s/card.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    char *got = fgets(line, sizeof(line), f);
    fclose(f);
    if (!got) return 0;
    sanitizeLabel(line, out, outSize);
    return out[0] != '\0';
}

// Pick the keyboard guide text in the console's own language
// (v1.1). Japanese consoles get the Japanese text; every other
// language -- and any failure reading the language -- falls back
// to English. Read-only use of set: setInitialize ->
// setGetSystemLanguage -> setMakeLanguage -> setExit, and no
// setsysSet* call is ever made.
static const char *keyboardGuideText(void) {
    static const char *textJa =
        "SDカード名・ブランドを入力してください (例: SanDisk-512G)";
    static const char *textEn =
        "Enter SD card name / brand (e.g. SanDisk-512G)";
    if (R_FAILED(setInitialize())) return textEn;
    const char *ret = textEn;
    u64 code = 0;
    SetLanguage lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setGetSystemLanguage(&code)) &&
        R_SUCCEEDED(setMakeLanguage(code, &lang)) &&
        lang == SetLanguage_JA)
        ret = textJa;
    setExit();
    return ret;
}

// Show the software keyboard and ask for the card label, pre-filled
// with the preset. Returns 1 when the user confirmed a string that
// is still non-empty after sanitizing; 0 on cancel, empty input or
// any swkbd error (the caller then falls back, never crashes).
static int promptCardLabel(const char *preset, char *out, size_t outSize) {
    if (outSize) out[0] = '\0';
    SwkbdConfig c;
    Result rc = swkbdCreate(&c, 0);
    if (R_FAILED(rc)) return 0;
    swkbdConfigMakePresetDefault(&c);
    swkbdConfigSetGuideText(&c, keyboardGuideText());
    if (preset && preset[0])
        swkbdConfigSetInitialText(&c, preset);
    swkbdConfigSetStringLenMax(&c, 24);
    char raw[256];
    raw[0] = '\0';
    rc = swkbdShow(&c, raw, sizeof(raw));
    swkbdClose(&c);
    if (R_FAILED(rc)) return 0; // cancelled or applet error
    sanitizeLabel(raw, out, outSize);
    return out[0] != '\0';
}

// Save a confirmed label to card.txt (own folder only), so it is the
// preset on the next run.
static void saveCardTxt(const char *dir, const char *label) {
    char path[768];
    snprintf(path, sizeof(path), "%s/card.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%s\n", label);
    fclose(f);
}

// Resolve the final card label: keyboard input > card.txt > unknown.
static void resolveCardLabel(const char *dir) {
    char preset[32];
    int havePreset = readCardTxt(dir, preset, sizeof(preset));

    printf("Card label: opening the software keyboard...\n");
    printf("(Cancel or leave empty to keep: %s)\n",
           havePreset ? preset : "unknown");
    consoleUpdate(NULL);

    char entered[32];
    if (promptCardLabel(preset, entered, sizeof(entered))) {
        snprintf(g_cardLabel, sizeof(g_cardLabel), "%s", entered);
        g_haveCardLabel = 1;
        saveCardTxt(dir, g_cardLabel);
        snprintf(g_labelSource, sizeof(g_labelSource),
                 "software keyboard input (saved to card.txt)");
    } else if (havePreset) {
        snprintf(g_cardLabel, sizeof(g_cardLabel), "%s", preset);
        g_haveCardLabel = 1;
        snprintf(g_labelSource, sizeof(g_labelSource),
                 "card.txt (keyboard cancelled, empty or unavailable)");
    } else {
        snprintf(g_cardLabel, sizeof(g_cardLabel), "unknown");
        g_haveCardLabel = 0;
        snprintf(g_labelSource, sizeof(g_labelSource),
                 "none (no keyboard input, no card.txt)");
    }
}

static void getTimestampStr(char *out, size_t outSize) {
    snprintf(out, outSize, "00000000-000000");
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
}

// Render one page of the line buffer, with the operation guide and
// the current position on the last console row.
static void viewRender(int top, int rows) {
    consoleClear();
    int shown = 0;
    for (int i = 0; i < rows && top + i < g_viewCount; i++) {
        printf("%s\n", g_viewLines[top + i]);
        shown++;
    }
    for (int i = shown; i < rows; i++) printf("\n");
    int last = top + shown;
    if (last < 1) last = 1;
    printf("-- Up/Down scroll / L R page / + exit -- %d/%d", last, g_viewCount);
    consoleUpdate(NULL);
}

// Viewer mode: D-pad Up/Down scrolls one line (auto-repeat while
// held), L/R and ZL/ZR page, + exits. Starts at the end of the
// output, where the live run left off; scroll up for the beginning.
static void runLogViewer(void) {
    viewFlushPartial();
    int rows = 44;
    PrintConsole *con = consoleGetDefault();
    if (con && con->windowHeight >= 12)
        rows = con->windowHeight - 1; // last row is the status line
    int maxTop = g_viewCount - rows;
    if (maxTop < 0) maxTop = 0;
    int top = maxTop;

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    viewRender(top, rows);
    int heldFrames = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad); // current held state (this libnx has no padGetButtonsHeld)
        if (down & HidNpadButton_Plus) break;

        int delta = 0;
        if (down & (HidNpadButton_L | HidNpadButton_ZL)) delta = -rows;
        else if (down & (HidNpadButton_R | HidNpadButton_ZR)) delta = rows;

        int dir = (held & HidNpadButton_Down) ? 1 :
                  (held & HidNpadButton_Up) ? -1 : 0;
        if (dir != 0) {
            heldFrames++;
            if (heldFrames == 1 || (heldFrames > 25 && (heldFrames - 25) % 3 == 0))
                delta = dir;
        } else {
            heldFrames = 0;
        }

        if (delta != 0) {
            int nt = top + delta;
            if (nt < 0) nt = 0;
            if (nt > maxTop) nt = maxTop;
            if (nt != top) {
                top = nt;
                viewRender(top, rows);
            }
        }
        consoleUpdate(NULL);
    }
}

static unsigned long long sdTotalGiB(void) {
    struct statvfs sv;
    if (statvfs("sdmc:/", &sv) != 0) return 0;
    unsigned long long total = (unsigned long long)sv.f_blocks * sv.f_frsize;
    const unsigned long long gib = 1024ull * 1024 * 1024;
    return (total + gib / 2) / gib; // nearest GiB
}

int main(int argc, char **argv) {
    const char *selfPath = NULL;
    if (argc > 0 && argv && argv[0] && strchr(argv[0], '/'))
        selfPath = argv[0];

    consoleInit(NULL);

    // Own folder = the folder this NRO was launched from, derived
    // from argv[0] (same derivation as probeSdDiagnostics). The
    // fixed fallback only applies when argv[0] carries no path at
    // all; renaming the folder together with the NRO therefore
    // keeps card.txt, bench.tmp and the log in the renamed folder.
    char selfDirBuf[640];
    const char *dir = SD_DIR_FALLBACK;
    if (selfPath) {
        const char *slash = strrchr(selfPath, '/');
        if (slash && slash != selfPath && (size_t)(slash - selfPath) < sizeof(selfDirBuf)) {
            memcpy(selfDirBuf, selfPath, (size_t)(slash - selfPath));
            selfDirBuf[slash - selfPath] = '\0';
            dir = selfDirBuf;
        }
    }

    // Ask for the card label on the software keyboard (before the
    // log exists; the prompts go to the screen only), then build the
    // generated log file name (date/time + label + GiB).
    resolveCardLabel(dir);
    char stamp[32];
    getTimestampStr(stamp, sizeof(stamp));
    unsigned long long gib = sdTotalGiB();
    snprintf(g_logPath, sizeof(g_logPath),
             "%s/SDCardProbe_%s_%s_%llu.log",
             dir, stamp, g_cardLabel, gib);

    g_log = fopen(g_logPath, "w");

    P("SDCardProbe v1.2 (SD-only build of ConsoleInfoProbe v3.2; own-folder writes: log, card.txt, one bench file deleted after use)\n");
    P("============================\n");
    // The card label and the log file name are shown on screen only.
    // The log header does not repeat them: the label lives in the
    // SD diagnostics section (next to the measurements it belongs
    // to) and the file name already carries both the label and the
    // timestamp.
    printf("Card label: %s (%s)\n", g_cardLabel, g_labelSource);
    printf("Log file: %s\n", g_logPath);
    consoleUpdate(NULL);
    if (g_log) { fprintf(g_log, "\n"); fflush(g_log); }

    // SD diagnostics only -- sections [1]-[8] of the full probe do
    // not exist in this build and their services are never started.
    probeSdDiagnostics(selfPath);

    P("Done.\n");

    if (g_log) { fclose(g_log); g_log = NULL; }
    P("\nLog: %s\n", g_logPath);

    // Scrollable viewer over everything printed above
    // (+ exits from inside the viewer).
    runLogViewer();

    consoleExit(NULL);
    return 0;
}
