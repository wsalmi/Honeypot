# Compilação e Gravação

## Pré‑requisitos

- **arduino-cli** (ou Arduino IDE 2.x) instalado.
- **Core ESP32** `esp32:esp32` 3.3.5.
- **Bibliotecas:** `M5Cardputer` (puxa `M5Unified` + `M5GFX`) e `LibSSH-ESP32`.

### Instalação (uma vez)

```bash
# Índice de placas ESP32 (se ainda não tiver)
arduino-cli config add board_manager.additional_urls \
  https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32

# Bibliotecas
arduino-cli lib install "M5Cardputer"
arduino-cli lib install "LibSSH-ESP32"
```

Versões validadas neste projeto: core `esp32:esp32 3.3.5`, `M5Cardputer 1.1.1`,
`M5Unified 0.2.11`, `M5GFX 0.2.17`, `LibSSH-ESP32 5.7.0`.

---

## Partição (obrigatório: `huge_app`)

O firmware (TLS + SSH) ultrapassa a partição padrão (~1.2 MB). É **necessário** usar
o esquema **`huge_app`** (3 MB APP), senão a compilação falha por falta de espaço.

No FQBN: `...m5stack_cardputer:PartitionScheme=huge_app`.
Na Arduino IDE: **Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)**.

---

## Compilar

```bash
arduino-cli compile \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --export-binaries .
```

Saídas em `build/esp32.esp32.m5stack_cardputer/`:

| Arquivo | Uso |
|---|---|
| `HoneypotCardputer.ino.bin` | **App‑only** (≈1.4 MB) → M5Launcher |
| `HoneypotCardputer.ino.merged.bin` | **Imagem completa** (4 MB, com bootloader + tabela de partição) → esptool em `0x0` |
| `...bootloader.bin` / `...partitions.bin` | Componentes individuais |

> O `HoneypotCardputer.bin` na raiz do projeto é a cópia app‑only pronta para o launcher.

---

## Gravar

### Opção A — M5Launcher (cartão SD)

1. Copie `HoneypotCardputer.bin` (app‑only) para o **cartão SD**.
2. Insira no Cardputer, abra o **M5Launcher** e selecione o `.bin`.

> ⚠️ Se a partição APP atual do device for menor que o app (~1.4 MB), o launcher pode
> recusar ou travar. Nesse caso, grave a **imagem completa** (Opção B) **uma vez** para
> reescrever a tabela de partições com `huge_app`; depois o launcher volta a funcionar.

### Opção B — esptool (imagem completa, via USB)

```bash
esptool.py --chip esp32s3 --port /dev/cu.usbmodemXXXX --baud 921600 \
  write_flash 0x0 \
  build/esp32.esp32.m5stack_cardputer/HoneypotCardputer.ino.merged.bin
```

(No Windows a porta é `COMx`; no Linux, `/dev/ttyACM0`/`/dev/ttyUSB0`.)

### Opção C — arduino-cli (upload direto)

```bash
arduino-cli upload \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --port /dev/cu.usbmodemXXXX .
```

---

## Entrar em modo bootloader (se a porta não aparecer)

1. Segure o botão **G0/BtnA** (lateral) e conecte o USB (ou pressione reset).
2. Solte; o device fica em modo download.
3. Rode o `write_flash`. Depois pressione **reset** para bootar.

---

## Verificação pós‑gravação

- A tela inicia na **Tela 1 — NETWORK**.
- Se houver SD, o `honeypot.conf` é lido (ou criado ao confirmar a tela).
- Confira o status do SD no Dashboard (`SD: OK (/Honeypot)`).

Problemas comuns em [FAQ_TROUBLESHOOTING.md](FAQ_TROUBLESHOOTING.md).
