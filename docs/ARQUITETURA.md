# Arquitetura do Firmware

Todo o firmware vive em um **único arquivo** (`HoneypotCardputer.ino`, ~1970 linhas),
organizado em blocos comentados (`// [TAG] ...`). Embora seja um arquivo só, a
estrutura é **modular por responsabilidade**.

---

## Mapa de módulos (na ordem do arquivo)

| Bloco | Responsabilidade |
|---|---|
| **Globais / enums / structs** | `AppScreen`, `ProtocolId`, `ProtocolInfo`, `Capture`, configs, buffers, certs TLS, arrays multi‑porta |
| `[UTILS]` | `logLine()`, `updateDhcpRange()`, base64 enc/dec, SHA1/`wsAcceptKey`, parsing de headers/quoted/CSeq, url‑decode, extração de form |
| `[SD]` | `initSD()`, `saveCaptureToSD()` |
| `[CONFIG]` | `loadConfig()`, `saveConfig()`, `applyConfigPair()`, `langFromName()` |
| `[RTSP]` | `handleRtspListener()` |
| `[MULTI-PORTA]` | `parsePorts()`, `startMultiServers()`, `stopMultiServers()` |
| `[HELPERS DE CAPTURA]` | `newCapture()`, `fillCredsFromAuthLine()` (reuso entre protocolos) |
| `[HTTP]` | `handleHttpListener()`, `buildHttp401/Ok()`, `analyzeHttpRequest()` |
| `[WEBSOCKET]` | `handleWsListener()`, `wsReadFrame()`, `credsFromPayload()` |
| `[TELNET]` | `handleTelnetListener()` (multi‑porta) |
| `[ANYPORT]` | `handleAnyListener()` (detector) |
| `[HTTPS]` | `initTLS()/freeTLS()`, BIO callbacks, `handleHttpsListener()` |
| `[SSH]` | `sshServerTask()`, `sshCaptureSession()`, `startSshTask()/stopSshTask()`, `handleSshListener()` |
| `[UI]` | `drawUI()` + `drawNetworkScreen/ProtocolScreen/DashboardScreen()` |
| `[SOFTAP]` | sobe o AP com IP/gateway configurados |
| `[KEYBOARD]` | `handleKeyboard()`, `appendChars()` |
| `[I18N]` | `Lang`/`TextID`, tabela `TR`, `T()`, `langName()` |
| `[CORE]` | `setup()` e `loop()` |

---

## Máquina de estados (telas)

```
        ENTER                 ENTER
NETWORK ───────▶ PROTOCOL ───────────▶ DASHBOARD
   ▲                 ▲   (sobe AP +        │
   │   `(crase)      │    inicia listener) │  `(crase)
   └─────────────────┴─────────────────────┘
                                (para listener + derruba AP)
```

`AppScreen { SCREEN_NETWORK, SCREEN_PROTOCOL, SCREEN_DASHBOARD }` controla o que
`drawUI()` desenha e como `handleKeyboard()` interpreta as teclas.

---

## Loop principal

```c
void loop() {
  M5Cardputer.update();      // atualiza teclado/tela
  handleKeyboard();          // navegação + edição + ações
  if (screen == DASHBOARD)
    handleActiveListener();  // despacha p/ o protocolo ativo
  drawUI();                  // redesenha (somente quando há mudança)
}
```

`handleActiveListener()` chama o `handle*Listener()` correspondente ao protocolo
selecionado. **Polling cooperativo**: os listeners são não‑bloqueantes sempre que
possível, para manter a UI responsiva — exceto onde a biblioteca obriga (ver abaixo).

---

## Modelo de captura

`struct Capture` é o registro único usado por **todos** os protocolos:

```c
struct Capture {
  String protocol;    // RTSP, HTTP, ...
  String port;        // porta de destino (multi-porta)
  String clientIP;
  String scheme;      // Basic / Digest / Form / WebSocket / Request (sem credencial)
  String rawAuth;     // dado bruto
  String decoded;     // usuário:senha (Basic)
  String username;
  String password;
  String rawRequest;  // request/handshake/diálogo completo
  uint32_t uptime;    // millis()
};
```

`lastCapture` guarda a captura **exibida** na tela (salva com `S`). Gravações
automáticas (HTTP/HTTPS/WS sem credencial, AnyPort) usam um `Capture` local que vai
direto para `saveCaptureToSD()` — sem poluir a tela.

---

## Concorrência (FreeRTOS)

Quase tudo roda na **task do Arduino** (`loopTask`). A exceção é o **SSH**:

- `LibSSH-ESP32` tem API bloqueante → roda em **task dedicada** `sshServerTask`
  (stack 16 KB, prioridade baixa, fixada no **core 0**).
- A task escreve a captura em buffers globais e seta `volatile sshHasCapture`.
- `handleSshListener()` (thread de UI) consome a flag e copia para `lastCapture`,
  garantindo que objetos `String` só sejam manipulados por uma thread.

O **HTTPS** usa handshake mbedTLS **bloqueante** dentro do próprio loop (com timeout
no socket) — aceitável para honeypot de baixo tráfego.

---

## Rede e limites

- **SoftAP** via `WiFi.softAPConfig()` + `softAP()`; DHCP do ESP32 distribui IPs.
- **Listener único** (`listenerServer`/`listenerClient`) para RTSP/HTTP/WS/HTTPS.
- **Multi‑porta** (`mServers[MAX_PORTS]`) para Telnet/AnyPort.
- `MAX_PORTS = 8` por causa de `CONFIG_LWIP_MAX_SOCKETS = 16` (precisa sobrar socket
  para conexões aceitas, AP e DHCP).

---

## Internacionalização (I18N)

- `enum TextID` indexa todas as strings da UI.
- `TR[TextID][Lang]` é a tabela de tradução (`EN/PT/ES`).
- `T(id)` retorna a string no idioma atual (`uiLang`).
- O bloco I18N fica **depois** do `struct Capture` (necessário para a geração
  automática de protótipos do Arduino não quebrar — ver
  [FAQ_TROUBLESHOOTING.md](FAQ_TROUBLESHOOTING.md)).

---

## Footprint (referência)

- **Partição:** `huge_app` (3 MB APP).
- **App binário:** ~1.4 MB (cresce com TLS + LibSSH).
- **Flash do device:** 8 MB.
