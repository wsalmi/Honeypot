# Honeypot Cardputer — Multi-Protocol Credential Listener

Portable C++ (Arduino) firmware for the **M5Stack Cardputer (ESP32-S3)** that brings
up a Wi-Fi SoftAP and stands up protocol *listeners* that require authentication.
Every authentication attempt (username, password, hashes, tokens) is **extracted,
shown on the LCD, and stored as plain text on the MicroSD card**.

> ⚠️ **Ethical / legal notice:** this is a **research and defense** tool (honeypot).
> Use it **only** on your own networks/equipment or with explicit authorization.
> Capturing third-party credentials without consent is illegal. See
> [docs/SECURITY_AND_LEGAL.md](docs/SECURITY_AND_LEGAL.md).

---

## Table of contents

- [Overview](#overview)
- [Features](#features)
- [Supported protocols](#supported-protocols)
- [Mocked responses](#mocked-responses)
- [Hardware and libraries](#hardware-and-libraries)
- [Quick start](#quick-start)
- [Project layout](#project-layout)
- [Full documentation](#full-documentation)
- [License and use](#license-and-use)

---

## Overview

The device works in two **network modes**: it can host its own **SoftAP** (Wi-Fi access
point) with configurable SSID/password/gateway, or join an **existing Wi-Fi (STA mode)**
with either a **DHCP** or a **static IP**. The operator picks a **protocol** and a **port**
(or list of ports) and the firmware starts a *listener* that forces authentication. When an
attempt arrives, credentials are parsed, highlighted on the LCD, and can be saved (manually
or automatically, depending on the mode) to `/Honeypot/captures.txt` on the MicroSD card.

A 1-second pixel-art **splash screen** is shown at boot, followed by a three-screen flow:

1. **Network (AP/STA)** — network mode, SSID/password, and (STA) DHCP or static IP, plus language.
2. **Protocol** — protocol selection + port(s).
3. **Dashboard** — network status, connected clients/device IP, log, and highlighted capture.

---

## Features

- 🔌 **Two network modes**: host a **SoftAP** (SSID/password/gateway, with automatic DHCP
  range suggestion) or **join an existing Wi-Fi (STA)** with **DHCP or static IP**.
- 🎯 **7 listener modes**: RTSP, HTTP, WebSocket, HTTPS, SSH, Telnet and **AnyPort**.
- 🧲 **Multi-port Telnet** — listens on several ports at once (e.g. `80,554,22,443`).
- 🛰️ **AnyPort** — detector that listens on a set of ports and logs **every connection
  attempt with the requested port** (+ client IP and banner).
- 🪄 **Mocked responses** — craft realistic replies per route via `/Honeypot/mocks.conf`
  (same format as `captures.txt`, so you can replicate captured traffic). See
  [Mocked responses](#mocked-responses).
- 💾 **Plain-text logging** to MicroSD (`/Honeypot/captures.txt`), including the
  **full request** (headers + body / handshake / dialog).
- ⚙️ **Config persistence** in `/honeypot.conf` (loaded at boot, saves what you type).
- 🌐 **Multilingual UI**: **EN (default)**, **PT** and **ES** — chosen in the `.conf` or on the device.
- 🔐 **Real TLS** for HTTPS (mbedTLS + embedded self-signed certificate) and **real SSH**
  (LibSSH-ESP32, ED25519 host key).
- 🎨 **Pixel-art splash screen** as visual identity.
- 🖥️ Native Cardputer display and keyboard handling.

---

## Supported protocols

| Mode | Default port | What it captures |
|------|:---:|---|
| **RTSP** | 554 | `401` Basic/Digest challenge; decodes Basic to clear text |
| **HTTP** | 80 | Basic/Digest + `POST` form login; logs the whole request |
| **WebSocket** | 81 | Handshake (Authorization/Cookie) + first message (JSON/form) |
| **HTTPS** | 443 | Real TLS; same analysis as HTTP over the encrypted channel |
| **SSH** | 22 | Password auth via LibSSH; captures username + password |
| **Telnet** | 23 / list | `login:/Password:` prompt across **multiple ports** |
| **AnyPort** | list | **Any** connection; logs the **requested port** + banner |

Per-protocol details in [docs/PROTOCOLS.md](docs/PROTOCOLS.md).

---

## Mocked responses

You can make the honeypot reply like a real service on specific routes by dropping a
`mocks.conf` file in `/Honeypot/` on the SD card. The block format mirrors
`captures.txt`, so you can copy a captured request and turn it into a canned response:

```yaml
============================================================
Protocolo   : HTTP
Path        : /echo
Status      : 200 OK
------------------ HEADERS ---------------------------------
Content-Type: application/json
------------------ PAYLOAD ---------------------------------
{"message":"echo","ok":true}
------------------------------------------------------------
============================================================
```

A ready-to-use sample lives in [`examples/mocks.conf`](examples/mocks.conf). Full
reference in [docs/MOCKS.md](docs/MOCKS.md).

---

## Hardware and libraries

- **Board:** M5Stack Cardputer (ESP32-S3, 8 MB flash)
- **Core:** `esp32:esp32` 3.3.5 (Arduino-ESP32)
- **Libraries:** `M5Cardputer` 1.1.1 (+ `M5Unified` 0.2.11, `M5GFX` 0.2.17),
  `LibSSH-ESP32` 5.7.0, plus the bundled `WiFi`, `FS`, `SD`, `SPI`, `mbedTLS`.
- **Partition:** `huge_app` (3 MB APP / 8 MB flash).

MicroSD reader (SPI): `SCK=40`, `MISO=39`, `MOSI=14`, `CS=12`.

---

## Quick start

### 1) Install dependencies (once)

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "M5Cardputer"     # pulls M5Unified and M5GFX
arduino-cli lib install "LibSSH-ESP32"
```

### 2) Build

```bash
arduino-cli compile \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --export-binaries .
```

### 3) Flash

- **Via M5Launcher (SD):** copy `HoneypotCardputer.bin` to the card and pick it in the launcher.
- **Via USB (esptool / single image):**

```bash
esptool.py --chip esp32s3 --port /dev/cu.usbmodem* write_flash 0x0 \
  build/esp32.esp32.m5stack_cardputer/HoneypotCardputer.ino.merged.bin
```

- **Via arduino-cli (direct upload):**

```bash
arduino-cli upload --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --port /dev/cu.usbmodemXXXX .
```

Step-by-step in [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md).

---

## Project layout

```
HoneypotCardputer/
├── HoneypotCardputer.ino     # Firmware (single, modular, commented file)
├── HoneypotCardputer.bin     # App binary (for the M5Launcher)
├── m5burner.json             # M5Burner metadata (publishing, Route 2)
├── README.md                 # This file
├── CHANGELOG.md              # Version / stage history
├── .github/workflows/
│   └── release.yml           # CI: builds + publishes a release on each version tag
├── firmware/                 # Component binaries for M5Burner (name_0xADDR.bin)
│   ├── HoneypotCardputer_0x0.bin       # bootloader      @ 0x0
│   ├── HoneypotCardputer_0x8000.bin    # partition table @ 0x8000
│   ├── boot_app0_0xe000.bin            # boot_app0       @ 0xe000
│   └── HoneypotCardputer_0x10000.bin   # application     @ 0x10000
├── assets/
│   └── m5burner-cover.png    # Cover image for the M5Burner listing
├── examples/
│   ├── mocks.conf            # Sample mock file (copy to /Honeypot/ on the SD)
│   └── mocks.from-captures.conf  # Mocks derived from real captured traffic
└── docs/
    ├── USAGE.md                  # Screens, navigation and keyboard
    ├── PROTOCOLS.md              # Behavior of each listener
    ├── MOCKS.md                  # Mocked responses (mocks.conf) reference
    ├── CONFIGURATION.md          # honeypot.conf, SD layout, capture format
    ├── ARCHITECTURE.md           # Modules, data flow and memory
    ├── BUILD_AND_FLASH.md        # Toolchain, partition, launcher, esptool
    ├── M5_STORE_PUBLISHING.md    # Publishing to the M5Stack store
    ├── SECURITY_AND_LEGAL.md     # Ethical / legal use
    └── FAQ_TROUBLESHOOTING.md    # Common problems
```

> `build/` and `dist/` (arduino-cli output) and `captures.txt` (captured data) are
> git-ignored. The `firmware/` binaries are regenerated from the build — see
> [docs/M5_STORE_PUBLISHING.md](docs/M5_STORE_PUBLISHING.md#regenerating-the-firmware-binaries).

On the MicroSD card (at runtime):

```
/honeypot.conf                # Configuration (text, key=value)
/Honeypot/captures.txt        # Plain-text captures
/Honeypot/mocks.conf          # Optional mocked responses
```

---

## Full documentation

| Document | Contents |
|---|---|
| [docs/USAGE.md](docs/USAGE.md) | Screens, keyboard shortcuts and operating flow |
| [docs/PROTOCOLS.md](docs/PROTOCOLS.md) | How each protocol captures credentials |
| [docs/MOCKS.md](docs/MOCKS.md) | `mocks.conf` format and matching rules |
| [docs/CONFIGURATION.md](docs/CONFIGURATION.md) | `honeypot.conf`, SD layout, `captures.txt` format |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Code structure, state machine, memory |
| [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md) | Toolchain, build and flashing |
| [docs/M5_STORE_PUBLISHING.md](docs/M5_STORE_PUBLISHING.md) | Publishing to the M5Stack store |
| [docs/SECURITY_AND_LEGAL.md](docs/SECURITY_AND_LEGAL.md) | Ethical and legal limits |
| [docs/FAQ_TROUBLESHOOTING.md](docs/FAQ_TROUBLESHOOTING.md) | Common issues |
| [CHANGELOG.md](CHANGELOG.md) | Project evolution |

---

## License and use

Educational / research project. Use is the operator's sole responsibility. Read
[docs/SECURITY_AND_LEGAL.md](docs/SECURITY_AND_LEGAL.md) before operating.
