# Protocolos — Comportamento dos Listeners

Cada modo emula um serviço que exige autenticação e captura o que o cliente envia.
Apenas **um protocolo roda por vez** (exceto Telnet/AnyPort, que abrem várias portas
do mesmo modo). A função despachante é `handleActiveListener()`.

Resumo das portas padrão:

| Modo | Porta padrão | `enum` interno |
|---|:---:|---|
| RTSP | 554 | `PROTO_RTSP` |
| HTTP | 80 | `PROTO_HTTP` |
| WebSocket | 81 | `PROTO_WS` |
| HTTPS | 443 | `PROTO_HTTPS` |
| SSH | 22 | `PROTO_SSH` |
| Telnet | 23 (lista) | `PROTO_TELNET` |
| AnyPort | lista | `PROTO_ANY` |

---

## RTSP (porta 554)

Emula uma câmera IP. Fluxo:

1. Cliente envia `OPTIONS`/`DESCRIBE` sem autenticação.
2. O firmware responde `RTSP/1.0 401 Unauthorized` com desafio:
   - `WWW-Authenticate: Digest realm="IPCamera", nonce="..."`
   - `WWW-Authenticate: Basic realm="IPCamera"`
3. O cliente reenvia com `Authorization:`.
4. Captura:
   - **Basic** → decodifica base64 para `usuário:senha` em **texto claro**.
   - **Digest** → extrai `username` e o `response` (**hash**, não reversível).

O `CSeq` da requisição é preservado nas respostas. Gravação: manual (`S`).

---

## HTTP (porta 80)

Captura credenciais por **dois vetores** e **sempre registra o request**:

1. **Basic/Digest** — responde `401` com `WWW-Authenticate: Basic realm="Admin"`,
   forçando o reenvio do cabeçalho `Authorization:`.
2. **Formulário** — a resposta 401 inclui uma **página de login HTML**. No `POST`
   (`application/x-www-form-urlencoded`), o corpo é lido respeitando `Content-Length`,
   passa por *url‑decode* e os campos são extraídos testando nomes comuns
   (`username/user/login/email/...` e `password/pass/senha/...`).

**Registro:** com credencial → exibe na tela (salvar com `S`). **Sem credencial →
grava automaticamente** o request completo no SD (`Esquema: Request (sem credencial)`).

---

## WebSocket (porta 81)

1. Lê o handshake HTTP `Upgrade`.
2. Captura credenciais/token já presentes (`Authorization`, `Cookie`).
3. Calcula `Sec-WebSocket-Accept` (`SHA1` + Base64 via mbedTLS) e responde
   `101 Switching Protocols`.
4. Lê a **primeira mensagem** (frame, desmascarado) e tenta extrair login de payload
   **JSON** (`{"user":...,"pass":...}`) ou **form**.

**Registro:** com credencial/token → tela (salvar com `S`). Sem credencial →
**auto‑grava** o handshake + frame no SD.

---

## HTTPS (porta 443)

Servidor **TLS real** via mbedTLS:

1. Aceita a conexão e faz o **handshake TLS** usando um **certificado self‑signed
   embutido** (RSA 2048, `CN=192.168.4.1`).
2. Lê o request **descriptografado** (cabeçalhos + corpo).
3. Reutiliza a **mesma análise do HTTP** (Basic/Digest/form).

**Registro:** idêntico ao HTTP (auto‑grava quando não há credencial).

> O handshake TLS é bloqueante (timeout de 5 s no socket). Como honeypot de baixo
> tráfego, é aceitável; durante o handshake o loop da UI fica momentaneamente parado.

---

## SSH (porta 22)

Servidor SSH **real** via **LibSSH‑ESP32**, executado em uma **task FreeRTOS
dedicada** (stack de 16 KB, core 0), pois a API do libssh é bloqueante.

1. Gera uma **host key ED25519** em runtime (`ssh_pki_generate`).
2. Faz o key exchange e aceita autenticação **por senha**.
3. Captura `usuário + senha` e **nega** o login (`reply_default`), induzindo novas
   tentativas (até 3 por sessão).
4. A captura é entregue à thread de UI via *flag* + buffers (`sshHasCapture`), de modo
   que `lastCapture` só é tocado na thread principal (evita corrida com `String`).

**Registro:** manual (`S`). O start do SSH leva ~1–2 s (geração da chave).

---

## Telnet (porta 23 / multi‑porta)

Emula um prompt `login:/Password:` clássico (banner `Ubuntu 22.04 LTS`) em **várias
portas simultâneas**.

1. `startMultiServers()` abre um `WiFiServer` por porta da lista (ex.: `23,80,554,22,443`).
2. Ao conectar em qualquer porta, registra **a porta de destino** (`activePort`),
   envia o banner e o prompt.
3. Lê linhas em texto puro, **ignorando a negociação IAC** (`0xFF` + 2 bytes) e
   tratando backspace/CR.
4. Captura `usuário + senha` e responde `Login incorrect`.

**Registro:** manual (`S`). A porta capturada aparece na tela (`P:<porta>`) e no SD.

---

## AnyPort (detector multi‑porta)

Modo de **detecção de varredura/conexão**. Escuta um conjunto de portas e registra
**qualquer tentativa de conexão**, indicando a **porta requisitada**.

1. `startMultiServers()` abre um `WiFiServer` por porta (default
   `21,22,23,80,443,554,3389,8080`).
2. Para cada conexão: faz um **banner grab** (lê os primeiros bytes por ~400 ms),
   registra `porta + IP + dados`, tenta extrair credenciais (Authorization/JSON/form)
   e **fecha imediatamente** (libera socket).
3. **Auto‑grava cada tentativa** no SD e exibe na tela.

> **Limite de portas:** `MAX_PORTS = 8` (o lwIP do ESP32 tem
> `CONFIG_LWIP_MAX_SOCKETS=16`; sobra espaço para conexões aceitas + AP/DHCP).
> Portas além do limite na lista são ignoradas no parse.

---

## Observações gerais

- **Conflito de modos:** Telnet/AnyPort podem usar a porta 22 ou 443, mas nesse caso
  elas **não** executam SSH/TLS reais — apenas o prompt Telnet / banner‑grab. SSH e
  HTTPS reais só ocorrem quando esses protocolos são selecionados.
- Toda gravação vai para `/Honeypot/capturas.txt` (formato em
  [CONFIGURACAO.md](CONFIGURACAO.md)).
