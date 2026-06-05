# Segurança e Uso Ético/Legal

> **Leia antes de operar.** Este firmware captura credenciais (usuários, senhas,
> hashes, tokens) e as armazena **em texto puro**. É uma ferramenta de **pesquisa de
> segurança e defesa** (honeypot), não um instrumento de ataque.

---

## Finalidade

O Honeypot Cardputer foi feito para:

- Estudo de protocolos de autenticação e de táticas de credential stuffing.
- Detecção de varreduras e tentativas de conexão em **redes próprias**.
- Treinamento, CTFs, labs e demonstrações **controladas**.
- Pesquisa defensiva (entender o que atacantes enviam).

---

## Limites legais

Capturar tráfego/credenciais de terceiros **sem autorização** pode violar leis de
interceptação de comunicações, proteção de dados e acesso não autorizado a sistemas
(ex.: **LGPD** no Brasil; legislações equivalentes em outros países). Você é o **único
responsável** pelo uso.

**Use somente quando TODAS as condições abaixo forem verdadeiras:**

- ✅ A rede/equipamento é **seu** ou você tem **autorização escrita** do proprietário.
- ✅ As pessoas cujos dados podem ser capturados **consentiram** ou estão cientes (escopo de teste).
- ✅ O uso respeita as leis locais e as políticas da organização.

**Nunca:**

- ❌ Operar em redes públicas, corporativas alheias ou de terceiros sem permissão.
- ❌ Induzir vítimas a se conectarem (engenharia social maliciosa) fora de um pentest autorizado.
- ❌ Reutilizar credenciais capturadas para acessar contas/sistemas.

---

## Riscos técnicos e mitigação

| Risco | Observação | Mitigação |
|---|---|---|
| **Dados sensíveis em texto puro** | `capturas.txt` não é cifrado | Guarde o SD com segurança; apague após o teste; criptografe o cartão no PC |
| **Certificado TLS self‑signed** | HTTPS usa cert estático embutido | Apenas para captura; não oferece confidencialidade real |
| **AP aberto se senha < 8 chars** | Wi‑Fi sem proteção | Use senha ≥ 8 caracteres |
| **SSH/Telnet reais expostos** | Serviços de autenticação ativos | Opere isolado; desligue ao terminar |
| **Retenção de dados** | Logs persistem no SD | Política de descarte: apague `capturas.txt`/`honeypot.conf` após uso |

---

## Boas práticas de operação

1. Opere em ambiente **isolado** (sem ponte para internet/rede corporativa).
2. Defina **escopo e prazo** do teste por escrito.
3. **Minimize a coleta**: capture só o necessário e **apague** ao concluir.
4. Documente quem autorizou e quando.
5. Trate o cartão SD como mídia contendo **dados sensíveis**.

---

## Isenção de responsabilidade

Este software é fornecido "como está", sem garantias. Os autores/contribuidores não
se responsabilizam por uso indevido, danos ou violações legais decorrentes da
operação. Ao utilizar, você assume integralmente a responsabilidade pelo uso.
