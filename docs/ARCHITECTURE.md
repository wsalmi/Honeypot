# Firmware Architecture

The whole firmware lives in a **single file** (`HoneypotCardputer.ino`, ~2000 lines),
organized into commented blocks (`// [TAG] ...`). Even as one file, it is **modular by
responsibility**.

---

## Module map (in file order)

| Block | Responsibility |
|---|---|
| **Globals / enums / structs** | `AppScreen`, `ProtocolId`, `ProtocolInfo`, `Capture`, `Mock`, configs, buffers, TLS certs, multi-port arrays |
| `[UTILS]` | `logLine()`, `updateDhcpRange()`, base64 enc/dec, SHA1/`wsAcceptKey`, header/quoted/CSeq parsing, url-decode, form extraction |
| `[SD]` | `initSD()`, `saveCaptureToSD()` |
| `[CONFIG]` | `loadConfig()`, `saveConfig()`, `applyConfigPair()`, `langFromName()` |
| `[MOCKS]` | `loadMocks()` — parses `/Honeypot/mocks.yaml` |
| `[RTSP]` | `handleRtspListener()` |
| `[MULTI-PORT]` | `parsePorts()`, `startMultiServers()`, `stopMultiServers()` |
| `[CAPTURE HELPERS]` | `newCapture()`, `fillCredsFromAuthLine()` (reused across protocols) |
| `[HTTP]` | `handleHttpListener()`, `buildHttp401/Ok()`, `analyzeHttpRequest()`, mock helpers (`parseRequestLine`, `findMock`, `buildMockHttpResponse`) |
| `[WEBSOCKET]` | `handleWsListener()`, `wsReadFrame()`, `credsFromPayload()` |
| `[TELNET]` | `handleTelnetListener()` (multi-port) |
| `[ANYPORT]` | `handleAnyListener()` (detector) |
| `[HTTPS]` | `initTLS()/freeTLS()`, BIO callbacks, `handleHttpsListener()` |
| `[SSH]` | `sshServerTask()`, `sshCaptureSession()`, `startSshTask()/stopSshTask()`, `handleSshListener()` |
| `[UI]` | `drawSplash()`, `drawUI()` + `drawNetworkScreen/ProtocolScreen/DashboardScreen()` |
| `[SOFTAP]` | brings up the AP with the configured IP/gateway |
| `[KEYBOARD]` | `handleKeyboard()`, `appendChars()` |
| `[I18N]` | `Lang`/`TextID`, `TR` table, `T()`, `langName()` |
| `[CORE]` | `setup()` and `loop()` |

---

## State machine (screens)

```
        ENTER                 ENTER
NETWORK ───────▶ PROTOCOL ───────────▶ DASHBOARD
   ▲                 ▲   (AP up +          │
   │   `(backtick)   │    listener start)  │  `(backtick)
   └─────────────────┴─────────────────────┘
                                (stop listener + drop AP)
```

`AppScreen { SCREEN_NETWORK, SCREEN_PROTOCOL, SCREEN_DASHBOARD }` drives what `drawUI()`
renders and how `handleKeyboard()` interprets keys.

---

## Boot sequence

```c
void setup() {
  M5Cardputer.begin(cfg);
  drawSplash();        // ~1s pixel-art splash (visual identity)
  initSD();
  loadConfig();        // SSID/pass/gateway/protocol/port/language
  loadMocks();         // /Honeypot/mocks.yaml
  updateDhcpRange();
}
```

---

## Main loop

```c
void loop() {
  M5Cardputer.update();      // refresh keyboard/screen
  handleKeyboard();          // navigation + editing + actions
  if (screen == DASHBOARD)
    handleActiveListener();  // dispatch to the active protocol
  drawUI();                  // redraw (only when something changed)
}
```

`handleActiveListener()` calls the matching `handle*Listener()` for the selected
protocol. **Cooperative polling**: listeners are non-blocking whenever possible to keep
the UI responsive — except where the library forces otherwise (see below).

---

## Capture model

`struct Capture` is the single record used by **all** protocols:

```c
struct Capture {
  String protocol;    // RTSP, HTTP, ...
  String port;        // destination port (multi-port)
  String clientIP;
  String scheme;      // Basic / Digest / Form / WebSocket / Request (sem credencial)
  String rawAuth;     // raw data
  String decoded;     // user:password (Basic)
  String username;
  String password;
  String rawRequest;  // full request/handshake/dialog
  uint32_t uptime;    // millis()
};
```

`lastCapture` holds the capture **shown** on screen (saved with `S`). Automatic saves
(HTTP/HTTPS/WS without credentials, AnyPort) use a local `Capture` that goes straight to
`saveCaptureToSD()` — without disturbing the display.

---

## Mock model

```c
struct Mock {
  String protocol;   // HTTP / HTTPS
  String path;       // /echo or *
  String method;     // optional
  String status;     // e.g. "200 OK"
  String headers;    // header lines separated by '\n'
  String payload;    // response body
};
Mock mocks[MAX_MOCKS]; int mockCount;
```

`loadMocks()` parses `mocks.yaml` into this array (at boot and at each listener start).
`findMock()` is consulted inside `analyzeHttpRequest()`; a hit overrides the default
response while credential capture/logging still happens. See [MOCKS.md](MOCKS.md).

---

## Concurrency (FreeRTOS)

Almost everything runs on the **Arduino task** (`loopTask`). The exception is **SSH**:

- `LibSSH-ESP32` has a blocking API → runs in a **dedicated task** `sshServerTask`
  (16 KB stack, low priority, pinned to **core 0**).
- The task writes the capture into global buffers and sets `volatile sshHasCapture`.
- `handleSshListener()` (UI thread) consumes the flag and copies into `lastCapture`,
  ensuring `String` objects are only manipulated by one thread.

**HTTPS** uses a **blocking** mbedTLS handshake inside the loop (with a socket timeout) —
acceptable for a low-traffic honeypot.

---

## Network and limits

- **SoftAP** via `WiFi.softAPConfig()` + `softAP()`; the ESP32 DHCP hands out IPs.
- **Single listener** (`listenerServer`/`listenerClient`) for RTSP/HTTP/WS/HTTPS.
- **Multi-port** (`mServers[MAX_PORTS]`) for Telnet/AnyPort.
- `MAX_PORTS = 8` because of `CONFIG_LWIP_MAX_SOCKETS = 16` (room must remain for
  accepted connections, AP and DHCP).

---

## Internationalization (I18N)

- `enum TextID` indexes every UI string.
- `TR[TextID][Lang]` is the translation table (`EN/PT/ES`).
- `T(id)` returns the string in the current language (`uiLang`).
- The I18N block sits **after** `struct Capture` (required so the Arduino auto-prototype
  generation doesn't break — see [FAQ_TROUBLESHOOTING.md](FAQ_TROUBLESHOOTING.md)).

---

## Footprint (reference)

- **Partition:** `huge_app` (3 MB APP).
- **App binary:** ~1.49 MB (47% of the partition; grows with TLS + LibSSH).
- **Global RAM:** ~18% (≈61 KB), leaving ~266 KB for local variables.
- **Device flash:** 8 MB.
