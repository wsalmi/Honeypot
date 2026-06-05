# Honeypot Cardputer — Multiprotocolo (Credential Listener)

Firmware portátil em C++ (Arduino) para o **M5Stack Cardputer (ESP32‑S3)** que cria
um Wi‑Fi SoftAP e levanta *listeners* de protocolos que exigem autenticação. Toda
tentativa de autenticação (usuário, senha, hashes, tokens) é **extraída, exibida na
tela LCD e gravada em texto puro no cartão MicroSD**.

> ⚠️ **Aviso ético/legal:** ferramenta de **pesquisa e defesa** (honeypot). Use
> **somente** em redes/equipamentos próprios ou com autorização explícita. Capturar
> credenciais de terceiros sem consentimento é ilegal. Veja
> [docs/SEGURANCA_E_LEGAL.md](docs/SEGURANCA_E_LEGAL.md).

---

## Índice

- [Visão geral](#visão-geral)
- [Recursos](#recursos)
- [Protocolos suportados](#protocolos-suportados)
- [Hardware e bibliotecas](#hardware-e-bibliotecas)
- [Início rápido](#início-rápido)
- [Estrutura do projeto](#estrutura-do-projeto)
- [Documentação completa](#documentação-completa)
- [Licença e uso](#licença-e-uso)

---

## Visão geral

O dispositivo expõe um **SoftAP** (Access Point Wi‑Fi) com SSID, senha e IP de
Gateway configuráveis. O operador escolhe um **protocolo** e uma **porta** (ou lista
de portas) e o firmware sobe um *listener* que força autenticação. Ao receber a
tentativa, as credenciais são parseadas, mostradas em destaque no LCD e podem ser
gravadas (manual ou automaticamente, conforme o modo) em
`/Honeypot/capturas.txt` no MicroSD.

Fluxo de uso em três telas:

1. **Rede (SoftAP)** — SSID, senha, gateway, idioma e range DHCP sugerido.
2. **Protocolo** — seleção do protocolo + porta(s).
3. **Dashboard** — status do AP, clientes conectados, log e captura em destaque.

---

## Recursos

- 🔌 **SoftAP configurável** (SSID/senha/gateway) com **sugestão automática de range DHCP**.
- 🎯 **7 modos de escuta**: RTSP, HTTP, WebSocket, HTTPS, SSH, Telnet e **AnyPort**.
- 🧲 **Telnet multi‑porta** — escuta várias portas ao mesmo tempo (ex.: `80,554,22,443`).
- 🛰️ **AnyPort** — detector que escuta um conjunto de portas e registra **qualquer
  tentativa de conexão indicando a porta requisitada** (+ IP e banner).
- 💾 **Gravação em texto puro** no MicroSD (`/Honeypot/capturas.txt`), incluindo o
  **request completo** (cabeçalhos + corpo / handshake / diálogo).
- ⚙️ **Persistência de configuração** em `/honeypot.conf` (carrega no boot, salva o
  que foi digitado).
- 🌐 **UI multilíngue**: **EN (padrão)**, **PT** e **ES** — escolhível no `.conf` ou no device.
- 🔐 **TLS real** no HTTPS (mbedTLS + certificado self‑signed embutido) e **SSH real**
  (LibSSH‑ESP32, host key ED25519).
- 🖥️ Interface e leitura de teclado totalmente nativas do Cardputer.

---

## Protocolos suportados

| Modo | Porta padrão | O que captura |
|------|:---:|---|
| **RTSP** | 554 | Desafio `401` Basic/Digest; decodifica Basic em texto claro |
| **HTTP** | 80 | Basic/Digest + formulário `POST`; registra todo request |
| **WebSocket** | 81 | Handshake (Authorization/Cookie) + 1ª mensagem (JSON/form) |
| **HTTPS** | 443 | TLS real; mesma análise do HTTP sobre o canal cifrado |
| **SSH** | 22 | Auth por senha via LibSSH; captura usuário+senha |
| **Telnet** | 23 / lista | Prompt `login:/Password:` em **várias portas** |
| **AnyPort** | lista | **Qualquer** conexão; registra a **porta requisitada** + banner |

Detalhes de cada um em [docs/PROTOCOLOS.md](docs/PROTOCOLOS.md).

---

## Hardware e bibliotecas

- **Placa:** M5Stack Cardputer (ESP32‑S3, 8 MB flash)
- **Core:** `esp32:esp32` 3.3.5 (Arduino‑ESP32)
- **Bibliotecas:** `M5Cardputer` 1.1.1 (+ `M5Unified` 0.2.11, `M5GFX` 0.2.17),
  `LibSSH-ESP32` 5.7.0, e as nativas `WiFi`, `FS`, `SD`, `SPI`, `mbedTLS`.
- **Partição:** `huge_app` (3 MB APP / 8 MB flash).

Leitor MicroSD (SPI): `SCK=40`, `MISO=39`, `MOSI=14`, `CS=12`.

---

## Início rápido

### 1) Instalar dependências (uma vez)

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "M5Cardputer"   # puxa M5Unified, M5GFX e LibSSH-ESP32
```

### 2) Compilar

```bash
arduino-cli compile \
  --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --export-binaries .
```

### 3) Gravar

- **Via M5Launcher (SD):** copie `HoneypotCardputer.bin` para o cartão e selecione no launcher.
- **Via USB (esptool / imagem única):**

```bash
esptool.py --chip esp32s3 --port /dev/cu.usbmodem* write_flash 0x0 \
  build/esp32.esp32.m5stack_cardputer/HoneypotCardputer.ino.merged.bin
```

- **Via arduino-cli (upload direto):**

```bash
arduino-cli upload --fqbn esp32:esp32:m5stack_cardputer:PartitionScheme=huge_app \
  --port /dev/cu.usbmodemXXXX .
```

Passo a passo detalhado em [docs/COMPILACAO_E_GRAVACAO.md](docs/COMPILACAO_E_GRAVACAO.md).

---

## Estrutura do projeto

```
HoneypotCardputer/
├── HoneypotCardputer.ino     # Firmware (arquivo único, modular e comentado)
├── HoneypotCardputer.bin     # Binário de app (para o M5Launcher)
├── README.md                 # Este arquivo
├── CHANGELOG.md              # Histórico de versões/etapas
└── docs/
    ├── USO.md                       # Telas, navegação e teclado
    ├── PROTOCOLOS.md                # Comportamento de cada listener
    ├── CONFIGURACAO.md              # honeypot.conf, SD e formato das capturas
    ├── ARQUITETURA.md               # Módulos, fluxo de dados e memória
    ├── COMPILACAO_E_GRAVACAO.md     # Build, partição, launcher, esptool
    ├── SEGURANCA_E_LEGAL.md         # Uso ético/legal
    └── FAQ_TROUBLESHOOTING.md       # Dúvidas e solução de problemas
```

No cartão MicroSD (em uso):

```
/honeypot.conf                # Configurações (texto, key=value)
/Honeypot/capturas.txt        # Capturas em texto puro
```

---

## Documentação completa

| Documento | Conteúdo |
|---|---|
| [docs/USO.md](docs/USO.md) | Telas, atalhos de teclado e fluxo de operação |
| [docs/PROTOCOLOS.md](docs/PROTOCOLOS.md) | Como cada protocolo captura credenciais |
| [docs/CONFIGURACAO.md](docs/CONFIGURACAO.md) | `honeypot.conf`, estrutura do SD, formato de `capturas.txt` |
| [docs/ARQUITETURA.md](docs/ARQUITETURA.md) | Organização do código, máquina de estados, memória |
| [docs/COMPILACAO_E_GRAVACAO.md](docs/COMPILACAO_E_GRAVACAO.md) | Toolchain, build e gravação |
| [docs/SEGURANCA_E_LEGAL.md](docs/SEGURANCA_E_LEGAL.md) | Limites éticos e legais |
| [docs/FAQ_TROUBLESHOOTING.md](docs/FAQ_TROUBLESHOOTING.md) | Problemas comuns |
| [CHANGELOG.md](CHANGELOG.md) | Evolução do projeto |

---

## Licença e uso

Projeto educacional/de pesquisa. O uso é de responsabilidade exclusiva do operador.
Consulte [docs/SEGURANCA_E_LEGAL.md](docs/SEGURANCA_E_LEGAL.md) antes de operar.
