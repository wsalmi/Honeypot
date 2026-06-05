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
| **Cover** | A clear PNG (see [Cover image](#cover-image)) |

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
MicroSD card (/Honeypot/capturas.txt). Optional mocked responses via mocks.yaml.
UI in EN/PT/ES.

REQUIRES a MicroSD card (FAT32) for logging/config (optional but recommended).

WARNING: research/defense tool. Use only on your own networks/devices or with
explicit authorization. Capturing third-party credentials without consent is illegal.
```

---

## Route 2 — Official repository (PR)

To be listed for all M5Burner users, follow the rules in
[`m5stack/M5Stack-Firmware`](https://github.com/m5stack/M5Stack-Firmware):

1. Create a firmware directory containing:
   - `m5burner.json` (**required**) — metadata: name, version, description, categories,
     device type, default baud rate, etc.
   - `firmware/` (**required**) — the component `.bin` files named
     **`filename_0xADDR.bin`** (e.g. `HoneypotCardputer_0x10000.bin`).
   - `README.md`.
2. Fork the repo and add your firmware repository entry to `firmware-repo.list`.
3. Open a pull request. M5Stack reviews and adds it to M5Burner.
4. Updates: once listed, M5Burner picks up new firmware automatically — you only PR the
   first time.

Minimal `m5burner.json` shape (confirm exact fields against the upstream README before
submitting):

```json
{
  "name": "Honeypot Cardputer",
  "version": "1.0.0",
  "description": "Multi-protocol portable honeypot / credential listener.",
  "author": "<your name>",
  "github": "https://github.com/<you>/HoneypotCardputer",
  "category": ["Tools", "Network"],
  "device": ["Cardputer"],
  "cover": "cover.png"
}
```

---

## Cover image

M5Stack does not document strict dimensions, but the cover is the main graphic users
see while browsing. Recommendations:

- **Format:** PNG (or JPG).
- **Aspect:** square or 4:3, e.g. **512×512** or **640×480**.
- Make it clear and on-brand: reuse the **pixel-art honey pot** splash, the `HONEYPOT`
  title and a Cardputer mockup.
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
- [ ] (Optional) Ship a sample `examples/mocks.yaml` and document the `/Honeypot/` layout.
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
