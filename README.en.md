# SDCardProbe

![SDCardProbe icon](icon.jpg)

[Japanese README](README.md)

A microSD card speed measurement tool for Nintendo Switch 2 (kaiHEN environment).
This is an SD-only build: it does not read any console information.

## What it measures

- Capacity / free space / usage
- Write speed (measured with a 256 MiB bench file created in its own folder)
- Sequential read speed (median of 3 passes)
- Random read response (4 KiB x 2000 reads: avg / median / p95 / max / IOPS)

## How to use

1. Extract the release zip to the root of your SD card (this places `switch/sd-card-probe/sd-card-probe.nro`)
2. Launch SDCardProbe from hbmenu
3. Enter the card name / brand with the software keyboard (both keyboard guide and UI switch automatically to Japanese on Japanese consoles and English otherwise. Your entry is saved to `card.txt` and used as the default next time)
4. Watch live step progress and real-time speed / latency waveforms during measurement
5. Review the graphical result dashboard, and check the log file `SDCardProbe_YYYYMMDD-HHMMSS_<label>_<total GiB>.log` in its own folder (format is 100% compatible with v1.x)

### Controls (Result Screen)

- `L` / `R` (or touch): Switch between **Dashboard** and **Raw Log**
- `Up` / `Down`, `ZL` / `ZR` (Raw Log tab): Scroll and page through log lines
- `Y`: Re-run benchmark with the current card label
- `X`: Change card label via keyboard and re-run
- `-`: Toggle Japanese / English UI
- `+`: Exit

## Screenshots

Dashboard on real hardware (v2.0.0)

![Dashboard on hardware](docs/screenshot-v2-dashboard-live.jpg)

Measuring random read (on hardware)

![Random read measuring](docs/screenshot-v2-random-live.jpg)

Measuring sequential read (on hardware)

![Sequential read measuring](docs/screenshot-v2-seqread-live.jpg)

Dashboard (English example)

![English Dashboard](docs/screenshot-v2-dashboard-en.png)

Dashboard (Japanese / Good card example)

![Japanese Dashboard](docs/screenshot-v2-dashboard-ja.png)

Live waveform during measurement

![Live Progress](docs/screenshot-v2-progress-ja.png)

Raw log viewer

![Raw Log](docs/screenshot-v2-rawlog-ja.png)

In hbmenu (icon, title, author, version)

![hbmenu](docs/screenshot-hbmenu.jpg)

Entering the card name (software keyboard at startup)

![Card name input](docs/screenshot-keyboard-input.jpg)

## Relation to kaiHEN boot rate (test results, 2026-12-24)

In hands-on testing of the kaiHEN boot rate via Civ 7 against several SD cards, the **average random read response time showed a tendency to correlate with the boot success rate**.

| Random read avg | Boot rate tendency |
|---|---|
| <= 300 us | Good |
| Around 400 us | Borderline |
| >= 600 us | Poor |

- This is **a tendency, not a guarantee**. The number of trials is still small (about 5–10 boots per card).
- Sequential read speed (roughly 600 MiB/s, nearly identical across cards) showed no relation to the boot rate.

## Safety

- Writes only occur inside its own folder (`bench.tmp` 256 MiB, log file, `card.txt`), and the bench file is always deleted automatically after measurement, whether the test succeeds, fails, or is aborted.
- It never writes to console settings, save data, or system data (verified by a symbol check: no console-data write APIs are linked).

## What it cannot measure

No userland API exists for the following, so they cannot be obtained:

- Direct detection of the format (FAT32 / exFAT)
- Cluster size
- Volume label
- Direct detection of microSD Express vs. regular microSD

## Building

Requires devkitPro + ounce-devkit (libounce). No extra portlibs (such as SDL2) are required; rendering uses libnx's standard framebuffer plus bundled RomFS fonts (`-lnx -lm` only).

```sh
export DEVKITPRO=<path to devkitPro>
make
```

Desktop UI preview generator on Linux (zero extra dependencies, plain `cc`):

```sh
./desktop.sh
./sd-card-probe-preview --preview ./preview_out
```

## Changelog

- **v2.0.0**: Full graphical UI (1280x720 dark-navy & cyan theme, arc speedometer gauge, kaiHEN boot-rate tendency badge, latency distribution histogram, live measurement progress & waveform, raw log viewer tab, re-run / rename card, automatic & toggleable Japanese/English UI, touch support). Measurement logic, log format, and safety policy remain 100% compatible with v1.2.0
- **v1.2.0** (first full release): added the app icon (shown in hbmenu); set the hbmenu title / author / version (SDCardProbe / kazumogux / 1.2.0); English keyboard guide verified on real hardware
- **v1.1** (pre-release): keyboard guide switches Japanese/English by console language; added the random-response block in the log

## Thanks

- The developers of libnx / ounce-devkit (libounce)
- Niwatchi-san, for providing validation data

## License & Third-Party Assets

Core code is licensed under GPL-2.0 (see [LICENSE](LICENSE)). Bundled assets (licenses in `vendor/`):

- `stb_truetype.h` (Public Domain / MIT)
- `romfs/Outfit.ttf` (SIL Open Font License 1.1, `vendor/OUTFIT-LICENSE`)
- `romfs/ipagp.ttf` (IPA Font License v1.0, `vendor/IPA-FONT-LICENSE`)
