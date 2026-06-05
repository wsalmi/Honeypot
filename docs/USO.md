# Uso — Telas, Navegação e Teclado

O firmware é operado por uma **máquina de estados de 3 telas**. Toda a interação é
feita pelo teclado do Cardputer.

---

## Convenções de teclado

| Tecla | Função geral |
|---|---|
| `TAB` | Alterna o campo/foco em edição |
| `ENTER` | Confirma / avança de tela / inicia o listener |
| `DEL` | Apaga o último caractere do campo |
| `SPACE` | Cicla opções (protocolo, idioma) |
| `` ` `` (crase) | Volta à tela anterior / para o listener |
| `S` | Salva a captura atual no SD (no Dashboard) |
| letras/números | Digitam no campo selecionado |

> O teclado usa *debounce* por evento (uma ação por pressionamento).

---

## Tela 1 — Rede (SoftAP)

Configuração do ponto de acesso e do idioma.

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

Campos (navegue com `TAB`):

| Campo | Padrão | Observação |
|---|---|---|
| **SSID** | `Cardputer_AP` | Nome da rede Wi‑Fi |
| **Senha** | `12345678` | Mín. 8 caracteres (senão o AP fica aberto) |
| **Gateway** | `192.168.4.1` | IP do AP; aceita dígitos e `.` |
| **Idioma** | `EN` | `SPACE` cicla **EN → PT → ES** |

- O **range DHCP** é sugerido automaticamente a partir do Gateway
  (ex.: `192.168.10.1` → `192.168.10.2 ~ 192.168.10.50`). É informativo; o servidor
  DHCP do ESP32 distribui os IPs a partir do IP do AP.
- `ENTER` **salva as configurações** em `/honeypot.conf` (se houver SD) e avança.

---

## Tela 2 — Protocolo

Seleção do modo de escuta e da(s) porta(s).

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

Controles:

| Ação | Tecla |
|---|---|
| Alternar foco **lista ↔ porta(s)** | `TAB` |
| Percorrer protocolos (com foco na lista) | `SPACE` |
| Editar porta(s) (com foco na porta) | dígitos (e `,` no Telnet/AnyPort) |
| Apagar | `DEL` |
| Iniciar listener | `ENTER` |
| Voltar para a tela de rede | `` ` `` |

- Ao trocar de protocolo, a porta padrão é ajustada automaticamente.
- **Telnet** e **AnyPort** aceitam **lista de portas** separadas por vírgula
  (campo exibido como `Ports:`). Defaults:
  - Telnet: `23,80,554,22,443`
  - AnyPort: `21,22,23,80,443,554,3389,8080`
- `ENTER` salva a config (protocolo/porta), sobe o SoftAP, inicia o listener e vai ao Dashboard.

---

## Tela 3 — Dashboard

Operação em tempo real.

```
3/3 LISTENER ACTIVE
AP:Cardputer_AP 192.168.4.1
RTSP:554  Clients:1
SD: OK (/Honeypot)
<área de log OU captura em destaque>
S:save  `:stop/back
```

- **Linha 1/2:** SSID + IP do AP, protocolo:porta(s) e nº de clientes conectados.
- **Status do SD:** verde `SD: OK (/Honeypot)` ou vermelho `SD: MISSING - insert card!`.
- **Área central:**
  - Sem captura → **log** rolante (conexões, respostas 401, eventos).
  - Com captura → bloco vermelho destacando **Esquema, IP, Porta, Usuário e Senha**.
- **`S` (ou `ENTER`)** grava a captura exibida em `/Honeypot/capturas.txt`.
- **`` ` ``** encerra o listener, derruba o AP e volta à tela de Protocolo.

### Gravação manual vs. automática

| Modo | Sem credencial | Com credencial |
|---|---|---|
| HTTP / HTTPS / WebSocket | **auto‑grava** o request completo | exibe na tela; salve com `S` |
| AnyPort | **auto‑grava** toda tentativa (+ exibe) | **auto‑grava** (+ exibe) |
| RTSP / SSH / Telnet | — | exibe na tela; salve com `S` |

---

## Indicação de idioma

A UI é traduzida para **EN/PT/ES**. O idioma vem do `honeypot.conf` (`lang=`) e
pode ser alterado no campo **Lang** da tela de rede. Veja
[CONFIGURACAO.md](CONFIGURACAO.md).
