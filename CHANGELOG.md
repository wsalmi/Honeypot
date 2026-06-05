# Changelog

Histórico de evolução do Honeypot Cardputer. O projeto foi desenvolvido em **etapas**
(protocolo por protocolo) para garantir estabilidade e gerência de memória no ESP32‑S3.

O formato segue, de modo simplificado, o
[Keep a Changelog](https://keepachangelog.com/pt-BR/1.0.0/).

---

## [Não lançado]

### Adicionado
- **Documentação completa** (`README.md`, `docs/*`, `CHANGELOG.md`).

---

## Etapa 7 — AnyPort + logging automático

### Adicionado
- **Modo AnyPort**: detector que escuta uma lista de portas comuns
  (`21,22,23,80,443,554,3389,8080`) e registra **toda tentativa de conexão**
  indicando a **porta requisitada**, IP e banner.
- **Logging automático do request completo** (mesmo sem credencial) para
  **HTTP, HTTPS, WebSocket e AnyPort** em `/Honeypot/capturas.txt`.

### Alterado
- WebSocket: quando não há credencial, grava o handshake/frame e **limpa** a captura
  da tela (evita exibir registro vazio).

---

## Etapa 6 — Telnet multi‑porta + persistência + i18n

### Adicionado
- **Telnet multi‑porta**: escuta várias portas simultâneas via lista CSV
  (default `23,80,554,22,443`), registrando a porta de destino.
- Infraestrutura **multi‑servidor** (`mServers[]`, `parsePorts`,
  `startMultiServers/stopMultiServers`), respeitando `MAX_PORTS = 8`.
- **Persistência de config** em `/honeypot.conf` (load no boot, save ao confirmar telas).
- Capturas movidas para a pasta dedicada **`/Honeypot/`**.
- **UI multilíngue** EN/PT/ES (`TextID`, tabela `TR`, `T()`), padrão **EN**, com campo
  de idioma na tela de rede.

---

## Etapa 5 — SSH

### Adicionado
- Servidor **SSH real** via `LibSSH-ESP32`, em **task FreeRTOS** dedicada.
- Host key **ED25519** gerada em runtime; captura de usuário+senha (auth por senha),
  negando o login para induzir novas tentativas.

### Alterado
- Migração para o esquema de partição **`huge_app`** (3 MB APP) para comportar TLS+SSH.

---

## Etapa 4 — HTTPS

### Adicionado
- Servidor **TLS real** com **mbedTLS** e **certificado self‑signed embutido**
  (RSA 2048, `CN=192.168.4.1`); BIO callbacks de send/recv sobre o socket.
- Reuso da análise HTTP (Basic/Digest/form) sobre o canal cifrado.

### Corrigido
- `MBEDTLS_ERR_NET_SEND_FAILED/RECV_FAILED` undeclared → incluído
  `<mbedtls/net_sockets.h>`.

---

## Etapa 3 — WebSocket

### Adicionado
- Handshake **`101 Switching Protocols`** com `Sec-WebSocket-Accept` (SHA1+Base64 via
  mbedTLS).
- Captura de `Authorization`/`Cookie` no handshake e da **primeira mensagem**
  (JSON/form) com desmascaramento de frame.

---

## Etapa 2 — HTTP

### Adicionado
- Listener HTTP com desafio `401` (Basic/Digest, realm `Admin`) e **página de login**.
- Captura via **Basic/Digest** e **formulário POST** (url‑decode + nomes de campo comuns).
- **Registro do request completo** no SD, mesmo sem credencial.
- Helpers reutilizáveis: `extractHeader`, `urlDecode`, `extractFormField`, `newCapture`,
  `fillCredsFromAuthLine`.

---

## Etapa 1 — Base + RTSP

### Adicionado
- Estrutura base: **3 telas** (Rede/Protocolo/Dashboard), máquina de estados,
  leitura de teclado, UI e gravação no SD.
- **SoftAP** configurável (SSID/senha/gateway) com **sugestão de range DHCP**.
- **Listener RTSP** (porta 554): desafio `401` Digest/Basic (realm `IPCamera`),
  decodificação Basic e captura de Digest.
- Gravação manual em `/capturas.txt` (texto puro estruturado).
- Tratamento amigável da **ausência de cartão SD**.

### Corrigido
- Conflito de símbolo `protocols` com o lwIP → renomeado para `protocolList`.

---

## Notas

- **Carimbo de tempo**: as capturas usam *uptime* (ms desde o boot), pois o Cardputer
  não possui RTC.
- **Binários**: `HoneypotCardputer.bin` (app‑only para M5Launcher) e
  `...merged.bin` (imagem completa para esptool) são regenerados a cada etapa.
