#ifndef SDCARDPROBE_PROBE_H
#define SDCARDPROBE_PROBE_H

#include <stddef.h>
#include <stdint.h>

#define PROBE_VERSION "2.0.0"
#define PROBE_SD_DIR_FALLBACK "sdmc:/switch/sd-card-probe"

#define PROBE_HIST_BINS 25
#define PROBE_HIST_STEP_US 40.0
#define PROBE_WAVE_POINTS 96

#define PROBE_LOG_MAX_LINES 512
#define PROBE_LOG_LINE_LEN 256

typedef enum {
    PROBE_PHASE_IDLE = 0,
    PROBE_PHASE_INFO,
    PROBE_PHASE_WRITE,
    PROBE_PHASE_READ,
    PROBE_PHASE_RANDOM,
    PROBE_PHASE_DONE
} ProbePhase;

typedef enum {
    LABEL_SRC_KEYBOARD = 0,
    LABEL_SRC_CARD_TXT,
    LABEL_SRC_NONE
} LabelSourceKind;

typedef enum {
    FORMAT_UNAVAILABLE = 0,
    FORMAT_EXFAT_OVER_4G_FILE,
    FORMAT_EXFAT_OVER_2T_VOL
} FormatEvidence;

typedef struct {
    ProbePhase phase;
    float phaseProgress;   // 0.0 .. 1.0
    float overallProgress; // 0.0 .. 1.0
    int readPass;          // 1..3 during PROBE_PHASE_READ
    int randDone;
    int randTotal;
    double liveSpeedMibs;  // during write/read
    double liveAvgUs;      // during random read
    float wave[PROBE_WAVE_POINTS];
    int waveCount;
    float waveMax;
    // Partial completed metrics shown live during benchmark
    int hasCapacity;
    double totalGiB;
    double freeGiB;
    double usedPct;
    int writeDone;
    double writeMibs;
    int readDonePasses;
    double readMibs[3];
    double readMedianMibs;
} ProbeProgress;

typedef struct {
    char selfDir[640];
    char cardLabel[32];
    int haveCardLabel;
    LabelSourceKind labelSrcKind;
    char labelSource[96];
    char timestamp[32];
    char logPath[896];
    char logFileName[160];
    int logWritten;

    // Storage / FS metadata
    int haveStatvfs;
    unsigned long f_frsize;
    int hasClusterSize;
    unsigned long clusterSize;
    unsigned long long largestFileBytes;
    FormatEvidence formatEvidence;

    int hasCapacity;
    unsigned long long totalBytes;
    unsigned long long freeBytes;
    double totalGiB;
    double freeGiB;
    double usedPct;

    // Speed benchmark
    int benchSkippedLowSpace;
    int benchSkippedOom;
    int benchSkippedOpen;
    int writeOk;
    double writeMibs;

    int readOkCount;
    double readMibs[3];
    double readMedianMibs;

    int randCount;
    double randAvgUs;
    double randMedUs;
    double randP95Us;
    double randMaxUs;
    double randIops;

    int histCounts[PROBE_HIST_BINS];
    int histMaxCount;

    float wave[PROBE_WAVE_POINTS];
    int waveCount;
    float waveMax;

    int benchCreated;
    int benchDeleted; // 1 = deleted, 0 = delete failed, -1 = not applicable
    int aborted;

    // Raw log lines for the in-app log viewer (exact lines written to log)
    char logLines[PROBE_LOG_MAX_LINES][PROBE_LOG_LINE_LEN];
    int logLineCount;
} ProbeResult;

// Return 1 to continue, 0 to abort safely (bench file will still be deleted).
typedef int (*ProbeProgressCb)(const ProbeProgress *prog, void *userData);

// Utility helpers
void probeDeriveSelfDir(const char *argv0, char *outDir, size_t outSize);
void probeSanitizeLabel(const char *in, char *out, size_t outSize);
int probeReadCardTxt(const char *dir, char *out, size_t outSize);
void probeSaveCardTxt(const char *dir, const char *label);

// System language detection (1 = Japanese, 0 = English/other). Read-only set service on Switch.
int probeDetectJapaneseSystem(void);

// Prompt card label via Switch software keyboard (returns 1 if confirmed non-empty).
// On desktop, returns 0.
int probePromptCardLabelSwkbd(const char *preset, int isJapanese, char *out, size_t outSize);

// Apply resolved card label info into ProbeResult (keyboard > card.txt > unknown).
void probeSetCardLabel(ProbeResult *res, const char *dir,
                       const char *enteredLabel, int hasEntered);

// Run the full SD card diagnostics + benchmark, writing the log file and calling progressCb.
void probeRun(ProbeResult *res, const char *selfDir, ProbeProgressCb progressCb, void *userData);

// Desktop preview helper: populate realistic sample data (0=good, 1=borderline, 2=poor).
void probeFillSampleResult(ProbeResult *res, int preset);
void probeFillSampleProgress(ProbeProgress *prog, ProbePhase phase);

#endif // SDCARDPROBE_PROBE_H
