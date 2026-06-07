# Changelog

Evolution history of the Honeypot Cardputer. The project was developed in **stages**
(protocol by protocol) to keep the ESP32-S3 stable and within its memory budget.

Loosely follows [Keep a Changelog](https://keepachangelog.com/en/1.0.0/).

---

## [Unreleased]

### Added
- **Mocked responses** via `/Honeypot/mocks.conf`: per-route canned replies for
  HTTP/HTTPS, using a block format that mirrors `captures.txt` (Protocolo/Path/
  Method/Status/Headers/Payload). Loaded at boot and at each listener start; up to
  `MAX_MOCKS = 12`. Matching prioritizes the mock while still capturing credentials.
  Sample in `examples/mocks.conf`.
- **Pixel-art splash screen** (~1 s) at boot — a honey pot drawn from a character
  bitmap, with the `HONEYPOT` / `Credential Listener` title (visual identity).
- **Documentation, in English**: rewritten `README.md` and `docs/*`, new
  `docs/MOCKS.md` and `docs/M5_STORE_PUBLISHING.md`, plus this changelog.
- **CI release workflow** (`.github/workflows/release.yml`): on each `v*` tag whose
  commit is contained in the default branch, it compiles with `huge_app` and publishes
  a GitHub Release with the app-only and merged binaries.
- **M5Burner publishing layout**: added `m5burner.json` (official single-version schema)
  and a `firmware/` folder with the component binaries named `name_0xADDR.bin`
  (`0x0` bootloader, `0x8000` partitions, `0xe000` boot_app0, `0x10000` app), plus a
  cover at `assets/m5burner-cover.png` — ready for the M5Stack-Firmware PR route.

### Changed
- **Standardized SD filenames**: `capturas.txt` → `captures.txt` and
  `mocks.yaml` → `mocks.conf` (paths `/Honeypot/captures.txt` and `/Honeypot/mocks.conf`).
  Updated `PATH_CAPTURES`/`PATH_MOCKS`, all docs, the `examples/` files (now
  `mocks.conf` / `mocks.from-captures.conf`) and `.gitignore`.
- Reorganized the repo to match the M5Burner Route 2 requirements; corrected the
  `m5burner.json` schema in `docs/M5_STORE_PUBLISHING.md` (no `cover`/`category`/`github`
  fields — uses `repository`/`firmware_category`/`framework`).
- `.gitignore` now also excludes `build/`, `dist/`, `.DS_Store` and `/Honeypot/`; the
  previously tracked `build/` output and `.DS_Store` were untracked.

### Changed
- `analyzeHttpRequest()` now consults the mock engine (`findMock`/`buildMockHttpResponse`)
  before falling back to the default `401`/`200` responses.
- Documentation language switched from Portuguese to English; doc files renamed to
  English names.

---

## Stage 7 — AnyPort + automatic logging

### Added
- **AnyPort mode**: detector that listens on a list of common ports
  (`21,22,23,80,443,554,3389,8080`) and logs **every connection attempt** with the
  **requested port**, IP and banner.
- **Automatic full-request logging** (even without a credential) for **HTTP, HTTPS,
  WebSocket and AnyPort** into `/Honeypot/captures.txt`.

### Changed
- WebSocket: with no credential, it logs the handshake/frame and **clears** the on-screen
  capture (avoids showing an empty record).

---

## Stage 6 — Multi-port Telnet + persistence + i18n

### Added
- **Multi-port Telnet**: listens on several simultaneous ports via a CSV list
  (default `23,80,554,22,443`), recording the destination port.
- **Multi-server** infrastructure (`mServers[]`, `parsePorts`,
  `startMultiServers/stopMultiServers`), honoring `MAX_PORTS = 8`.
- **Config persistence** in `/honeypot.conf` (load at boot, save on screen confirmation).
- Captures moved to a dedicated **`/Honeypot/`** folder.
- **Multilingual UI** EN/PT/ES (`TextID`, `TR` table, `T()`), default **EN**, with a
  language field on the network screen.

---

## Stage 5 — SSH

### Added
- **Real SSH** server via `LibSSH-ESP32`, in a dedicated **FreeRTOS task**.
- **ED25519** host key generated at runtime; captures username+password (password auth),
  denying the login to induce more attempts.

### Changed
- Migrated to the **`huge_app`** partition scheme (3 MB APP) to fit TLS + SSH.

---

## Stage 4 — HTTPS

### Added
- **Real TLS** server with **mbedTLS** and an **embedded self-signed certificate**
  (RSA 2048, `CN=192.168.4.1`); send/recv BIO callbacks over the socket.
- Reuses the HTTP analysis (Basic/Digest/form) over the encrypted channel.

### Fixed
- `MBEDTLS_ERR_NET_SEND_FAILED/RECV_FAILED` undeclared → added
  `<mbedtls/net_sockets.h>`.

---

## Stage 3 — WebSocket

### Added
- **`101 Switching Protocols`** handshake with `Sec-WebSocket-Accept` (SHA1+Base64 via
  mbedTLS).
- Captures `Authorization`/`Cookie` from the handshake and the **first message**
  (JSON/form) with frame unmasking.

---

## Stage 2 — HTTP

### Added
- HTTP listener with a `401` challenge (Basic/Digest, realm `Admin`) and a **login page**.
- Capture via **Basic/Digest** and **POST form** (url-decode + common field names).
- **Full-request logging** to SD, even without a credential.
- Reusable helpers: `extractHeader`, `urlDecode`, `extractFormField`, `newCapture`,
  `fillCredsFromAuthLine`.

---

## Stage 1 — Base + RTSP

### Added
- Base structure: **3 screens** (Network/Protocol/Dashboard), state machine, keyboard
  handling, UI and SD logging.
- **Configurable SoftAP** (SSID/password/gateway) with **DHCP range suggestion**.
- **RTSP listener** (port 554): `401` Digest/Basic challenge (realm `IPCamera`),
  Basic decoding and Digest capture.
- Manual saving to `/captures.txt` (structured plain text).
- Friendly handling of a **missing SD card**.

### Fixed
- `protocols` symbol clash with lwIP → renamed to `protocolList`.

---

## Notes

- **Timestamp**: captures use *uptime* (ms since boot), since the Cardputer has no RTC.
- **Binaries**: `HoneypotCardputer.bin` (app-only for M5Launcher) and
  `...merged.bin` (full image for esptool) are regenerated each stage.
