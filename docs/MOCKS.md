# Mocked Responses (`mocks.conf`)

Mocks let the honeypot answer like a **real service** on specific routes instead of
always returning the default `401`/login challenge. This is useful to fingerprint
clients, lure scanners deeper, or replay a service you captured earlier.

The configuration format **mirrors the blocks written to `captures.txt`**, so you can
copy a captured request and turn it into a canned response with minimal editing.

- **File:** `/Honeypot/mocks.conf` on the SD card.
- **Applies to:** HTTP and HTTPS (the format is ready for other protocols in the future).
- **Loaded:** at boot and again every time you start a listener (Protocol → `ENTER`), so
  you can edit the file, go back (`` ` ``) and start again to reload.
- **Capacity:** up to **12 mocks** (`MAX_MOCKS`).
- A ready sample is provided in [`examples/mocks.conf`](../examples/mocks.conf).

---

## Block format

Blocks are separated by a line of `====` (the same separator used in `captures.txt`).
Each block is a set of `Key : Value` lines plus optional multi-line `HEADERS` and
`PAYLOAD` sections introduced by a `----` separator.

```yaml
============================================================
Protocolo   : HTTP
Path        : /echo
Method      : GET
Status      : 200 OK
------------------ HEADERS ---------------------------------
Content-Type: application/json
Server: nginx
------------------ PAYLOAD ---------------------------------
{"message":"echo","ok":true}
------------------------------------------------------------
============================================================
```

### Fields

| Field | Required | Default | Description |
|---|:---:|---|---|
| `Protocolo` (or `Protocol`) | ✅ | — | `HTTP` or `HTTPS` |
| `Path` | ✅ | — | Route to match, e.g. `/echo`. Use `*` as a catch-all |
| `Method` (or `Metodo`) | — | any | `GET`, `POST`, ... Empty matches any method |
| `Status` | — | `200 OK` | Status line text after `HTTP/1.1 ` |
| `HEADERS` section | — | — | Response headers, one per line |
| `PAYLOAD` section | — | empty | Response body, verbatim |

Notes:
- Surrounding double quotes are stripped: `Path : "/echo"` ≡ `Path : /echo`.
- Keys are case-insensitive. Lines starting with `#` and blank lines are ignored
  (outside the PAYLOAD section).
- `Content-Length` and `Connection: close` are added automatically **only if** you do
  not provide them yourself.

### Short one-line form

`Headers` and `Payload` can also be given inline for simple cases:

```yaml
============================================================
Protocolo   : HTTPS
Path        : /api/health
Headers     : Content-Type: application/json
Payload     : {"status":"healthy"}
------------------------------------------------------------
============================================================
```

---

## Matching rules

For each incoming HTTP/HTTPS request the engine:

1. Parses the request line into **method** and **path** (query string is stripped).
2. Walks the mock list in order and returns the **first** mock where:
   - `Protocolo` equals the active protocol (`HTTP` vs `HTTPS`, case-insensitive), **and**
   - `Method` is empty or equals the request method, **and**
   - `Path` equals the request path **or** is `*`.

If a mock matches, its response is sent. Otherwise the default behavior applies
(`401` challenge, or `200 OK` after a captured credential).

> **Credentials are still captured and logged** even when a mock responds — the mock
> only changes what the client receives.

### Ordering tips

- Put **specific routes first** and a `*` catch-all **last**.
- HTTPS needs `Protocolo: HTTPS`; an `HTTP` mock will not match an HTTPS request.

---

## Examples

### Fake JSON API endpoint

```yaml
============================================================
Protocolo   : HTTP
Path        : /api/login
Method      : POST
Status      : 200 OK
------------------ HEADERS ---------------------------------
Content-Type: application/json
------------------ PAYLOAD ---------------------------------
{"token":"eyJhbGciOiJIUzI1NiJ9.fake","expires_in":3600}
------------------------------------------------------------
============================================================
```

### Redirect

```yaml
============================================================
Protocolo   : HTTP
Path        : /
Status      : 302 Found
------------------ HEADERS ---------------------------------
Location: /login
------------------ PAYLOAD ---------------------------------
------------------------------------------------------------
============================================================
```

### Catch-all banner

```yaml
============================================================
Protocolo   : HTTP
Path        : *
Status      : 200 OK
------------------ HEADERS ---------------------------------
Server: lighttpd/1.4.59
Content-Type: text/plain
------------------ PAYLOAD ---------------------------------
service ready
------------------------------------------------------------
============================================================
```

---

## Limitations

- Only HTTP/HTTPS responses are mocked today.
- No templating/variables — responses are static text.
- The full set of mocks is held in RAM as `String`s; keep payloads modest (a few KB
  each) to stay within ESP32 memory.
- Headers you provide are sent verbatim; if you set a `Content-Length` it is **not**
  recalculated, so make sure it matches your payload.
