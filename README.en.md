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
3. Enter the card name / brand with the software keyboard (the guide text is shown in Japanese when the system language is Japanese, and in English otherwise. Your entry is saved to `card.txt` and used as the default next time)
4. Results are shown on screen (scrollable with the D-pad / L / R) and written to a log file `SDCardProbe_YYYYMMDD-HHMMSS_<label>_<total GiB>.log` in its own folder
5. Press `+` to exit

## Screenshots

In hbmenu (icon, title, author, version)

![hbmenu](docs/screenshot-hbmenu.jpg)

Entering the card name (software keyboard at startup)

![Card name input](docs/screenshot-keyboard-input.jpg)

Result screen

![Result](docs/screenshot-result.jpg)

Input guide in English (the guide switches Japanese/English by console language)

![English keyboard](docs/screenshot-keyboard-en.jpg)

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

- The only write is to a bench file (256 MiB) inside its own folder, and the file is always deleted automatically after measurement, whether the test succeeds or fails.
- It never writes to console settings, save data, or system data (verified by a symbol check: no console-data write APIs are linked).

## What it cannot measure

No userland API exists for the following, so they cannot be obtained:

- Direct detection of the format (FAT32 / exFAT)
- Cluster size
- Volume label
- Direct detection of microSD Express vs. regular microSD

## Building

Requires devkitPro + ounce-devkit (libounce).

```sh
export DEVKITPRO=<path to devkitPro>
make
```

## Changelog

- **v1.2.0** (first full release): added the app icon (shown in hbmenu); set the hbmenu title / author / version (SDCardProbe / kazumogux / 1.2.0); English keyboard guide verified on real hardware
- **v1.1** (pre-release): keyboard guide switches Japanese/English by console language; added the random-response block in the log

## Thanks

- The developers of libnx / ounce-devkit (libounce)
- Niwatchi-san, for providing validation data

## License

GPL-2.0 (see [LICENSE](LICENSE))
