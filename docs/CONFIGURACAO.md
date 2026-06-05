# Configuração, Cartão SD e Formato das Capturas

## Cartão MicroSD

O SD é **opcional** — o firmware funciona sem cartão (apenas não persiste nada e
exibe `SD: MISSING` no Dashboard). Quando presente, é montado por SPI nos pinos
`SCK=40, MISO=39, MOSI=14, CS=12`.

Estrutura criada/usada:

```
/honeypot.conf            # configurações (texto, key=value) — na raiz
/Honeypot/                # pasta criada automaticamente no boot/gravação
/Honeypot/capturas.txt    # capturas em texto puro (append)
```

- A pasta `/Honeypot` é criada em `initSD()` e revalidada antes de cada gravação.
- O `capturas.txt` é aberto em modo **append**; um cabeçalho é escrito uma única vez
  quando o arquivo é criado.
- Recomenda‑se **FAT32** (cartões até 32 GB) para máxima compatibilidade.

---

## `honeypot.conf`

Arquivo de texto simples (`chave=valor`, um por linha) na **raiz** do cartão.
É **lido no boot** (`loadConfig()`) e **reescrito** sempre que você confirma a tela
de Rede ou de Protocolo (`saveConfig()`).

### Exemplo / template

```ini
# Honeypot Cardputer - arquivo de configuracao
# lang = EN | PT | ES
lang=EN
ssid=Cardputer_AP
pass=12345678
gateway=192.168.4.1
protocol=RTSP
port=554
```

### Chaves

| Chave | Valores | Padrão | Descrição |
|---|---|---|---|
| `lang` | `EN` \| `PT` \| `ES` | `EN` | Idioma da UI (qualquer valor inválido → `EN`) |
| `ssid` | texto | `Cardputer_AP` | Nome do SoftAP |
| `pass` | texto | `12345678` | Senha do AP (< 8 chars ⇒ AP aberto) |
| `gateway` | IPv4 | `192.168.4.1` | IP do AP; base do range DHCP sugerido |
| `protocol` | `RTSP`/`HTTP`/`WebSocket`/`HTTPS`/`SSH`/`Telnet`/`AnyPort` | `RTSP` | Protocolo selecionado |
| `port` | número ou lista CSV | `554` | Porta única; ou `80,554,22` para Telnet/AnyPort |

Notas:
- Linhas iniciadas por `#` e linhas em branco são ignoradas.
- Espaços ao redor de `=` são tolerados (`lang = PT`).
- O parser casa o `protocol` pelo nome exibido; nome desconhecido mantém o padrão.
- Editar o arquivo num PC é uma forma rápida de pré‑configurar o device.

---

## Formato de `capturas.txt`

Cada captura é um **bloco** delimitado por `===`. Campos opcionais só aparecem quando
há conteúdo (`Porta Dest.`, `Decodificado`, `Usuario`, `Senha`, `REQUEST COMPLETO`).

### Cabeçalho (apenas no arquivo novo)

```
############################################################
#  HONEYPOT CARDPUTER - CAPTURAS DE CREDENCIAIS (Plain Text)
#  Uso restrito a pesquisa/defesa autorizada.
############################################################
```

### Bloco de captura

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

### Campos

| Campo | Significado |
|---|---|
| `Uptime (ms)` | Milissegundos desde o boot (carimbo relativo; não há RTC) |
| `Protocolo` | Modo que capturou (RTSP, HTTP, ...) |
| `Porta Dest.` | Porta em que a conexão chegou (Telnet/AnyPort) — opcional |
| `IP Cliente` | IP do cliente que se conectou |
| `Esquema` | `Basic`, `Digest`, `Form`, `WebSocket`, `Request (sem credencial)`, etc. |
| `Auth Bruto` | Linha/dado bruto capturado (cabeçalho, payload) |
| `Decodificado` | `usuário:senha` quando decodificável (Basic) — opcional |
| `Usuario` / `Senha` | Credenciais extraídas — opcionais |
| `REQUEST COMPLETO` | Request/handshake/diálogo completo — opcional |

> **Carimbo de tempo:** é o *uptime* em ms (não há relógio de tempo real no
> Cardputer). Para correlacionar com horário real, anote o instante do boot.

---

## Reset de configuração

Para voltar aos padrões, apague `/honeypot.conf` do cartão (ou remova o SD) e
reinicie. O firmware recria o arquivo na próxima confirmação de tela.
