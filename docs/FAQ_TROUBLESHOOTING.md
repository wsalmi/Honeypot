# FAQ e Solução de Problemas

## Compilação

**`error: 'Capture' does not name a type`**
A geração automática de protótipos do Arduino criou o protótipo de uma função que usa
`Capture` antes da definição do `struct`. Garanta que o bloco **I18N** (e qualquer
função que referencie `Capture`) venha **depois** de `struct Capture`. Já está
corrigido no projeto.

**`multiple definition of 'protocols'`**
Conflito de símbolo com o `lwIP` (componente PPP). O array global foi renomeado para
`protocolList`. Não use a variável global `protocols`.

**`MBEDTLS_ERR_NET_SEND_FAILED` / `..._RECV_FAILED` undeclared**
Falta `#include <mbedtls/net_sockets.h>`. Já incluído no `.ino`.

**`text section exceeds available space` / `Sketch too big`**
A partição padrão é pequena. Compile com `PartitionScheme=huge_app` (ver
[COMPILACAO_E_GRAVACAO.md](COMPILACAO_E_GRAVACAO.md)).

**`LibSSH-ESP32` não encontrada / erros de SSH**
Instale `arduino-cli lib install "LibSSH-ESP32"` (versão validada: 5.7.0).

---

## Gravação

**M5Launcher trava ou recusa o `.bin`**
A partição APP do device pode ser menor que o app (~1.4 MB). Grave a **imagem
completa** (`...merged.bin`) com esptool em `0x0` uma vez para aplicar `huge_app`;
depois o launcher volta a aceitar o app‑only.

**A porta serial não aparece**
Entre em modo bootloader: segure **G0** e conecte o USB (ou reset), solte e regrave.
Verifique o cabo (alguns são só de carga) e os drivers USB‑CDC.

**Gravou mas a tela fica preta**
Confirme `setRotation(1)` (paisagem) e que o FQBN é `m5stack_cardputer`. Faça reset.

---

## Cartão SD

**`SD: MISSING - insert card!` no Dashboard**
- Reinsira o cartão (clique).
- Use **FAT32** (≤ 32 GB).
- O leitor usa SPI `SCK=40, MISO=39, MOSI=14, CS=12`; cartões muito rápidos/grandes
  podem falhar — teste outro.
- O firmware **funciona sem SD**, mas não persiste nada.

**`/Honeypot` ou `capturas.txt` não aparecem**
São criados na inicialização do SD e antes da primeira gravação. Se o cartão entrou
depois do boot, reinicie ou reentre na tela que confirma config.

**Configuração não persiste**
`honeypot.conf` só é salvo ao **confirmar** (ENTER) as telas de Rede/Protocolo e se o
SD estiver presente.

---

## Operação / Rede

**Não consigo ver/conectar no Wi‑Fi**
- SSID/gateway corretos? Senha **≥ 8 caracteres** (senão o AP fica aberto, mas alguns
  dispositivos estranham).
- O AP só sobe ao **iniciar o listener** (entrar no Dashboard).

**Conectei mas nada é capturado**
- O cliente precisa falar o **protocolo certo na porta certa**. Ex.: para HTTP, acesse
  `http://192.168.4.1:80/`. Para RTSP, use um player RTSP na 554.
- Muitos clientes só enviam credenciais **após o desafio 401** — repita a tentativa.

**HTTPS dá erro de certificado no cliente**
Esperado: o certificado é **self‑signed**. Aceite o aviso/prossiga para que o
handshake conclua e o request seja capturado.

**UI "congela" por 1–2 s**
- **HTTPS:** handshake TLS é bloqueante (timeout 5 s).
- **SSH:** start gera a host key ED25519 (~1–2 s). Comportamento normal.

**Telnet/AnyPort não abrem todas as portas**
Limite de `MAX_PORTS = 8` (restrição de sockets do lwIP). Portas além disso na lista
são ignoradas. Reduza a lista.

---

## Idioma

**A UI está em inglês e quero PT/ES**
Mude o campo **Lang** na Tela 1 (`SPACE` cicla EN/PT/ES) e confirme, ou edite
`lang=PT` em `/honeypot.conf`. Valor inválido cai para `EN`.

---

## Dados capturados

**O horário das capturas não bate**
`Uptime (ms)` é tempo desde o boot (não há RTC). Anote o horário do boot para
correlacionar.

**Onde ficam os dados?**
`/Honeypot/capturas.txt` (capturas) e `/honeypot.conf` (config), na raiz do SD.
Trate como dados sensíveis — ver [SEGURANCA_E_LEGAL.md](SEGURANCA_E_LEGAL.md).
