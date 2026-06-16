# Configuration, SD Card and Capture Format

## MicroSD card

The SD card is **optional** — the firmware runs without it (it just won't persist
anything and shows `SD: MISSING` on the Dashboard). When present, it is mounted over
SPI on pins `SCK=40, MISO=39, MOSI=14, CS=12`.

Layout created/used:

```
/honeypot.conf            # configuration (text, key=value) — at the root
/Honeypot/                # folder created automatically at boot/save
/Honeypot/captures.txt    # plain-text captures (append)
/Honeypot/mocks.conf      # optional mocked responses (see MOCKS.md)
```

- The `/Honeypot` folder is created in `initSD()` and re-checked before each save.
- `captures.txt` is opened in **append** mode; a header is written once when the file
  is created.
- **FAT32** is recommended (cards up to 32 GB) for best compatibility.

---

## `honeypot.conf`

Plain-text file (`key=value`, one per line) at the **root** of the card. It is **read at
boot** (`loadConfig()`) and **rewritten** whenever you confirm the Network or Protocol
screen (`saveConfig()`).

### Example / template

```ini
# Honeypot Cardputer - configuration file
# lang = EN | PT | ES
lang=EN
ssid=Cardputer_AP
pass=12345678
gateway=192.168.4.1
# netmode = AP | STA   (AP creates a network; STA joins an existing one)
netmode=AP
sta_ssid=
sta_pass=
# ip_mode = DHCP | STATIC  (STA mode only)
ip_mode=DHCP
sta_ip=192.168.1.50
sta_gw=192.168.1.1
sta_mask=255.255.255.0
sta_dns=8.8.8.8
protocol=RTSP
port=554
```

### Keys

| Key | Values | Default | Description |
|---|---|---|---|
| `lang` | `EN` \| `PT` \| `ES` | `EN` | UI language (any invalid value → `EN`) |
| `ssid` | text | `Cardputer_AP` | SoftAP name (AP mode) |
| `pass` | text | `12345678` | AP password (< 8 chars ⇒ open AP) |
| `gateway` | IPv4 | `192.168.4.1` | AP IP; base for the suggested DHCP range |
| `netmode` | `AP` \| `STA` | `AP` | `AP` creates a SoftAP; `STA` joins an existing Wi-Fi |
| `sta_ssid` | text | *(empty)* | Target Wi-Fi name to join (STA mode) |
| `sta_pass` | text | *(empty)* | Target Wi-Fi password (STA mode) |
| `ip_mode` | `DHCP` \| `STATIC` | `DHCP` | How the device gets its IP in STA mode |
| `sta_ip` | IPv4 | `192.168.1.50` | Device IP when `ip_mode=STATIC` |
| `sta_gw` | IPv4 | `192.168.1.1` | Gateway when `ip_mode=STATIC` |
| `sta_mask` | IPv4 | `255.255.255.0` | Subnet mask when `ip_mode=STATIC` |
| `sta_dns` | IPv4 | `8.8.8.8` | DNS server when `ip_mode=STATIC` (invalid ⇒ uses gateway) |
| `protocol` | `RTSP`/`HTTP`/`WebSocket`/`HTTPS`/`SSH`/`Telnet`/`AnyPort` | `RTSP` | Selected protocol |
| `port` | number or CSV list | `554` | Single port; or `80,554,22` for Telnet/AnyPort |

Notes:
- Lines starting with `#` and blank lines are ignored.
- Spaces around `=` are tolerated (`lang = PT`).
- The parser matches `protocol` by its display name; an unknown name keeps the default.
- Editing the file on a PC is a quick way to pre-configure the device.
- **Network modes:** in `AP` mode the device hosts its own Wi-Fi (`ssid`/`pass`/`gateway`)
  and clients connect to it. In `STA` mode the device joins the network named by
  `sta_ssid` and the listeners become reachable at the device IP (`sta_ip` when static,
  or the DHCP-assigned address). The `sta_*`/`ip_mode` keys are ignored in `AP` mode.
- **TLS note:** the embedded self-signed certificate has CN `192.168.4.1`. In `STA` mode
  with a different IP, HTTPS clients may show a certificate warning (expected for a honeypot).

---

## `captures.txt` format

Each capture is a **block** delimited by `===`. Optional fields appear only when they
have content (`Porta Dest.`, `Decodificado`, `Usuario`, `Senha`, `REQUEST COMPLETO`).

> The field labels are in Portuguese for backward compatibility with existing capture
> files and the `mocks.conf` mirror format.

### Header (only on a new file)

```
############################################################
#  HONEYPOT CARDPUTER - CAPTURAS DE CREDENCIAIS (Plain Text)
#  Uso restrito a pesquisa/defesa autorizada.
############################################################
```

### Capture block

```
============================================================
Uptime (ms) : 84213
Protocolo   : HTTP
Porta Dest. : 80
IP Cliente  : 192.168.4.2
Esquema     : Basic
Auth Bruto  : Basic YWRtaW46MTIzNDU2
Decodificado: admin:123456
Usuario     : admin
Senha       : 123456
------------------ REQUEST COMPLETO ------------------------
GET / HTTP/1.1
Host: 192.168.4.1
Authorization: Basic YWRtaW46MTIzNDU2
User-Agent: curl/8.4.0
...
------------------------------------------------------------
============================================================
```

### Fields

| Field | Meaning |
|---|---|
| `Uptime (ms)` | Milliseconds since boot (relative timestamp; there is no RTC) |
| `Protocolo` | Mode that captured it (RTSP, HTTP, ...) |
| `Porta Dest.` | Port the connection arrived on (Telnet/AnyPort) — optional |
| `IP Cliente` | Client IP that connected |
| `Esquema` | `Basic`, `Digest`, `Form`, `WebSocket`, `Request (sem credencial)`, etc. |
| `Auth Bruto` | Raw captured line/data (header, payload) |
| `Decodificado` | `user:password` when decodable (Basic) — optional |
| `Usuario` / `Senha` | Extracted credentials — optional |
| `REQUEST COMPLETO` | Full request/handshake/dialog — optional |

> **Timestamp:** it is the *uptime* in ms (the Cardputer has no real-time clock). To
> correlate with wall-clock time, note the boot moment.

---

## Resetting configuration

To return to defaults, delete `/honeypot.conf` from the card (or remove the SD) and
reboot. The firmware recreates the file on the next screen confirmation.
