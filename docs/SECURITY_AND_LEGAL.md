# Security and Ethical / Legal Use

> **Read before operating.** This firmware captures credentials (usernames, passwords,
> hashes, tokens) and stores them **in plain text**. It is a **security research and
> defense** tool (honeypot), not an attack instrument.

---

## Purpose

The Honeypot Cardputer is intended for:

- Studying authentication protocols and credential-stuffing tactics.
- Detecting scans and connection attempts on **your own networks**.
- Training, CTFs, labs and **controlled** demonstrations.
- Defensive research (understanding what attackers send).

---

## Legal limits

Capturing third-party traffic/credentials **without authorization** can violate laws on
interception of communications, data protection and unauthorized access to systems
(e.g. **GDPR** in the EU, **LGPD** in Brazil, **CFAP/CFAA**-style laws elsewhere). You are
**solely responsible** for your use.

**Use it only when ALL of the following are true:**

- ✅ The network/equipment is **yours** or you have **written authorization** from the owner.
- ✅ The people whose data could be captured **consented** or are aware (test scope).
- ✅ The use complies with local laws and your organization's policies.

**Never:**

- ❌ Operate on public networks, or someone else's corporate/third-party networks without permission.
- ❌ Lure victims into connecting (malicious social engineering) outside an authorized pentest.
- ❌ Reuse captured credentials to access accounts/systems.

---

## Technical risks and mitigations

| Risk | Note | Mitigation |
|---|---|---|
| **Sensitive data in plain text** | `capturas.txt` is not encrypted | Store the SD securely; wipe it after the test; encrypt the card on a PC |
| **Self-signed TLS certificate** | HTTPS uses a static embedded cert | Capture only; it provides no real confidentiality |
| **Open AP if password < 8 chars** | Unprotected Wi-Fi | Use a password of 8+ characters |
| **Real SSH/Telnet exposed** | Active auth services | Operate isolated; turn off when done |
| **Data retention** | Logs persist on the SD | Disposal policy: delete `capturas.txt`/`honeypot.conf` after use |
| **Mocked responses** | `mocks.yaml` can imitate real services | Only use realistic mocks within an authorized scope |

---

## Operating best practices

1. Operate in an **isolated** environment (no bridge to the internet/corporate network).
2. Define a written **scope and time window** for the test.
3. **Minimize collection**: capture only what you need and **wipe** it when finished.
4. Document who authorized it and when.
5. Treat the SD card as media containing **sensitive data**.

---

## Disclaimer

This software is provided "as is", without warranty. The authors/contributors are not
liable for misuse, damages or legal violations arising from its operation. By using it,
you assume full responsibility for your use.
