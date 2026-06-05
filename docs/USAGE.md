# Usage — Screens, Navigation and Keyboard

The firmware is driven by a **3-screen state machine**. A 1-second pixel-art splash is
shown at boot, then the Network screen appears. All interaction uses the Cardputer
keyboard.

---

## Keyboard conventions

| Key | General function |
|---|---|
| `TAB` | Cycle the field/focus being edited |
| `ENTER` | Confirm / advance screen / start the listener |
| `DEL` | Delete the last character of the field |
| `SPACE` | Cycle options (protocol, language) |
| `` ` `` (backtick) | Go back to the previous screen / stop the listener |
| `S` | Save the current capture to SD (on the Dashboard) |
| letters/numbers | Type into the selected field |

> The keyboard is event-debounced (one action per keypress).

---

## Boot splash

On power-up the device shows a ~1 s pixel-art **honey pot** with the title
`HONEYPOT` / `Credential Listener`, then loads the config/mocks and opens the Network
screen.

---

## Screen 1 — Network (SoftAP)

Access point and UI language configuration.

```
1/3 NETWORK (AP)
SSID:  Cardputer_AP
Pass:  12345678
GW:    192.168.4.1
Lang:  EN
DHCP:  192.168.4.2 ~ 192.168.4.50
(DHCP auto from Gateway)
TAB:field DEL:del ENTER:next
```

Fields (move with `TAB`):

| Field | Default | Notes |
|---|---|---|
| **SSID** | `Cardputer_AP` | Wi-Fi network name |
| **Password** | `12345678` | Min. 8 chars (otherwise the AP is open) |
| **Gateway** | `192.168.4.1` | AP IP; accepts digits and `.` |
| **Language** | `EN` | `SPACE` cycles **EN → PT → ES** |

- The **DHCP range** is suggested automatically from the gateway
  (e.g. `192.168.10.1` → `192.168.10.2 ~ 192.168.10.50`). It is informational; the
  ESP32 DHCP server hands out IPs starting from the AP IP.
- `ENTER` **saves the settings** to `/honeypot.conf` (if an SD card is present) and advances.

---

## Screen 2 — Protocol

Listener mode and port(s) selection.

```
2/3 PROTOCOL
[*] RTSP
[*] HTTP
[*] WebSocket
[*] HTTPS
[*] SSH
[*] Telnet
[*] AnyPort (any port)
Port: 554
TAB:focus SPACE:next ENTER:start `:back
```

Controls:

| Action | Key |
|---|---|
| Toggle focus **list ↔ port(s)** | `TAB` |
| Cycle protocols (list focused) | `SPACE` |
| Edit port(s) (port focused) | digits (and `,` for Telnet/AnyPort) |
| Delete | `DEL` |
| Start listener | `ENTER` |
| Back to the network screen | `` ` `` |

- Switching protocol auto-sets the default port.
- **Telnet** and **AnyPort** accept a **comma-separated port list** (the field shows as
  `Ports:`). Defaults:
  - Telnet: `23,80,554,22,443`
  - AnyPort: `21,22,23,80,443,554,3389,8080`
- `ENTER` saves the config (protocol/port), brings up the SoftAP, (re)loads
  `mocks.yaml`, starts the listener and opens the Dashboard.

---

## Screen 3 — Dashboard

Real-time operation.

```
3/3 LISTENER ACTIVE
AP:Cardputer_AP 192.168.4.1
RTSP:554  Clients:1
SD: OK (/Honeypot)
<log area OR highlighted capture>
S:save  `:stop/back
```

- **Line 1/2:** SSID + AP IP, protocol:port(s) and number of connected clients.
- **SD status:** green `SD: OK (/Honeypot)` or red `SD: MISSING - insert card!`.
- **Center area:**
  - No capture → scrolling **log** (connections, 401 responses, mock hits, events).
  - With capture → red block highlighting **Scheme, IP, Port, Username and Password**.
- **`S` (or `ENTER`)** writes the displayed capture to `/Honeypot/capturas.txt`.
- **`` ` ``** stops the listener, drops the AP and returns to the Protocol screen.

### Manual vs. automatic saving

| Mode | No credential | With credential |
|---|---|---|
| HTTP / HTTPS / WebSocket | **auto-saves** the full request | shown on screen; save with `S` |
| AnyPort | **auto-saves** every attempt (+ shows it) | **auto-saves** (+ shows it) |
| RTSP / SSH / Telnet | — | shown on screen; save with `S` |

---

## Language

The UI is translated to **EN/PT/ES**. The language comes from `honeypot.conf`
(`lang=`) and can be changed in the **Lang** field of the network screen. See
[CONFIGURATION.md](CONFIGURATION.md).
