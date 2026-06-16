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
| `SPACE` | Cycle options (network mode, IP mode, protocol, language) |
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

## Screen 1 — Network (AP or STA)

Network and UI language configuration. The first field, **Mode**, selects whether the
device **creates** its own Wi-Fi (`AP`) or **joins** an existing one (`STA`). The list of
fields shown below adapts to the chosen mode (use `TAB` to move between visible fields).

### AP mode (default) — the device hosts the Wi-Fi

```
1/3 NETWORK (AP)
Mode:  AP <>
SSID:  Cardputer_AP
Pass:  12345678
GW:    192.168.4.1
Lang:  EN
TAB:fld SPACE:opt ENTER:ok
```

| Field | Default | Notes |
|---|---|---|
| **Mode** | `AP` | `SPACE` toggles **AP ↔ STA** |
| **SSID** | `Cardputer_AP` | Wi-Fi network name |
| **Password** | `12345678` | Min. 8 chars (otherwise the AP is open) |
| **Gateway** | `192.168.4.1` | AP IP; accepts digits and `.` |
| **Language** | `EN` | `SPACE` cycles **EN → PT → ES** |

- The ESP32 DHCP server hands out client IPs automatically starting from the AP IP.

### STA mode — the device joins an existing Wi-Fi

```
1/3 NETWORK (AP)
Mode:  STA <>
WiFi:  MyNetwork
Pass:  secret
IP:    STATIC <>
IPv4:  192.168.1.50
GW:    192.168.1.1
Mask:  255.255.255.0
DNS:   8.8.8.8
Lang:  EN
TAB:fld SPACE:opt ENTER:ok
```

| Field | Default | Notes |
|---|---|---|
| **Mode** | `AP` | `SPACE` toggles **AP ↔ STA** |
| **WiFi** | *(empty)* | SSID of the network to join |
| **Pass** | *(empty)* | Password of that network |
| **IP** | `DHCP` | `SPACE` toggles **DHCP ↔ STATIC** |
| **IPv4 / GW / Mask / DNS** | `192.168.1.50` / `.1` / `/24` / `8.8.8.8` | Shown **only** when `IP=STATIC`; accept digits and `.` |
| **Language** | `EN` | `SPACE` cycles **EN → PT → ES** |

- With `IP=DHCP` the device requests an address from the network's DHCP server. With
  `IP=STATIC` it applies the IPv4/GW/Mask/DNS values you enter (an invalid DNS falls back
  to the gateway).
- When the listener starts (Screen 2 `ENTER`), the device tries to connect for up to
  ~15 s. On success the Dashboard shows the obtained IP; on failure it shows
  `WiFi FAILED!` and the listener does not start.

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
- `ENTER` saves the config (protocol/port), brings up the network (SoftAP in `AP` mode
  or joins the Wi-Fi in `STA` mode), (re)loads `mocks.conf`, starts the listener and opens
  the Dashboard. In `STA` mode the listener only starts if the connection succeeds.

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

In `STA` mode the first two lines instead show the joined network and the device IP,
plus the IP mode:

```
3/3 LISTENER ACTIVE
STA:MyNetwork 192.168.1.50
RTSP:554  STATIC
SD: OK (/Honeypot)
```

- **Line 1/2:** in `AP` mode, SSID + AP IP, protocol:port(s) and connected clients; in
  `STA` mode, the joined SSID + device IP, protocol:port(s) and the IP mode (`DHCP`/`STATIC`).
- **SD status:** green `SD: OK (/Honeypot)` or red `SD: MISSING - insert card!`.
- **Center area:**
  - No capture → scrolling **log** (connections, 401 responses, mock hits, events).
  - With capture → red block highlighting **Scheme, IP, Port, Username and Password**.
- **`S` (or `ENTER`)** writes the displayed capture to `/Honeypot/captures.txt`.
- **`` ` ``** stops the listener, drops the AP (or disconnects from the Wi-Fi in `STA`
  mode) and returns to the Protocol screen.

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
