# Publishing to the M5Stack Store (M5Burner)

For the M5Stack ecosystem, the "store" where users discover and install custom firmware
is the **M5Burner community firmware** list. There are two distribution routes:

1. **M5Burner → USER CUSTOM → Publish** (self-service, fastest). Your firmware appears in
   your account and can be shared publicly or via a **Share Code**.
2. **Official inclusion** in the [`m5stack/M5Stack-Firmware`](https://github.com/m5stack/M5Stack-Firmware)
   repository (a PR that gets your firmware reviewed and listed for everyone in M5Burner).

> You need a free **M5Stack community account** and the **M5Burner** desktop app.

---

## Prepare the firmware binary

M5Burner flashes the **full flash image** starting at offset `0x0`. Use the merged
binary produced by the build:

```
build/esp32.esp32.m5stack_cardputer/HoneypotCardputer.ino.merged.bin   →  flash at 0x0
```

If you prefer component files (official-repo route), the Arduino/ESP32-S3 layout is:

| Component | Offset | Suggested name (`name_0xADDR.bin`) |
|---|---|---|
| Bootloader | `0x0` | `HoneypotCardputer_0x0.bin` |
| Partition table | `0x8000` | `HoneypotCardputer_0x8000.bin` |
| boot_app0 | `0xe000` | `boot_app0_0xe000.bin` |
| Application | `0x10000` | `HoneypotCardputer_0x10000.bin` |

> Easiest path: publish the single `merged.bin` at `0x0` via M5Burner's USER CUSTOM
> publish form. Reserve the component-file split for the GitHub PR route.

---

## Route 1 — Publish via M5Burner (recommended)

1. Open **M5Burner**, click **login** (top-right) and sign in with your M5Stack account.
2. Bottom-left, click **USER CUSTOM** → **Publish**.
3. Fill in the form:

| Field | Value for this project |
|---|---|
| **Name** | `Honeypot Cardputer` |
| **Version** | e.g. `1.0.0` (bump per release; see [CHANGELOG.md](../CHANGELOG.md)) |
| **Description** | Short summary + features + ethical notice (template below) |
| **Device Type** | `Cardputer` |
| **Github** | Your repository URL |
| **FirmWare** | `HoneypotCardputer.ino.merged.bin` (or M5Burner **Export** output), address `0x0` |
| **Cover** | `assets/m5burner-cover.png` (see [Cover image](#cover-image)) |

4. Click **Upload** and wait for completion.
5. Use the row actions:
   - **Detail** — edit the info again.
   - **Publish** — toggle public visibility.
   - **Share** — get a **Share Code** to hand to others (they use *Share Burn*).
   - **Remove** — delete it from Burner.

### Description template

```
Multi-protocol portable honeypot / credential listener for the M5Stack Cardputer.

Brings up a configurable Wi-Fi SoftAP and stands up authentication listeners for
RTSP, HTTP, WebSocket, HTTPS, SSH, Telnet (multi-port) and AnyPort. Captured
credentials and full requests are shown on screen and saved as plain text to the
MicroSD card (/Honeypot/captures.txt). Optional mocked responses via mocks.conf.
UI in EN/PT/ES.

REQUIRES a MicroSD card (FAT32) for logging/config (optional but recommended).

WARNING: research/defense tool. Use only on your own networks/devices or with
explicit authorization. Capturing third-party credentials without consent is illegal.
```

---

## Route 2 — Official repository (PR)

To be listed for all M5Burner users, follow the rules in
[`m5stack/M5Stack-Firmware`](https://github.com/m5stack/M5Stack-Firmware). **This repo is
already organized for it** — the required files are at the project root:

```
HoneypotCardputer/
├── m5burner.json            # metadata (required)
├── README.md                # required
└── firmware/                # component binaries (required)
    ├── HoneypotCardputer_0x0.bin        # bootloader      @ 0x0
    ├── HoneypotCardputer_0x8000.bin     # partition table @ 0x8000
    ├── boot_app0_0xe000.bin             # boot_app0       @ 0xe000
    └── HoneypotCardputer_0x10000.bin    # application     @ 0x10000
```

File names follow the upstream rule **`filename = name + "_" + flash address`**, so
M5Burner knows where to flash each one.

Steps:

1. Keep `m5burner.json` + `README.md` + `firmware/` at the repo root (already done).
2. Regenerate the `firmware/` binaries after any code change (see
   [Regenerating the firmware binaries](#regenerating-the-firmware-binaries)).
3. Fork [`m5stack/M5Stack-Firmware`](https://github.com/m5stack/M5Stack-Firmware) and add
   this repository to `firmware-repo.list`.
4. Open a pull request. M5Stack reviews and adds it to M5Burner.
5. Updates: once listed, M5Burner fetches new firmware automatically — you only PR the
   first time.

The project's [`m5burner.json`](../m5burner.json) follows the official single-version
schema:

```json
{
  "name": "Honeypot Cardputer",
  "description": "Multi-protocol portable honeypot / credential listener ...",
  "keywords": "ESP32, ESP32-S3, Cardputer, Honeypot, Security, Credential, Listener",
  "author": "SalmiDad",
  "repository": "https://github.com/wsalmi/Honeypot",
  "firmware_category": {
    "path": "firmware",
    "device": ["Cardputer"],
    "default_baud": 1500000
  },
  "version": "1.0.0",
  "framework": "Arduino"
}
```

> Note: the official schema fields are `name`, `description`, `keywords`, `author`,
> `repository`, `firmware_category` (`path`/`device`/`default_baud`), `version` and
> `framework`. There is **no** `cover` field here — the cover image is used in Route 1's
> publish form.

### Regenerating the firmware binaries

After editing the sketch, rebuild and refresh `firmware/` from the build output. Use
`--export-binaries` (its `build/<fqbn>/` folder contains **all** components, including
`boot_app0.bin`):

```bash
arduino-cli compile --fqbn "$FQBN" --export-binaries .
B=build/esp32.esp32.m5stack_cardputer
cp "$B/HoneypotCardputer.ino.bootloader.bin" firmware/HoneypotCardputer_0x0.bin
cp "$B/HoneypotCardputer.ino.partitions.bin" firmware/HoneypotCardputer_0x8000.bin
cp "$B/boot_app0.bin"                         firmware/boot_app0_0xe000.bin
cp "$B/HoneypotCardputer.ino.bin"             firmware/HoneypotCardputer_0x10000.bin
```

(where `FQBN=esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app`). Confirm the
offsets in `$B/flash_args` if the toolchain changes. `boot_app0.bin` is a static core
file and rarely changes between builds.

---

## Cover image

A ready-to-use cover is included at **[`assets/m5burner-cover.png`](../assets/m5burner-cover.png)**
— it reuses the boot splash artwork (pixel-art honey pot + bee, `HONEYPOT` /
`Credential Listener` titles on a black background).

![M5Burner cover](../assets/m5burner-cover.png)

M5Stack does not document strict dimensions, but the cover is the main graphic users
see while browsing. Recommendations:

- **Format:** PNG (or JPG).
- **Aspect:** square or 4:3 also works; the bundled cover is 3:2 (1536×1024).
- On-brand: it matches the **pixel-art honey pot** splash and the `HONEYPOT` title.
- Keep text large and legible at thumbnail size.
- Avoid screenshots that contain real captured credentials.

---

## Release checklist

- [ ] Build with `PartitionScheme=huge_app` and verify it boots (splash → Network screen).
- [ ] Smoke-test at least HTTP capture + SD logging on real hardware.
- [ ] Bump the **version** and update [CHANGELOG.md](../CHANGELOG.md).
- [ ] Confirm the **GitHub** link is public and the README renders.
- [ ] Prepare the **cover image** (no sensitive data).
- [ ] Include the **ethical/legal notice** in the description (see
      [SECURITY_AND_LEGAL.md](SECURITY_AND_LEGAL.md)).
- [ ] Note the **MicroSD (FAT32)** requirement for logging/config.
- [ ] (Optional) Ship a sample `examples/mocks.conf` and document the `/Honeypot/` layout.
- [ ] Upload via M5Burner (Route 1) or open the PR (Route 2).

---

## Notes and caveats

- M5Burner publishing details can change; always cross-check the official guide:
  <https://docs.m5stack.com/en/uiflow/m5burner/publish>.
- Because this firmware captures credentials, consider clearly labeling it as a security
  research tool and gating risky defaults (e.g. require an explicit start) to comply with
  community/store policies.
- This is community firmware distribution — there is no paid "app store" billing; the
  store is a discovery/installation channel.
