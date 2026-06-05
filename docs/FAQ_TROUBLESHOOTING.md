# FAQ and Troubleshooting

## Build

**`error: 'Capture' does not name a type`**
Arduino's auto-prototype generation created a prototype for a function using `Capture`
before the `struct` was defined. Make sure the **I18N** block (and any function
referencing `Capture`/`Mock`) comes **after** those struct definitions. Already fixed in
the project.

**`multiple definition of 'protocols'`**
Symbol clash with `lwIP` (PPP component). The global array was renamed to `protocolList`.
Do not use a global named `protocols`.

**`MBEDTLS_ERR_NET_SEND_FAILED` / `..._RECV_FAILED` undeclared**
Missing `#include <mbedtls/net_sockets.h>`. Already included in the `.ino`.

**`text section exceeds available space` / `Sketch too big`**
The default partition is too small. Compile with `PartitionScheme=huge_app` (see
[BUILD_AND_FLASH.md](BUILD_AND_FLASH.md)).

**`LibSSH-ESP32` not found / SSH errors**
Install it: `arduino-cli lib install "LibSSH-ESP32"` (validated version: 5.7.0).

---

## Flashing

**M5Launcher hangs or refuses the `.bin`**
The device's APP partition may be smaller than the app (~1.49 MB). Flash the **full
image** (`...merged.bin`) with esptool at `0x0` once to apply `huge_app`; afterwards the
launcher accepts the app-only binary again.

**The serial port doesn't show up**
Enter bootloader mode: hold **G0** and plug in USB (or reset), release and re-flash.
Check the cable (some are charge-only) and USB-CDC drivers.

**Flashed but the screen is black**
Confirm `setRotation(1)` (landscape) and that the FQBN is `m5stack_cardputer`. Reset the device.

---

## SD card

**`SD: MISSING - insert card!` on the Dashboard**
- Reseat the card (click).
- Use **FAT32** (≤ 32 GB).
- The reader uses SPI `SCK=40, MISO=39, MOSI=14, CS=12`; very fast/large cards may fail —
  try another.
- The firmware **works without an SD**, but persists nothing.

**`/Honeypot` or `capturas.txt` don't appear**
They are created at SD init and before the first save. If the card was inserted after
boot, restart or re-enter the screen that confirms config.

**Configuration doesn't persist**
`honeypot.conf` is only saved when you **confirm** (ENTER) the Network/Protocol screens
and an SD card is present.

---

## Mocks

**My mock isn't applied**
- The file must be at `/Honeypot/mocks.yaml` and the SD present.
- Mocks are loaded at boot and at each listener start — go **back** (`` ` ``) and start
  again to reload after editing.
- Check the **protocol** (HTTPS needs `Protocolo: HTTPS`) and the **exact path** (query
  strings are ignored; use `*` for a catch-all).
- Watch the Dashboard log for `MOCK <path> -> <ip>` to confirm a hit.
- Up to **12 mocks** are loaded (`MAX_MOCKS`); extras are ignored.

**The body is truncated / Content-Length looks wrong**
If you set `Content-Length` yourself it is **not** recalculated. Omit it to let the
firmware compute it, or make sure your value matches the payload exactly.

---

## Operation / Network

**I can't see/connect to the Wi-Fi**
- Correct SSID/gateway? Password **8+ characters** (otherwise the AP is open, which some
  devices dislike).
- The AP only comes up when you **start the listener** (entering the Dashboard).

**Connected but nothing is captured**
- The client must speak the **right protocol on the right port**. E.g. for HTTP, visit
  `http://192.168.4.1:80/`. For RTSP, use an RTSP player on 554.
- Many clients only send credentials **after the 401 challenge** — retry the attempt.

**HTTPS shows a certificate error on the client**
Expected: the certificate is **self-signed**. Accept the warning/proceed so the
handshake completes and the request is captured.

**The UI "freezes" for 1–2 s**
- **HTTPS:** the TLS handshake is blocking (5 s timeout).
- **SSH:** startup generates the ED25519 host key (~1–2 s). This is normal.

**Telnet/AnyPort doesn't open all ports**
`MAX_PORTS = 8` limit (lwIP socket restriction). Ports beyond that in the list are
ignored. Shorten the list.

---

## Language

**The UI is in English and I want PT/ES**
Change the **Lang** field on Screen 1 (`SPACE` cycles EN/PT/ES) and confirm, or edit
`lang=PT` in `/honeypot.conf`. An invalid value falls back to `EN`.

---

## Captured data

**The capture time doesn't match the clock**
`Uptime (ms)` is time since boot (there is no RTC). Note the boot time to correlate.

**Where is the data stored?**
`/Honeypot/capturas.txt` (captures) and `/honeypot.conf` (config), at the SD root. Treat
it as sensitive data — see [SECURITY_AND_LEGAL.md](SECURITY_AND_LEGAL.md).
