# Build and Flash

## Prerequisites

- **arduino-cli** (or Arduino IDE 2.x) installed.
- **ESP32 core** `esp32:esp32` 3.3.5.
- **Libraries:** `M5Cardputer` (pulls `M5Unified` + `M5GFX`) and `LibSSH-ESP32`.

### Installation (once)

```bash
# ESP32 board index (if you don't have it yet)
arduino-cli config add board_manager.additional_urls \
  https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32

# Libraries
arduino-cli lib install "M5Cardputer"
arduino-cli lib install "LibSSH-ESP32"
```

Versions validated for this project: core `esp32:esp32 3.3.5`, `M5Cardputer 1.1.1`,
`M5Unified 0.2.11`, `M5GFX 0.2.17`, `LibSSH-ESP32 5.7.0`.

---

## Partition (required: `huge_app`)

The firmware (TLS + SSH) exceeds the default partition (~1.2 MB). You **must** use the
**`huge_app`** scheme (3 MB APP), otherwise compilation fails for lack of space.
The current build uses ~1.49 MB (47%).

In the FQBN: `...m5stack_cardputer:PartitionScheme=huge_app`.
In the Arduino IDE: **Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)**.

---

## Compile

```bash
arduino-cli compile \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --export-binaries .
```

Outputs in `build/esp32.esp32.m5stack_cardputer/`:

| File | Use |
|---|---|
| `HoneypotCardputer.ino.bin` | **App-only** (≈1.49 MB) → M5Launcher |
| `HoneypotCardputer.ino.merged.bin` | **Full image** (4 MB, bootloader + partition table) → esptool at `0x0` |
| `...bootloader.bin` / `...partitions.bin` | Individual components |

> The `HoneypotCardputer.bin` in the project root is the app-only copy ready for the launcher.

---

## Flash

### Option A — M5Launcher (SD card)

1. Copy `HoneypotCardputer.bin` (app-only) to the **SD card**.
2. Insert it into the Cardputer, open **M5Launcher** and pick the `.bin`.

> ⚠️ If the device's current APP partition is smaller than the app (~1.49 MB), the
> launcher may refuse it or hang. In that case flash the **full image** (Option B)
> **once** to rewrite the partition table with `huge_app`; afterwards the launcher works.

### Option B — esptool (full image, over USB)

```bash
esptool.py --chip esp32s3 --port /dev/cu.usbmodemXXXX --baud 921600 \
  write_flash 0x0 \
  build/esp32.esp32.m5stack_cardputer/HoneypotCardputer.ino.merged.bin
```

(On Windows the port is `COMx`; on Linux, `/dev/ttyACM0`/`/dev/ttyUSB0`.)

### Option C — arduino-cli (direct upload)

```bash
arduino-cli upload \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --port /dev/cu.usbmodemXXXX .
```

---

## Entering bootloader mode (if the port doesn't show up)

1. Hold the **G0/BtnA** button (side) and plug in USB (or press reset).
2. Release; the device enters download mode.
3. Run `write_flash`. Press **reset** afterwards to boot.

---

## Automated releases (GitHub Actions)

The repo ships a workflow at `.github/workflows/release.yml` that **builds the firmware
and publishes a GitHub Release** whenever a version tag is pushed.

- **Trigger:** pushing a tag matching `v*` (e.g. `v1.0.0`).
- **Guard:** the release is only created if the tagged commit is contained in the
  repository's **default branch** (master/main) — tags off a side branch are skipped.
- **Toolchain:** pins `esp32:esp32`, `M5Cardputer` and `LibSSH-ESP32` to the validated
  versions and compiles with `PartitionScheme=huge_app`.
- **Artifacts attached:** `HoneypotCardputer-<tag>.bin` (app-only, for M5Launcher/M5Burner)
  and `HoneypotCardputer-<tag>-merged.bin` (full image, for esptool at `0x0`).

Cut a release from the default branch:

```bash
git checkout main           # or master
git pull
git tag v1.0.0
git push origin v1.0.0
```

The workflow then compiles and creates the release with auto-generated notes. It needs
no extra secrets (it uses the built-in `GITHUB_TOKEN` with `contents: write`).

## Post-flash verification

- The device shows the **pixel-art splash** for ~1 s, then **Screen 1 — NETWORK**.
- If an SD card is present, `honeypot.conf` is read (or created on screen confirmation)
  and `mocks.conf` is loaded if present.
- Check the SD status on the Dashboard (`SD: OK (/Honeypot)`).

Common problems in [FAQ_TROUBLESHOOTING.md](FAQ_TROUBLESHOOTING.md).
