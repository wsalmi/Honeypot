# Protocols — Listener Behavior

Each mode emulates a service that requires authentication and captures whatever the
client sends. Only **one protocol runs at a time** (except Telnet/AnyPort, which open
several ports of the same mode). The dispatcher is `handleActiveListener()`.

Default ports:

| Mode | Default port | Internal `enum` |
|---|:---:|---|
| RTSP | 554 | `PROTO_RTSP` |
| HTTP | 80 | `PROTO_HTTP` |
| WebSocket | 81 | `PROTO_WS` |
| HTTPS | 443 | `PROTO_HTTPS` |
| SSH | 22 | `PROTO_SSH` |
| Telnet | 23 (list) | `PROTO_TELNET` |
| AnyPort | list | `PROTO_ANY` |

---

## RTSP (port 554)

Emulates an IP camera. Flow:

1. Client sends `OPTIONS`/`DESCRIBE` without authentication.
2. The firmware replies `RTSP/1.0 401 Unauthorized` with a challenge:
   - `WWW-Authenticate: Digest realm="IPCamera", nonce="..."`
   - `WWW-Authenticate: Basic realm="IPCamera"`
3. The client retries with `Authorization:`.
4. Capture:
   - **Basic** → decodes base64 to `user:password` in **clear text**.
   - **Digest** → extracts `username` and the `response` (**hash**, not reversible).

The request `CSeq` is preserved in responses. Saving: manual (`S`).

---

## HTTP (port 80)

Captures credentials through **two vectors** and **always logs the request**:

1. **Basic/Digest** — replies `401` with `WWW-Authenticate: Basic realm="Admin"`,
   forcing the client to resend the `Authorization:` header.
2. **Form** — the 401 response includes an **HTML login page**. On `POST`
   (`application/x-www-form-urlencoded`), the body is read honoring `Content-Length`,
   url-decoded, and fields are extracted by testing common names
   (`username/user/login/email/...` and `password/pass/senha/...`).

**Logging:** with a credential → shown on screen (save with `S`). **Without a credential
→ auto-saves** the full request to SD (`Scheme: Request (sem credencial)`).

**Mocked responses:** if a route matches `mocks.conf`, the mock reply takes priority
over the default `401`/`200` (credentials are still captured/logged). See
[MOCKS.md](MOCKS.md).

---

## WebSocket (port 81)

1. Reads the HTTP `Upgrade` handshake.
2. Captures credentials/tokens already present (`Authorization`, `Cookie`).
3. Computes `Sec-WebSocket-Accept` (`SHA1` + Base64 via mbedTLS) and replies
   `101 Switching Protocols`.
4. Reads the **first message** (unmasked frame) and tries to extract a login from a
   **JSON** (`{"user":...,"pass":...}`) or **form** payload.

**Logging:** with credential/token → screen (save with `S`). Without a credential →
**auto-saves** the handshake + frame to SD.

---

## HTTPS (port 443)

**Real TLS** server via mbedTLS:

1. Accepts the connection and performs the **TLS handshake** with an **embedded
   self-signed certificate** (RSA 2048, `CN=192.168.4.1`).
2. Reads the **decrypted** request (headers + body).
3. Reuses the **same analysis as HTTP** (Basic/Digest/form) and the same `mocks.conf`
   engine (use `Protocolo: HTTPS` in the mock).

**Logging:** identical to HTTP (auto-saves when there is no credential).

> The TLS handshake is blocking (5 s socket timeout). As a low-traffic honeypot this is
> acceptable; the UI loop briefly pauses during the handshake.

---

## SSH (port 22)

**Real** SSH server via **LibSSH-ESP32**, run in a **dedicated FreeRTOS task** (16 KB
stack, core 0), since the libssh API is blocking.

1. Generates an **ED25519 host key** at runtime (`ssh_pki_generate`).
2. Performs key exchange and accepts **password** authentication.
3. Captures `username + password` and **denies** the login (`reply_default`), inducing
   further attempts (up to 3 per session).
4. The capture is handed to the UI thread via a flag + buffers (`sshHasCapture`), so
   `lastCapture` is only touched on the main thread (avoids `String` races).

**Logging:** manual (`S`). Starting SSH takes ~1–2 s (key generation).

---

## Telnet (port 23 / multi-port)

Emulates a classic `login:/Password:` prompt (banner `Ubuntu 22.04 LTS`) across
**multiple simultaneous ports**.

1. `startMultiServers()` opens one `WiFiServer` per port in the list (e.g. `23,80,554,22,443`).
2. On connect to any port, it records **the destination port** (`activePort`), sends the
   banner and the prompt.
3. Reads plain-text lines, **ignoring IAC negotiation** (`0xFF` + 2 bytes) and handling
   backspace/CR.
4. Captures `username + password` and replies `Login incorrect`.

**Logging:** manual (`S`). The captured port appears on screen (`P:<port>`) and in SD.

---

## AnyPort (multi-port detector)

A **scan/connection detection** mode. Listens on a set of ports and records **every
connection attempt**, indicating the **requested port**.

1. `startMultiServers()` opens one `WiFiServer` per port (default
   `21,22,23,80,443,554,3389,8080`).
2. For each connection: it performs a **banner grab** (reads the first bytes for ~400 ms),
   records `port + IP + data`, tries to extract credentials (Authorization/JSON/form) and
   **closes immediately** (frees the socket).
3. **Auto-saves each attempt** to SD and shows it on screen.

> **Port limit:** `MAX_PORTS = 8` (the ESP32 lwIP has `CONFIG_LWIP_MAX_SOCKETS=16`;
> this leaves room for accepted connections + AP/DHCP). Ports beyond the limit in the
> list are ignored during parsing.

---

## General notes

- **Mode conflicts:** Telnet/AnyPort can use port 22 or 443, but in that case they do
  **not** run real SSH/TLS — only the Telnet prompt / banner grab. Real SSH and HTTPS
  only occur when those protocols are selected.
- All saving goes to `/Honeypot/captures.txt` (format in
  [CONFIGURATION.md](CONFIGURATION.md)).
