/*
 * ============================================================================
 *  HONEYPOT PORTATIL MULTIPROTOCOLO (Credential Listener)
 *  Plataforma: M5Stack Cardputer (ESP32-S3)
 *  IDE: Arduino
 * ----------------------------------------------------------------------------
 *  OBJETIVO:
 *    Levantar um Wi-Fi SoftAP e um Listener de protocolo (Etapa 1: RTSP) que
 *    exige autenticacao. Ao receber tentativas de conexao, extrai as
 *    credenciais (usuario, senha, hashes, tokens), exibe na tela e permite
 *    salvar em texto puro no cartao MicroSD.
 *
 *  AVISO LEGAL / ETICO:
 *    Ferramenta de PESQUISA e DEFESA (honeypot). Use SOMENTE em redes e
 *    equipamentos proprios ou com autorizacao explicita. O uso indevido para
 *    capturar credenciais de terceiros e ilegal.
 *
 *  ARQUITETURA (modular):
 *    - Configuracao global e estruturas .............. (este bloco)
 *    - Funcoes utilitarias (rede / DHCP / base64) ..... [UTILS]
 *    - Funcoes do cartao SD (init / gravacao) ......... [SD]
 *    - Listener RTSP (servidor TCP porta 554) ......... [RTSP]
 *    - Interface grafica (drawUI) ..................... [UI]
 *    - Leitura do teclado (handleKeyboard) ............ [KEYBOARD]
 *    - setup() / loop() ............................... [CORE]
 *
 *  ESTRATEGIA DE EXPANSAO:
 *    Os demais protocolos (HTTP, WebSocket, HTTPS, SSH, Telnet) ja possuem
 *    espaco reservado no menu e ganchos (stubs) prontos para implementacao
 *    nas proximas etapas. NAO implementados nesta versao.
 * ============================================================================
 */

#include <M5Cardputer.h>   // Tela, teclado e perifericos do Cardputer
#include <WiFi.h>          // Modo SoftAP e servidor TCP (WiFiServer/WiFiClient)
#include <FS.h>            // Camada de sistema de arquivos
#include <SD.h>            // Acesso ao cartao MicroSD
#include <SPI.h>           // Barramento SPI usado pelo leitor de SD

// --- Criptografia (mbedTLS): SHA1 para WebSocket e TLS para HTTPS ------------
#include <mbedtls/sha1.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/pk.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <lwip/sockets.h>  // send/recv/fcntl no socket cru (BIO do TLS)

// --- LibSSH-ESP32: servidor SSH para o honeypot Telnet/SSH ------------------
#include "libssh_esp32.h"
#include <libssh/libssh.h>
#include <libssh/server.h>

// ----------------------------------------------------------------------------
// [PINOS] Mapeamento do leitor MicroSD do M5Cardputer (barramento SPI)
// ----------------------------------------------------------------------------
#define SD_SCK   40
#define SD_MISO  39
#define SD_MOSI  14
#define SD_CS    12

// ----------------------------------------------------------------------------
// [TELA] Dimensoes uteis (Cardputer em paisagem = 240x135)
// ----------------------------------------------------------------------------
#define SCR_W 240
#define SCR_H 135

// ----------------------------------------------------------------------------
// [ESTADO] Maquina de estados das telas do aplicativo
// ----------------------------------------------------------------------------
enum AppScreen {
  SCREEN_NETWORK,    // Tela 1: configuracao de rede (SoftAP)
  SCREEN_PROTOCOL,   // Tela 2: selecao de protocolo + porta
  SCREEN_DASHBOARD   // Tela 3: dashboard do listener em execucao
};
AppScreen currentScreen = SCREEN_NETWORK;

// ----------------------------------------------------------------------------
// [PROTOCOLOS] Catalogo de protocolos. Apenas RTSP esta ativo na Etapa 1.
// ----------------------------------------------------------------------------
enum ProtocolId {
  PROTO_RTSP = 0,
  PROTO_HTTP,
  PROTO_WS,
  PROTO_HTTPS,
  PROTO_SSH,
  PROTO_TELNET,
  PROTO_ANY,        // "AnyPort": escuta varias portas e registra a requisitada
  PROTO_COUNT
};

struct ProtocolInfo {
  const char* name;     // Nome exibido no menu
  bool        enabled;  // true = funcional nesta etapa
  uint16_t    defPort;  // Porta padrao sugerida
};

// Catalogo fixo. "enabled=false" exibe o item como "Brevemente".
ProtocolInfo protocolList[PROTO_COUNT] = {
  { "RTSP",      true,  554 },
  { "HTTP",      true,  80  },
  { "WebSocket", true,  81  },
  { "HTTPS",     true,  443 },
  { "SSH",       true,  22  },
  { "Telnet",    true,  23  },
  { "AnyPort",   true,  0   }   // porta 0 = usa lista CSV de portas
};

// Listas de portas padrao (CSV) para os protocolos multi-porta.
static const char* TELNET_DEFAULT_PORTS = "23,80,554,22,443";
static const char* ANYPORT_DEFAULT_PORTS = "21,22,23,80,443,554,3389,8080";

int selectedProtocol = PROTO_RTSP;  // Protocolo destacado no menu

// ----------------------------------------------------------------------------
// [CONFIG REDE] Campos editaveis da Tela 1 (com valores padrao)
// ----------------------------------------------------------------------------
String cfgSSID    = "Cardputer_AP";
String cfgPass    = "12345678";
String cfgGateway = "192.168.4.1";
String cfgPort    = "554";           // Porta do listener (string para edicao)

// Range DHCP sugerido (somente exibicao; calculado a partir do Gateway)
String dhcpStart = "192.168.4.2";
String dhcpEnd   = "192.168.4.50";

// ----------------------------------------------------------------------------
// [MODO DE REDE] AP (cria SoftAP) ou STA (conecta numa rede Wi-Fi existente)
// ----------------------------------------------------------------------------
enum NetMode { NET_AP = 0, NET_STA };
int netMode = NET_AP;

// Credenciais da rede Wi-Fi alvo (modo STA / cliente).
String cfgStaSSID = "";
String cfgStaPass = "";

// Modo de obtencao de IP no STA: DHCP (automatico) ou IP fixo.
enum IpMode { IP_DHCP = 0, IP_STATIC };
int ipMode = IP_DHCP;

// Parametros usados apenas quando ipMode == IP_STATIC.
String cfgStaIP   = "192.168.1.50";
String cfgStaGW   = "192.168.1.1";
String cfgStaMask = "255.255.255.0";
String cfgStaDNS  = "8.8.8.8";

// Estado da conexao STA (para exibicao no dashboard).
bool   staConnected = false;
String staIP        = "";

// ----------------------------------------------------------------------------
// [TELA 1] IDs logicos dos campos. A lista de campos visiveis muda conforme
// o modo de rede (AP/STA) e o modo de IP (DHCP/fixo), por isso e construida
// dinamicamente (ver buildNetFields) em vez de usar indices fixos.
// ----------------------------------------------------------------------------
enum NetFieldId {
  NFI_MODE,       // alterna AP <-> STA
  NFI_AP_SSID,    // SSID do SoftAP
  NFI_AP_PASS,    // senha do SoftAP
  NFI_AP_GW,      // gateway/IP do SoftAP
  NFI_STA_SSID,   // SSID da rede alvo (STA)
  NFI_STA_PASS,   // senha da rede alvo (STA)
  NFI_IPMODE,     // alterna DHCP <-> IP fixo
  NFI_STA_IP,     // IP fixo do device
  NFI_STA_GW,     // gateway (IP fixo)
  NFI_STA_MASK,   // mascara de sub-rede (IP fixo)
  NFI_STA_DNS,    // DNS (IP fixo)
  NFI_LANG        // idioma da UI
};

// ----------------------------------------------------------------------------
// [CAPTURA] Estrutura que guarda a ultima credencial capturada
// ----------------------------------------------------------------------------
struct Capture {
  bool          valid    = false;  // Existe captura para exibir/salvar?
  bool          saved    = false;  // Ja foi gravada no SD?
  unsigned long uptime   = 0;      // Uptime (ms) no momento da captura
  String        protocol = "";     // Protocolo (ex.: "RTSP")
  String        clientIP = "";     // IP do cliente atacante
  String        scheme   = "";     // "Basic" ou "Digest"
  String        rawAuth  = "";     // Cabecalho Authorization bruto
  String        decoded  = "";     // user:pass decodificado (Basic)
  String        username = "";     // Usuario extraido
  String        password = "";     // Senha extraida (Basic)
  String        rawRequest = "";   // Requisicao/handshake completo (cabecalhos + corpo)
  String        port     = "";     // Porta de destino requisitada pelo cliente
};
Capture lastCapture;

// ----------------------------------------------------------------------------
// [MOCKS] Respostas "mockadas" carregadas de /Honeypot/mocks.conf
// ----------------------------------------------------------------------------
//  Permitem que o honeypot responda como um servico real em rotas especificas.
//  O formato dos blocos espelha captures.txt para facilitar replicar uma
//  resposta a partir de um request capturado. Atualmente aplicado a HTTP/HTTPS.
// ----------------------------------------------------------------------------
#define MAX_MOCKS 12
struct Mock {
  String protocol;   // "HTTP" / "HTTPS"
  String path;       // "/echo" (use "*" como curinga para qualquer rota)
  String method;     // opcional: "GET"/"POST" ("" = qualquer metodo)
  String status;     // ex.: "200 OK" (vazio => "200 OK")
  String headers;    // linhas de cabecalho de resposta (separadas por '\n')
  String payload;    // corpo da resposta
};
Mock mocks[MAX_MOCKS];
int  mockCount = 0;

// ----------------------------------------------------------------------------
// [I18N] Idioma da UI. Padrao EN (assumido quando nada e informado no .conf).
// ----------------------------------------------------------------------------
enum Lang { LANG_EN = 0, LANG_PT, LANG_ES, LANG_COUNT };
int uiLang = LANG_EN;

// Identificadores de cada texto traduzivel da interface.
enum TextID {
  T_NET_TITLE, T_SSID, T_PASS, T_GW, T_LANG, T_DHCP, T_DHCP_NOTE, T_HINT_NET,
  T_PROTO_TITLE, T_ANYPORT, T_SOON, T_PORTS, T_PORT, T_HINT_PROTO,
  T_DASH_TITLE, T_CLIENTS, T_SD_OK, T_SD_MISSING, T_CAPTURE, T_SAVED,
  T_SAVE_PROMPT, T_HINT_DASH,
  // Novos textos (modo STA / IP fixo). Sempre acrescentar ANTES de TXT_COUNT
  // e na MESMA ordem ao final de cada linha da tabela TR.
  T_MODE, T_STA_SSID, T_STA_PASS, T_IPMODE, T_IP, T_MASK, T_DNS,
  T_CONNECTING, T_STA_OK, T_STA_FAIL,
  TXT_COUNT
};

// Tabela de traducoes [idioma][texto]. Ordem: EN, PT, ES.
static const char* const TR[LANG_COUNT][TXT_COUNT] = {
  { // ---- EN (padrao) ----
    "1/3 NETWORK (AP)", "SSID: ", "Pass: ", "GW:   ", "Lang: ", "DHCP: ",
    "(DHCP auto from Gateway)", "TAB:fld SPACE:opt ENTER:ok",
    "2/3 PROTOCOL", "[*] AnyPort (any port)", " (Soon)", "Ports: ", "Port: ",
    "TAB:focus SPACE:next ENTER:start `:back",
    "3/3 LISTENER ACTIVE", "Clients:", "SD: OK (/Honeypot)",
    "SD: MISSING - insert card!", "!! CAPTURE (", "[Saved to SD]",
    "[S=Save to SD]", "S:save  `:stop/back",
    "Mode: ", "WiFi: ", "Pass: ", "IP:   ", "IPv4: ", "Mask: ", "DNS:  ",
    "Connecting to WiFi...", "WiFi connected: ", "WiFi FAILED!"
  },
  { // ---- PT ----
    "1/3 REDE (AP)", "SSID: ", "Senha:", "GW:   ", "Idiom:", "DHCP: ",
    "(DHCP auto pelo Gateway)", "TAB:campo SPACE:opc ENTER:ok",
    "2/3 PROTOCOLO", "[*] AnyPort (qualquer porta)", " (Brevemente)", "Portas: ", "Porta: ",
    "TAB:foco SPACE:troca ENTER:iniciar `:voltar",
    "3/3 LISTENER ATIVO", "Clientes:", "SD: OK (/Honeypot)",
    "SD: AUSENTE - insira o cartao!", "!! CAPTURA (", "[Salvo no SD]",
    "[S=Salvar no SD]", "S:salvar  `:parar/voltar",
    "Modo: ", "WiFi: ", "Senha:", "IP:   ", "IPv4: ", "Mask: ", "DNS:  ",
    "Conectando ao WiFi...", "WiFi conectado: ", "WiFi FALHOU!"
  },
  { // ---- ES ----
    "1/3 RED (AP)", "SSID: ", "Clave:", "GW:   ", "Idiom:", "DHCP: ",
    "(DHCP auto del Gateway)", "TAB:campo SPACE:opc ENTER:ok",
    "2/3 PROTOCOLO", "[*] AnyPort (cualquier puerto)", " (Pronto)", "Puertos: ", "Puerto: ",
    "TAB:foco SPACE:cambia ENTER:iniciar `:volver",
    "3/3 LISTENER ACTIVO", "Clientes:", "SD: OK (/Honeypot)",
    "SD: AUSENTE - inserta SD!", "!! CAPTURA (", "[Guardado en SD]",
    "[S=Guardar en SD]", "S:guardar  `:parar/volver",
    "Modo: ", "WiFi: ", "Clave:", "IP:   ", "IPv4: ", "Mask: ", "DNS:  ",
    "Conectando al WiFi...", "WiFi conectado: ", "WiFi FALLO!"
  }
};

// Retorna o texto traduzido para o idioma atual.
const char* T(TextID id) { return TR[uiLang][id]; }

// Nome curto do idioma (para exibicao e gravacao no .conf).
const char* langName(int l) {
  static const char* n[LANG_COUNT] = { "EN", "PT", "ES" };
  return (l >= 0 && l < LANG_COUNT) ? n[l] : "EN";
}

// Caminhos no cartao SD.
#define DIR_HONEYPOT  "/Honeypot"
#define PATH_CAPTURES "/Honeypot/captures.txt"
#define PATH_CONFIG   "/honeypot.conf"
#define PATH_MOCKS    "/Honeypot/mocks.conf"

// ----------------------------------------------------------------------------
// [SD] Estado do cartao MicroSD
// ----------------------------------------------------------------------------
bool      sdReady = false;       // Cartao montado com sucesso?
SPIClass  sdSPI(HSPI);           // Instancia SPI dedicada ao SD

// ----------------------------------------------------------------------------
// [LISTENER] Servidor TCP e cliente ativo (honeypot lida com 1 cliente por vez)
// Compartilhado entre os protocolos, ja que apenas um roda por vez.
// ----------------------------------------------------------------------------
WiFiServer* listenerServer = nullptr;  // Alocado dinamicamente ao iniciar
WiFiClient  listenerClient;            // Cliente atualmente conectado
bool        listenerRunning = false;
int         runningProtocol = -1;      // Protocolo realmente em execucao
uint16_t    activePort = 0;            // Porta de destino da conexao atual

// ----------------------------------------------------------------------------
// [MULTI-PORTA] Varios WiFiServer simultaneos (Telnet em lista + AnyPort).
// Limitado pelo numero de sockets do lwIP (CONFIG_LWIP_MAX_SOCKETS=16).
// ----------------------------------------------------------------------------
#define MAX_PORTS 8
WiFiServer* mServers[MAX_PORTS] = { nullptr };
uint16_t    mPorts[MAX_PORTS];
int         mCount = 0;

// ----------------------------------------------------------------------------
// [TLS] Certificado self-signed embutido (usado pelo listener HTTPS).
// Gerado com OpenSSL (RSA 2048, CN=192.168.4.1). Apenas para o honeypot.
// ----------------------------------------------------------------------------
static const char TLS_CERT_PEM[] =
"-----BEGIN CERTIFICATE-----\n"
"MIIDfTCCAmWgAwIBAgIUZX7ofhCzLnzy/4Yv3YflAtTcU0UwDQYJKoZIhvcNAQEL\n"
"BQAwTjELMAkGA1UEBhMCVVMxCzAJBgNVBAgMAk5BMQswCQYDVQQHDAJOQTEPMA0G\n"
"A1UECgwGRGV2aWNlMRQwEgYDVQQDDAsxOTIuMTY4LjQuMTAeFw0yNjA2MDUyMTEy\n"
"MTZaFw0zNjA2MDIyMTEyMTZaME4xCzAJBgNVBAYTAlVTMQswCQYDVQQIDAJOQTEL\n"
"MAkGA1UEBwwCTkExDzANBgNVBAoMBkRldmljZTEUMBIGA1UEAwwLMTkyLjE2OC40\n"
"LjEwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDM44qPBWgWV7g4MvTr\n"
"2ThVzSFHyRDU9Wj5MAhl6JI7nAkONAAihrUcM28cMYZgv1dY9/L6qmz7xa2qAjDo\n"
"tdSN0mf6q+dgLw2078Wd5iiEQa/ihkOAmfmIEoGyOMPX3hHUy9Yzjg5edFdgiIWh\n"
"wgYOieGHKffqI6ialoTqjXPniVuNfRXxzcK1hOytunE7JJG+alr6P/qhFDDdk4rR\n"
"tytK9foFVEOH+mUBMk2epDX+1/0jWfLtRK4Q8mb6Svn/9kkQBbcwRPWgyqc6wezf\n"
"ma+MSvL73BoUnIW3FTiAniRViTQ147PqBXDP4b8TXprEzpdYv6RgHf/vwlp5pXBl\n"
"cX61AgMBAAGjUzBRMB0GA1UdDgQWBBTYcHhQ+lvuFGDFJL9jnBtoRs2ZxTAfBgNV\n"
"HSMEGDAWgBTYcHhQ+lvuFGDFJL9jnBtoRs2ZxTAPBgNVHRMBAf8EBTADAQH/MA0G\n"
"CSqGSIb3DQEBCwUAA4IBAQC15r0qNm7Rvo3wtPXvIPxOz8TZhz7ZRsLVMISnkaMr\n"
"RQ7e2eQKFJsPsyXrTItXEA69AB5tQfM0xI72R8CX1A/ud/Xg824HHcEPVoVRwJLK\n"
"BaIrxHzNL6NgRH+EqP7nrBHXNO7ifeve4QE7Is6G1fij0awLcFvRuDdAqMIjD3Y2\n"
"IsPRW8//nm9nm9TKQ3kZvsOUcUhtHte+iZZyIoIyGfmB5adQMN28zEvC7tcy6PBU\n"
"y+qIkxW2hvw6AazZeKZGeZ57pWG3hoHCwojbrhmk3tTBHIt/IvIQCUKj0QVNP1NG\n"
"XRBHYnbG8j4cdlEpNLkdG4405X4wSDypxkffRmCidvAK\n"
"-----END CERTIFICATE-----\n";

static const char TLS_KEY_PEM[] =
"-----BEGIN PRIVATE KEY-----\n"
"MIIEvwIBADANBgkqhkiG9w0BAQEFAASCBKkwggSlAgEAAoIBAQDM44qPBWgWV7g4\n"
"MvTr2ThVzSFHyRDU9Wj5MAhl6JI7nAkONAAihrUcM28cMYZgv1dY9/L6qmz7xa2q\n"
"AjDotdSN0mf6q+dgLw2078Wd5iiEQa/ihkOAmfmIEoGyOMPX3hHUy9Yzjg5edFdg\n"
"iIWhwgYOieGHKffqI6ialoTqjXPniVuNfRXxzcK1hOytunE7JJG+alr6P/qhFDDd\n"
"k4rRtytK9foFVEOH+mUBMk2epDX+1/0jWfLtRK4Q8mb6Svn/9kkQBbcwRPWgyqc6\n"
"wezfma+MSvL73BoUnIW3FTiAniRViTQ147PqBXDP4b8TXprEzpdYv6RgHf/vwlp5\n"
"pXBlcX61AgMBAAECggEABHwUi9Xf9eE8qIpA/yqVh5dCW7pkcmzeu9mXzXc+QCzF\n"
"q/hqalcNfs0HaRQSb2qwxENFH8R8NzSX/QkoPefA+8u3t+5sVZgiEixPZInlqCNx\n"
"8KDkuFtmcVqKWTbR3pc/R6ugiCdbXCjqwrOqTSScklPlSlqaURcvuRaDWUj4WQCI\n"
"HFDORasKJ33FjsobtdZagiHtrO3IkSdkCnGdTbUNj1LKKUNrh6h/cu3nllxd7QQ3\n"
"CRwLJug1dCJsx+zq+9Y80aHQibta2ZlUw3VhsT1OT/oKDmHoBsW0s/7KF4xPbOAz\n"
"aKu3FLHP5B91KCfxnh5UVx0FWnDevp7RQ+7x9mopUQKBgQD8RHVSJB/fe1P1rren\n"
"h0Xyyrb2owDKZyQiI33OS9LfwY0IObrLN81ZLzM+K4YV9c+M2MCGL0sdce7ttU8U\n"
"YCsnGvTz6glF2QaFeHjQb1PfJGrIpCThZV7/ZNHZaj+zT3WSc1RUGKdHUSw/178t\n"
"YNasEdz8Lf/+P7SxSLg6Ue+kXQKBgQDP658sB0QXxy/5e9BIr6oXl84x85WnF2nS\n"
"QjjCcamIxTh+26V2sW5usyYj1f4KX4+F6pL0HML7MHrJ9bZnOr74OJaqjKeM/S6y\n"
"WTyAtgz3K5U04r4E5kDreM/NrAZJjQ8HxcAMflBnyfTjr2zJBK45AZQkDavwHHTU\n"
"sMFUK+8eOQKBgQDha0LyzXj1uDyEM0XFG6mzlNT9exa/xn6RSummKDcc3tVpXjy+\n"
"TvTeFsFRco70nJyEHUOcJDKY8zAvlW4+pNiqrvnn41+53H5pUgeTKYfmw6Hv/E1A\n"
"Y9cJnEuwXbLiRcSnwwq9wvHnVm+V9PHOWNQ7GhM//NLdnIuYR4ToCEN9uQKBgQCl\n"
"ou5l09ACJVNpq6INFawqKWxBTOyudS9/KfQvqv7FD2BnZzGUsdro410B9Wrw9pnO\n"
"tEWnpPYLx945374U1K7n7aTRb0XXQqcdu4tAekcv7Q9rVyrLmmajb9YT4fQMSgxs\n"
"Q7Qv/7ysQi4N6GWAanMkxMYwRpfvq6vC+KC7HljauQKBgQCsrhOqKKC76V5ci8cR\n"
"so9g7rDHaUZFCRqfMBHxPT3qBXREox8EOi1zJ6MNr3BJi+GCXLJPDIsUUkLwVqxF\n"
"tGvRETCf7Qz7qSoVa6IR78Y6gl97AuANoLoQB09twS50GvWG5uDA9Q9+cn0k5YxG\n"
"qxESJ13RLbCcyDvdRfu6JfkTgQ==\n"
"-----END PRIVATE KEY-----\n";

// Contexto TLS global (reaproveitado entre conexoes HTTPS).
static mbedtls_x509_crt       tlsCert;
static mbedtls_pk_context     tlsKey;
static mbedtls_entropy_context  tlsEntropy;
static mbedtls_ctr_drbg_context tlsDrbg;
static mbedtls_ssl_config     tlsConf;
static bool tlsReady = false;

// ----------------------------------------------------------------------------
// [TELNET] Estado da sessao (cooperativo, 1 cliente por vez).
// ----------------------------------------------------------------------------
enum TelnetState { TN_USER, TN_PASS };
TelnetState telnetState = TN_USER;
String      telnetUser  = "";
String      telnetLine  = "";
bool        telnetActive = false;   // ha uma sessao Telnet em andamento?

// ----------------------------------------------------------------------------
// [SSH] Servidor em task dedicada (libssh e bloqueante).
// A captura e passada para a thread de UI via flag + buffers.
// ----------------------------------------------------------------------------
volatile bool sshShouldRun  = false;
volatile bool sshHasCapture = false;
TaskHandle_t  sshTaskHandle = NULL;
ssh_bind      sshBindHandle = NULL;
int           sshPort       = 22;
String        sshCapUser = "", sshCapPass = "", sshCapIP = "";

// ----------------------------------------------------------------------------
// [PROTOTIPOS] Declaracoes antecipadas usadas antes da definicao.
// ----------------------------------------------------------------------------
bool initTLS();
void freeTLS();
void telnetReset();
void startSshTask(uint16_t port);
void stopSshTask();
void startMultiServers(const String& csv);
void stopMultiServers();

// ----------------------------------------------------------------------------
// [LOG] Buffer circular simples para a area de log do dashboard
// ----------------------------------------------------------------------------
#define LOG_LINES 6
String logBuffer[LOG_LINES];
int    logHead = 0;

// Flag para forcar redesenho da tela (evita "piscar" desnecessario)
bool   needRedraw = true;

// >>> As secoes [UTILS], [SD], [RTSP], [UI], [KEYBOARD] e [CORE] sao
// >>> adicionadas abaixo deste ponto.
// ============================================================================
//  [UTILS] Funcoes utilitarias: log, calculo de DHCP, base64 e parsing
// ============================================================================

// Adiciona uma linha ao buffer circular de log e pede redesenho.
void logLine(const String& msg) {
  logBuffer[logHead] = msg;
  logHead = (logHead + 1) % LOG_LINES;
  needRedraw = true;
}

// Retorna a string de log na posicao logica (0 = mais antiga visivel).
String logAt(int idx) {
  int pos = (logHead + idx) % LOG_LINES;
  return logBuffer[pos];
}

/*
 * Calcula um range DHCP sugerido a partir do IP de Gateway.
 * Ex.: Gateway 192.168.10.1  ->  inicio 192.168.10.2 / fim 192.168.10.50
 * Mantem os 3 primeiros octetos (rede /24) e fixa o ultimo octeto.
 * O resultado e apenas informativo/exibido; o servidor DHCP do SoftAP do
 * ESP32 distribui enderecos automaticamente a partir do IP do AP.
 */
void updateDhcpRange() {
  IPAddress gw;
  if (!gw.fromString(cfgGateway)) {
    // Gateway invalido: limpa sugestao
    dhcpStart = "?";
    dhcpEnd   = "?";
    return;
  }
  dhcpStart = String(gw[0]) + "." + gw[1] + "." + gw[2] + ".2";
  dhcpEnd   = String(gw[0]) + "." + gw[1] + "." + gw[2] + ".50";
}

// Tabela de decodificacao base64 -> retorna valor 0..63 ou 255 se invalido.
static uint8_t b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return 255;
}

// Decodifica uma string base64 (usada para Authorization: Basic).
String base64Decode(const String& in) {
  String out;
  int     val = 0, bits = -8;
  for (size_t i = 0; i < in.length(); i++) {
    uint8_t d = b64val(in[i]);
    if (d == 255) continue;            // ignora '=' e caracteres invalidos
    val = (val << 6) | d;
    bits += 6;
    if (bits >= 0) {
      out += char((val >> bits) & 0xFF);
      bits -= 8;
    }
  }
  return out;
}

// Codifica bytes em base64 (usado no handshake WebSocket).
String base64Encode(const uint8_t* data, size_t len) {
  static const char* tbl =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String out;
  int i = 0;
  while (i < (int)len) {
    uint32_t n = data[i++] << 16;
    int rem = 1;
    if (i < (int)len) { n |= data[i++] << 8; rem++; }
    if (i < (int)len) { n |= data[i++];      rem++; }
    out += tbl[(n >> 18) & 63];
    out += tbl[(n >> 12) & 63];
    out += (rem > 1) ? tbl[(n >> 6) & 63] : '=';
    out += (rem > 2) ? tbl[n & 63]        : '=';
  }
  return out;
}

// Calcula a chave Sec-WebSocket-Accept a partir da Sec-WebSocket-Key.
String wsAcceptKey(const String& key) {
  String concat = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";  // GUID RFC6455
  uint8_t hash[20];
  mbedtls_sha1((const unsigned char*)concat.c_str(), concat.length(), hash);
  return base64Encode(hash, 20);
}

/*
 * Extrai o valor de um campo no formato chave="valor" (usado em Digest).
 * Retorna string vazia se a chave nao existir.
 */
String extractQuoted(const String& src, const String& key) {
  String needle = key + "=\"";
  int s = src.indexOf(needle);
  if (s < 0) return "";
  s += needle.length();
  int e = src.indexOf('"', s);
  if (e < 0) return "";
  return src.substring(s, e);
}

// Extrai o numero de sequencia CSeq de uma requisicao RTSP (default 1).
int extractCSeq(const String& req) {
  int s = req.indexOf("CSeq:");
  if (s < 0) s = req.indexOf("Cseq:");
  if (s < 0) return 1;
  s += 5;
  while (s < (int)req.length() && req[s] == ' ') s++;
  int e = s;
  while (e < (int)req.length() && isDigit(req[e])) e++;
  if (e == s) return 1;
  return req.substring(s, e).toInt();
}

// ============================================================================
//  [SD] Inicializacao e gravacao no cartao MicroSD
// ============================================================================

/*
 * Tenta montar o cartao MicroSD usando o barramento SPI do Cardputer.
 * Atualiza a flag global sdReady. Pode ser chamada novamente para "re-tentar"
 * caso o usuario insira o cartao depois (ex.: ao tentar salvar).
 */
bool initSD() {
  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  // Frequencia conservadora (25 MHz) para maior compatibilidade de cartoes.
  sdReady = SD.begin(SD_CS, sdSPI, 25000000);
  // Garante a pasta de capturas quando o cartao estiver disponivel.
  if (sdReady && !SD.exists(DIR_HONEYPOT)) SD.mkdir(DIR_HONEYPOT);
  return sdReady;
}

/*
 * Grava a captura atual em /Honeypot/captures.txt no formato texto puro.
 * Cria a pasta e um cabecalho na primeira vez. Retorna true em caso de sucesso.
 */
bool saveCaptureToSD(const Capture& c) {
  // Se o cartao nao estava pronto, tenta montar novamente (insercao tardia).
  if (!sdReady) {
    if (!initSD()) return false;
  }
  if (!SD.exists(DIR_HONEYPOT)) SD.mkdir(DIR_HONEYPOT);

  bool isNew = !SD.exists(PATH_CAPTURES);

  File f = SD.open(PATH_CAPTURES, FILE_APPEND);
  if (!f) {
    sdReady = false;  // provavel remocao do cartao
    return false;
  }

  if (isNew) {
    f.println("############################################################");
    f.println("#  HONEYPOT CARDPUTER - CAPTURAS DE CREDENCIAIS (Plain Text)");
    f.println("#  Uso restrito a pesquisa/defesa autorizada.");
    f.println("############################################################");
    f.println();
  }

  f.println("============================================================");
  f.printf ("Uptime (ms) : %lu\n", c.uptime);
  f.printf ("Protocolo   : %s\n", c.protocol.c_str());
  if (c.port.length()) f.printf("Porta Dest. : %s\n", c.port.c_str());
  f.printf ("IP Cliente  : %s\n", c.clientIP.c_str());
  f.printf ("Esquema     : %s\n", c.scheme.c_str());
  f.printf ("Auth Bruto  : %s\n", c.rawAuth.c_str());
  if (c.decoded.length())  f.printf("Decodificado: %s\n", c.decoded.c_str());
  if (c.username.length()) f.printf("Usuario     : %s\n", c.username.c_str());
  if (c.password.length()) f.printf("Senha       : %s\n", c.password.c_str());
  // Request/handshake completo capturado (cabecalhos + corpo).
  if (c.rawRequest.length()) {
    f.println("------------------ REQUEST COMPLETO ------------------------");
    f.print(c.rawRequest);
    if (!c.rawRequest.endsWith("\n")) f.println();
    f.println("------------------------------------------------------------");
  }
  f.println("============================================================");
  f.println();
  f.close();
  return true;
}

// ----------------------------------------------------------------------------
//  [CONFIG] Persistencia das configuracoes em /honeypot.conf (key=value).
// ----------------------------------------------------------------------------

// Converte o nome do idioma ("EN"/"PT"/"ES") para o indice correspondente.
int langFromName(const String& s) {
  String u = s; u.trim(); u.toUpperCase();
  for (int i = 0; i < LANG_COUNT; i++) if (u == langName(i)) return i;
  return LANG_EN;                               // padrao quando desconhecido
}

// Aplica um par chave=valor lido do arquivo de configuracao.
void applyConfigPair(String key, String val) {
  key.trim(); val.trim();
  if      (key == "lang")     uiLang = langFromName(val);
  else if (key == "ssid")     cfgSSID = val;
  else if (key == "pass")     cfgPass = val;
  else if (key == "gateway")  { cfgGateway = val; updateDhcpRange(); }
  else if (key == "port")     cfgPort = val;
  else if (key == "netmode")  netMode = val.equalsIgnoreCase("STA") ? NET_STA : NET_AP;
  else if (key == "sta_ssid") cfgStaSSID = val;
  else if (key == "sta_pass") cfgStaPass = val;
  else if (key == "ip_mode")  ipMode = val.equalsIgnoreCase("STATIC") ? IP_STATIC : IP_DHCP;
  else if (key == "sta_ip")   cfgStaIP = val;
  else if (key == "sta_gw")   cfgStaGW = val;
  else if (key == "sta_mask") cfgStaMask = val;
  else if (key == "sta_dns")  cfgStaDNS = val;
  else if (key == "protocol") {
    for (int i = 0; i < PROTO_COUNT; i++)
      if (val.equalsIgnoreCase(protocolList[i].name)) selectedProtocol = i;
  }
}

/*
 * Carrega /honeypot.conf (se o SD e o arquivo existirem) e aplica os valores.
 * Idioma ausente => EN. Retorna true se o arquivo foi lido.
 */
bool loadConfig() {
  if (!sdReady) return false;
  if (!SD.exists(PATH_CONFIG)) return false;
  File f = SD.open(PATH_CONFIG, FILE_READ);
  if (!f) return false;

  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0 || line[0] == '#') continue;   // ignora comentarios
    int eq = line.indexOf('=');
    if (eq < 0) continue;
    applyConfigPair(line.substring(0, eq), line.substring(eq + 1));
  }
  f.close();
  logLine("Config carregada do SD.");
  return true;
}

/*
 * Salva as configuracoes atuais (digitadas no device) em /honeypot.conf.
 * Chamada ao avancar de tela / iniciar o listener. No-op sem cartao SD.
 */
bool saveConfig() {
  if (!sdReady) { if (!initSD()) return false; }

  File f = SD.open(PATH_CONFIG, FILE_WRITE);    // sobrescreve
  if (!f) { sdReady = false; return false; }

  f.println("# Honeypot Cardputer - arquivo de configuracao");
  f.println("# lang = EN | PT | ES");
  f.printf ("lang=%s\n",     langName(uiLang));
  f.printf ("ssid=%s\n",     cfgSSID.c_str());
  f.printf ("pass=%s\n",     cfgPass.c_str());
  f.printf ("gateway=%s\n",  cfgGateway.c_str());
  f.println("# netmode = AP | STA   (AP cria rede; STA conecta numa existente)");
  f.printf ("netmode=%s\n",  netMode == NET_STA ? "STA" : "AP");
  f.printf ("sta_ssid=%s\n", cfgStaSSID.c_str());
  f.printf ("sta_pass=%s\n", cfgStaPass.c_str());
  f.println("# ip_mode = DHCP | STATIC  (somente modo STA)");
  f.printf ("ip_mode=%s\n",  ipMode == IP_STATIC ? "STATIC" : "DHCP");
  f.printf ("sta_ip=%s\n",   cfgStaIP.c_str());
  f.printf ("sta_gw=%s\n",   cfgStaGW.c_str());
  f.printf ("sta_mask=%s\n", cfgStaMask.c_str());
  f.printf ("sta_dns=%s\n",  cfgStaDNS.c_str());
  f.printf ("protocol=%s\n", protocolList[selectedProtocol].name);
  f.printf ("port=%s\n",     cfgPort.c_str());
  f.close();
  return true;
}

// ============================================================================
//  [MOCKS] Carrega respostas mockadas de /Honeypot/mocks.conf
// ----------------------------------------------------------------------------
//  Formato de cada bloco (espelha captures.txt). Multiplos blocos no arquivo,
//  separados por uma linha de "===" (igual ao separador das capturas):
//
//    ============================================================
//    Protocolo   : HTTP
//    Path        : /echo
//    Method      : GET            (opcional - vazio = qualquer metodo)
//    Status      : 200 OK         (opcional - padrao "200 OK")
//    ------------------ HEADERS ---------------------------------
//    Content-Type: application/json
//    Server: nginx
//    ------------------ PAYLOAD ---------------------------------
//    {"message":"hello"}
//    ------------------------------------------------------------
//    ============================================================
//
//  Headers/Payload tambem aceitam forma curta de uma linha:
//    Headers : Content-Type: text/plain
//    Payload : OK
// ============================================================================
int loadMocks() {
  mockCount = 0;
  if (!sdReady) return 0;
  if (!SD.exists(PATH_MOCKS)) return 0;
  File f = SD.open(PATH_MOCKS, FILE_READ);
  if (!f) return 0;

  int  mode    = 0;        // 0=campos, 1=headers (multilinha), 2=payload (multilinha)
  bool inBlock = false;
  Mock cur;

  // Salva o bloco corrente no array (se valido) e reinicia o estado.
  auto commit = [&]() {
    if (inBlock && cur.protocol.length() && cur.path.length() && mockCount < MAX_MOCKS)
      mocks[mockCount++] = cur;
    cur = Mock();
    inBlock = false;
    mode = 0;
  };

  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.endsWith("\r")) line.remove(line.length() - 1);  // so o CR (preserva o resto)
    String t = line; t.trim();

    // Separador de bloco "====": fecha o anterior e abre um novo.
    if (t.startsWith("====")) { commit(); inBlock = true; continue; }

    // Separadores "----": alternam para a secao HEADERS/PAYLOAD ou encerram-na.
    if (t.startsWith("----")) {
      String u = t; u.toUpperCase();
      if      (u.indexOf("HEADERS") >= 0) mode = 1;
      else if (u.indexOf("PAYLOAD") >= 0) mode = 2;
      else                                mode = 0;   // linha tracejada de fechamento
      continue;
    }

    if (mode == 1) {                                  // dentro da secao HEADERS
      if (line.length()) { cur.headers += line; cur.headers += "\n"; }
      continue;
    }
    if (mode == 2) {                                  // dentro da secao PAYLOAD
      cur.payload += line; cur.payload += "\n";
      continue;
    }

    // mode == 0: pares "Chave : Valor".
    if (t.length() == 0 || t[0] == '#') continue;     // ignora comentarios/linhas vazias
    int c = line.indexOf(':');
    if (c < 0) continue;
    String key = line.substring(0, c);  key.trim(); key.toLowerCase();
    String val = line.substring(c + 1); val.trim();
    // Remove aspas opcionais ("...").
    if (val.length() >= 2 && val.startsWith("\"") && val.endsWith("\""))
      val = val.substring(1, val.length() - 1);

    inBlock = true;                                   // bloco implicito (sem "====")
    if      (key == "protocolo" || key == "protocol") cur.protocol = val;
    else if (key == "path")                           cur.path     = val;
    else if (key == "method"    || key == "metodo")   cur.method   = val;
    else if (key == "status")                         cur.status   = val;
    else if (key == "headers"   && val.length())    { cur.headers += val; cur.headers += "\n"; }
    else if (key == "payload"   && val.length())    { cur.payload += val; cur.payload += "\n"; }
  }
  commit();
  f.close();
  logLine("Mocks carregados: " + String(mockCount));
  return mockCount;
}

// ============================================================================
//  [RTSP] Listener RTSP (porta padrao 554)
// ----------------------------------------------------------------------------
//  Fluxo do honeypot:
//    1. Cliente conecta e envia OPTIONS/DESCRIBE sem autenticacao.
//    2. Respondemos "RTSP/1.0 401 Unauthorized" com desafio WWW-Authenticate
//       (Digest + Basic), forcando o cliente a reenviar com credenciais.
//    3. O cliente reenvia com o cabecalho "Authorization:".
//    4. Extraimos os dados (Basic -> user:pass em claro / Digest -> hash) e
//       exibimos na tela.
// ============================================================================

// Nonce fixo (suficiente para um honeypot; em RTSP real seria aleatorio).
static const char* RTSP_REALM = "IPCamera";
static const char* RTSP_NONCE = "0a1b2c3d4e5f60718293a4b5c6d7e8f9";

// Sobe o WiFiServer na porta configurada e marca o listener como ativo.
void startListener() {
  uint16_t port = (uint16_t) cfgPort.toInt();
  if (port == 0) port = protocolList[selectedProtocol].defPort;

  runningProtocol = selectedProtocol;

  // (Re)carrega os mocks do SD para refletir edicoes feitas no mocks.conf.
  loadMocks();

  // SSH roda em task propria (libssh gerencia o proprio socket de escuta).
  if (selectedProtocol == PROTO_SSH) {
    startSshTask(port);
    listenerRunning = true;
    return;
  }

  // Telnet (lista de portas) e AnyPort usam varios WiFiServer simultaneos.
  if (selectedProtocol == PROTO_TELNET || selectedProtocol == PROTO_ANY) {
    startMultiServers(cfgPort);
    if (selectedProtocol == PROTO_TELNET) telnetReset();
    listenerRunning = true;
    return;
  }

  if (listenerServer) { listenerServer->stop(); delete listenerServer; listenerServer = nullptr; }
  listenerServer = new WiFiServer(port);
  listenerServer->begin();
  listenerServer->setNoDelay(true);

  // Preparacao especifica de cada protocolo.
  if (selectedProtocol == PROTO_HTTPS && !initTLS()) logLine("Falha ao iniciar TLS!");
  if (selectedProtocol == PROTO_TELNET) telnetReset();

  listenerRunning = true;
  logLine("Listener " + String(protocolList[selectedProtocol].name) +
          " na porta " + String(port));
}

// Encerra o listener e a conexao ativa, limpando recursos do protocolo.
void stopListener() {
  if (runningProtocol == PROTO_SSH) stopSshTask();
  if (runningProtocol == PROTO_TELNET || runningProtocol == PROTO_ANY) stopMultiServers();
  if (listenerClient) listenerClient.stop();
  if (listenerServer) { listenerServer->stop(); delete listenerServer; listenerServer = nullptr; }
  if (tlsReady) freeTLS();
  telnetActive = false;
  listenerRunning = false;
  runningProtocol = -1;
  logLine("Listener parado.");
}

// ----------------------------------------------------------------------------
//  [MULTI-PORTA] Cria/encerra varios WiFiServer a partir de uma lista CSV.
// ----------------------------------------------------------------------------

// Faz o parse de "80,554,22" -> mPorts[]/mCount (ignora duplicatas e excedente).
void parsePorts(const String& csv) {
  mCount = 0;
  int start = 0;
  while (start < (int)csv.length() && mCount < MAX_PORTS) {
    int comma = csv.indexOf(',', start);
    if (comma < 0) comma = csv.length();
    String tok = csv.substring(start, comma);
    tok.trim();
    int p = tok.toInt();
    if (p > 0 && p <= 65535) {
      bool dup = false;
      for (int i = 0; i < mCount; i++) if (mPorts[i] == p) dup = true;
      if (!dup) mPorts[mCount++] = (uint16_t)p;
    }
    start = comma + 1;
  }
}

// Abre um WiFiServer para cada porta da lista.
void startMultiServers(const String& csv) {
  stopMultiServers();
  parsePorts(csv);
  String list;
  for (int i = 0; i < mCount; i++) {
    mServers[i] = new WiFiServer(mPorts[i]);
    mServers[i]->begin();
    mServers[i]->setNoDelay(true);
    list += String(mPorts[i]) + (i + 1 < mCount ? "," : "");
  }
  logLine("Escutando portas: " + list);
}

// Encerra e libera todos os WiFiServer da lista.
void stopMultiServers() {
  for (int i = 0; i < mCount; i++) {
    if (mServers[i]) { mServers[i]->stop(); delete mServers[i]; mServers[i] = nullptr; }
  }
  mCount = 0;
}

// Monta e envia a resposta de desafio 401 (Digest + Basic).
void sendRtspChallenge(WiFiClient& client, int cseq) {
  String resp;
  resp  = "RTSP/1.0 401 Unauthorized\r\n";
  resp += "CSeq: " + String(cseq) + "\r\n";
  resp += "WWW-Authenticate: Digest realm=\"" + String(RTSP_REALM) +
          "\", nonce=\"" + String(RTSP_NONCE) + "\"\r\n";
  resp += "WWW-Authenticate: Basic realm=\"" + String(RTSP_REALM) + "\"\r\n";
  resp += "\r\n";
  client.print(resp);
}

// Envia uma resposta 200 OK simples (apos capturar a credencial).
void sendRtspOk(WiFiClient& client, int cseq) {
  String resp;
  resp  = "RTSP/1.0 200 OK\r\n";
  resp += "CSeq: " + String(cseq) + "\r\n";
  resp += "Public: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN\r\n";
  resp += "\r\n";
  client.print(resp);
}

// ----------------------------------------------------------------------------
//  [HELPERS DE CAPTURA] Reutilizados por todos os protocolos
// ----------------------------------------------------------------------------

// Inicia um novo registro de captura com os campos basicos preenchidos.
void newCapture(const String& proto, const String& ip, const String& rawReq) {
  lastCapture = Capture();
  lastCapture.valid      = true;
  lastCapture.saved      = false;
  lastCapture.uptime     = millis();
  lastCapture.protocol   = proto;
  lastCapture.clientIP   = ip;
  lastCapture.rawRequest = rawReq;
}

// Interpreta uma linha "Authorization:" (Basic/Digest/Outro) e preenche
// os campos de credencial de lastCapture.
void fillCredsFromAuthLine(String authLine) {
  authLine.trim();
  lastCapture.rawAuth = authLine;

  if (authLine.startsWith("Basic ")) {
    // Basic: base64(user:pass) -> decodifica para texto claro.
    lastCapture.scheme = "Basic";
    String b64 = authLine.substring(6);
    b64.trim();
    String dec = base64Decode(b64);
    lastCapture.decoded = dec;
    int sep = dec.indexOf(':');
    if (sep >= 0) {
      lastCapture.username = dec.substring(0, sep);
      lastCapture.password = dec.substring(sep + 1);
    }
  } else if (authLine.startsWith("Digest ")) {
    // Digest: extrai usuario e o hash de resposta (nao reversivel).
    lastCapture.scheme   = "Digest";
    lastCapture.username = extractQuoted(authLine, "username");
    lastCapture.password = "(hash) " + extractQuoted(authLine, "response");
  } else {
    // Outro esquema (ex.: Bearer/token): guarda bruto.
    lastCapture.scheme = "Outro";
  }
}

/*
 * Faz o parse do cabecalho Authorization de uma requisicao RTSP e preenche
 * a estrutura global lastCapture. Retorna true se capturou credencial.
 */
bool parseRtspAuth(const String& request, const String& ip) {
  // Procura o cabecalho Authorization (case-insensitive simplificado).
  int a = request.indexOf("Authorization:");
  if (a < 0) a = request.indexOf("authorization:");
  if (a < 0) return false;

  int eol = request.indexOf("\r\n", a);
  if (eol < 0) eol = request.length();
  String authLine = request.substring(a + 14, eol);

  newCapture("RTSP", ip, request);     // guarda tambem a requisicao completa
  fillCredsFromAuthLine(authLine);

  logLine("CREDENCIAL de " + ip + "!");
  return true;
}

/*
 * Trata a comunicacao RTSP. Deve ser chamada a cada iteracao do loop.
 * - Aceita um novo cliente, se nao houver conexao ativa.
 * - Le a requisicao ate a linha em branco e responde de acordo.
 */
void handleRtspListener() {
  if (!listenerRunning || !listenerServer) return;

  // Aceita novo cliente apenas se nao houver um ativo.
  if (!listenerClient || !listenerClient.connected()) {
    WiFiClient newClient = listenerServer->available();
    if (newClient) {
      listenerClient = newClient;
      logLine("Conexao: " + listenerClient.remoteIP().toString());
    }
  }

  if (!listenerClient || !listenerClient.connected()) return;
  if (!listenerClient.available()) return;

  // Le a requisicao ate o terminador "\r\n\r\n" (com limite de seguranca).
  String request;
  unsigned long t0 = millis();
  while (millis() - t0 < 300) {                 // janela curta de leitura
    while (listenerClient.available()) {
      char c = listenerClient.read();
      request += c;
      if (request.length() > 2048) break;       // protege a memoria
    }
    if (request.indexOf("\r\n\r\n") >= 0) break; // fim dos cabecalhos
    if (!listenerClient.connected()) break;
    delay(2);
  }
  if (request.length() == 0) return;

  int cseq = extractCSeq(request);
  String ip = listenerClient.remoteIP().toString();

  // Se ja veio com Authorization, captura e responde 200. Senao, desafia 401.
  if (request.indexOf("Authorization:") >= 0 ||
      request.indexOf("authorization:") >= 0) {
    parseRtspAuth(request, ip);
    sendRtspOk(listenerClient, cseq);
  } else {
    sendRtspChallenge(listenerClient, cseq);
    logLine("401 enviado (CSeq " + String(cseq) + ")");
  }
}

// ----------------------------------------------------------------------------
//  [STUBS] Ganchos reservados para as proximas etapas (nao implementados).
//  Mantidos aqui para guiar a expansao protocolo-por-protocolo.
// ----------------------------------------------------------------------------
// ============================================================================
//  [HTTP] Listener HTTP (porta padrao 80)  -- ETAPA 2
// ----------------------------------------------------------------------------
//  Captura credenciais por dois vetores e SEMPRE guarda o request completo:
//    1. HTTP Basic/Digest .... cabecalho "Authorization:" (forcado via 401).
//    2. Login por formulario .. corpo POST application/x-www-form-urlencoded
//                               (campos tipo username=...&password=...).
// ============================================================================

// Realm exibido no desafio Basic do HTTP.
static const char* HTTP_REALM = "Admin";

// Possiveis nomes de campo para usuario e senha em formularios de login.
static const char* HTTP_USER_KEYS[] = {
  "username", "user", "login", "email", "usr", "uname", "j_username", "log"
};
static const char* HTTP_PASS_KEYS[] = {
  "password", "pass", "passwd", "pwd", "senha", "j_password", "pw"
};

// Extrai o valor de um cabecalho HTTP (case-insensitive). "" se ausente.
String extractHeader(const String& req, const String& name) {
  String reqL = req;  reqL.toLowerCase();
  String key = "\n";  key += name; key += ":"; key.toLowerCase();
  int s = reqL.indexOf(key);
  if (s < 0) return "";
  s += key.length();
  int e = req.indexOf("\r\n", s);
  if (e < 0) e = req.length();
  String v = req.substring(s, e);
  v.trim();
  return v;
}

// Decodifica percent-encoding e '+' de um valor application/x-www-form-urlencoded.
String urlDecode(const String& s) {
  auto hex = [](char h) -> int {
    if (h >= '0' && h <= '9') return h - '0';
    if (h >= 'a' && h <= 'f') return h - 'a' + 10;
    if (h >= 'A' && h <= 'F') return h - 'A' + 10;
    return 0;
  };
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '+') {
      out += ' ';
    } else if (c == '%' && i + 2 < s.length()) {
      out += char(hex(s[i + 1]) * 16 + hex(s[i + 2]));
      i += 2;
    } else {
      out += c;
    }
  }
  return out;
}

// Extrai o valor de um campo (key=valor) de um corpo form-urlencoded.
String extractFormField(const String& body, const String& key) {
  String k = key + "=";
  int idx = -1;
  if (body.startsWith(k)) idx = 0;
  else { int p = body.indexOf("&" + k); if (p >= 0) idx = p + 1; }
  if (idx < 0) return "";
  int s = idx + k.length();
  int e = body.indexOf('&', s);
  if (e < 0) e = body.length();
  return urlDecode(body.substring(s, e));
}

// Retorna o primeiro campo encontrado dentre uma lista de chaves candidatas.
String firstFormField(const String& body, const char* const* keys, int n) {
  for (int i = 0; i < n; i++) {
    String v = extractFormField(body, keys[i]);
    if (v.length()) return v;
  }
  return "";
}

// Pagina de login falsa (captura credenciais via POST).
String httpLoginPage() {
  String h;
  h += "<!DOCTYPE html><html><head><meta charset=\"utf-8\">";
  h += "<title>Sign in</title></head><body style=\"font-family:sans-serif\">";
  h += "<h2>Authentication Required</h2>";
  h += "<form method=\"POST\" action=\"/login\">";
  h += "<p>User: <input name=\"username\"></p>";
  h += "<p>Pass: <input name=\"password\" type=\"password\"></p>";
  h += "<button type=\"submit\">Sign in</button></form></body></html>";
  return h;
}

// Monta o desafio 401 (Basic) acompanhado da pagina de login.
String buildHttp401() {
  String body = httpLoginPage();
  String resp;
  resp  = "HTTP/1.1 401 Unauthorized\r\n";
  resp += "WWW-Authenticate: Basic realm=\"" + String(HTTP_REALM) + "\"\r\n";
  resp += "Content-Type: text/html; charset=utf-8\r\n";
  resp += "Content-Length: " + String(body.length()) + "\r\n";
  resp += "Connection: close\r\n\r\n";
  resp += body;
  return resp;
}

// Monta a resposta 200 OK simples apos a captura (ilusao de sucesso).
String buildHttpOk() {
  String body = "<html><body><h3>OK</h3></body></html>";
  String resp;
  resp  = "HTTP/1.1 200 OK\r\n";
  resp += "Content-Type: text/html; charset=utf-8\r\n";
  resp += "Content-Length: " + String(body.length()) + "\r\n";
  resp += "Connection: close\r\n\r\n";
  resp += body;
  return resp;
}

// --- Suporte a respostas "mockadas" (mocks.conf) para HTTP/HTTPS ------------

// Extrai o metodo e o path (sem query string) da linha de request HTTP.
void parseRequestLine(const String& request, String& method, String& path) {
  int e = request.indexOf("\r\n");
  String line = (e >= 0) ? request.substring(0, e) : request;
  int sp1 = line.indexOf(' ');
  if (sp1 < 0) { method = ""; path = "/"; return; }
  int sp2 = line.indexOf(' ', sp1 + 1);
  method = line.substring(0, sp1);
  String target = (sp2 >= 0) ? line.substring(sp1 + 1, sp2) : line.substring(sp1 + 1);
  int q = target.indexOf('?');
  path = (q >= 0) ? target.substring(0, q) : target;
  if (path.length() == 0) path = "/";
}

// Procura um mock compativel com (protocolo, metodo, path). "*" = curinga de rota.
const Mock* findMock(const char* proto, const String& method, const String& path) {
  for (int i = 0; i < mockCount; i++) {
    const Mock& m = mocks[i];
    if (!m.protocol.equalsIgnoreCase(proto)) continue;
    if (m.method.length() && !m.method.equalsIgnoreCase(method)) continue;
    if (m.path == "*" || m.path == path) return &m;
  }
  return nullptr;
}

// true se a lista de cabecalhos (linhas separadas por '\n') ja contem "name:".
static bool headersHave(const String& headers, const char* name) {
  String hh = "\n" + headers; hh.toLowerCase();
  String key = "\n" + String(name) + ":"; key.toLowerCase();
  return hh.indexOf(key) >= 0;
}

// Monta a resposta HTTP a partir de um mock (status + headers + payload).
String buildMockHttpResponse(const Mock& m) {
  String status = m.status.length() ? m.status : "200 OK";
  String body   = m.payload;
  String resp   = "HTTP/1.1 " + status + "\r\n";

  // Cabecalhos definidos no mock (uma linha de header por linha do bloco).
  int start = 0;
  while (start < (int)m.headers.length()) {
    int nl = m.headers.indexOf('\n', start);
    String hline = (nl >= 0) ? m.headers.substring(start, nl) : m.headers.substring(start);
    hline.trim();
    if (hline.length()) resp += hline + "\r\n";
    if (nl < 0) break;
    start = nl + 1;
  }

  // Garante cabecalhos essenciais quando o autor do mock nao os definiu.
  if (!headersHave(m.headers, "Content-Length"))
    resp += "Content-Length: " + String(body.length()) + "\r\n";
  if (!headersHave(m.headers, "Connection"))
    resp += "Connection: close\r\n";

  resp += "\r\n";
  resp += body;
  return resp;
}

/*
 * Analisa um request HTTP completo (cabecalhos + corpo), captura credenciais
 * (Basic/Digest ou formulario POST) e devolve a resposta a enviar.
 * Reutilizada por HTTP (texto puro) e HTTPS (sobre TLS). Retorna true se
 * capturou alguma credencial. "proto" diferencia HTTP de HTTPS no log/SD.
 */
bool analyzeHttpRequest(const char* proto, const String& request,
                        const String& ip, String& response) {
  int hdrEnd  = request.indexOf("\r\n\r\n");
  String body = (hdrEnd >= 0) ? request.substring(hdrEnd + 4) : "";
  bool captured = false;

  // Vetor 1: cabecalho Authorization (Basic/Digest).
  String authLine = extractHeader(request, "Authorization");
  if (authLine.length()) {
    newCapture(proto, ip, request);
    fillCredsFromAuthLine(authLine);
    captured = true;
  } else {
    // Vetor 2: credenciais enviadas por formulario (POST).
    String u = firstFormField(body, HTTP_USER_KEYS,
                              sizeof(HTTP_USER_KEYS) / sizeof(HTTP_USER_KEYS[0]));
    String p = firstFormField(body, HTTP_PASS_KEYS,
                              sizeof(HTTP_PASS_KEYS) / sizeof(HTTP_PASS_KEYS[0]));
    if (u.length() || p.length()) {
      newCapture(proto, ip, request);
      lastCapture.scheme   = "Form";
      lastCapture.username = u;
      lastCapture.password = p;
      captured = true;
    }
  }

  if (captured) logLine("CREDENCIAL de " + ip + "!");

  // Resposta "mockada" (mocks.conf) tem prioridade quando casa rota/protocolo.
  String method, path;
  parseRequestLine(request, method, path);
  const Mock* m = findMock(proto, method, path);
  if (m) {
    response = buildMockHttpResponse(*m);
    logLine("MOCK " + path + " -> " + ip);
  } else if (captured) {
    response = buildHttpOk();
  } else {
    logLine("401 " + String(proto) + " -> " + ip);
    response = buildHttp401();
  }
  return captured;
}

/*
 * Trata a comunicacao HTTP em texto puro. Chamada a cada iteracao do loop.
 * Le cabecalhos + corpo (respeitando Content-Length), delega a analise e
 * envia a resposta. Sempre armazena o request completo em rawRequest.
 */
void handleHttpListener() {
  if (!listenerRunning || !listenerServer) return;

  if (!listenerClient || !listenerClient.connected()) {
    WiFiClient newClient = listenerServer->available();
    if (newClient) {
      listenerClient = newClient;
      logLine("Conexao: " + listenerClient.remoteIP().toString());
    }
  }

  if (!listenerClient || !listenerClient.connected()) return;
  if (!listenerClient.available()) return;

  // 1) Le os cabecalhos ate "\r\n\r\n".
  String request;
  unsigned long t0 = millis();
  while (millis() - t0 < 600) {
    while (listenerClient.available()) {
      char c = listenerClient.read();
      request += c;
      if (request.length() > 6144) break;        // protege a memoria
    }
    if (request.indexOf("\r\n\r\n") >= 0) break;
    if (!listenerClient.connected()) break;
    delay(2);
  }
  if (request.length() == 0) return;

  // 2) Se houver corpo (POST), le ate completar o Content-Length.
  int hdrEnd = request.indexOf("\r\n\r\n");
  int contentLen = extractHeader(request, "Content-Length").toInt();
  if (hdrEnd >= 0 && contentLen > 0) {
    int bodyHave = request.length() - (hdrEnd + 4);
    unsigned long tb = millis();
    while (bodyHave < contentLen && millis() - tb < 600) {
      while (listenerClient.available()) {
        char c = listenerClient.read();
        request += c;
        bodyHave++;
        if (request.length() > 8192) break;
      }
      if (!listenerClient.connected()) break;
      delay(2);
    }
  }

  String ip = listenerClient.remoteIP().toString();
  String response;
  bool captured = analyzeHttpRequest("HTTP", request, ip, response);
  listenerClient.print(response);

  // Mesmo sem credencial, registra o request HTTP completo no arquivo do SD.
  if (!captured) {
    Capture rec;
    rec.uptime     = millis();
    rec.protocol   = "HTTP";
    rec.clientIP   = ip;
    rec.scheme     = "Request (sem credencial)";
    rec.rawRequest = request;
    if (saveCaptureToSD(rec)) logLine("Request HTTP salvo no SD.");
  }

  // HTTP e sem estado aqui: fecha a conexao e aguarda a proxima.
  listenerClient.stop();
}

// ============================================================================
//  [WEBSOCKET] Listener WebSocket (porta padrao 81)  -- ETAPA 3
// ----------------------------------------------------------------------------
//  Captura credenciais em duas frentes (e guarda tudo em rawRequest):
//    1. No handshake HTTP Upgrade: cabecalho Authorization / Cookie / token
//       na query string.
//    2. Na primeira mensagem (frame) apos o handshake: payload JSON/form com
//       campos de login (ex.: {"user":"x","pass":"y"}).
// ============================================================================

// Extrai um valor de um JSON simples: "chave":"valor" ou "chave":valor.
String extractJsonField(const String& src, const String& key) {
  String needle = "\"" + key + "\"";
  int k = src.indexOf(needle);
  if (k < 0) return "";
  int c = src.indexOf(':', k + needle.length());
  if (c < 0) return "";
  int s = c + 1;
  while (s < (int)src.length() && (src[s] == ' ' || src[s] == '\t')) s++;
  if (s >= (int)src.length()) return "";
  if (src[s] == '"') {                         // valor entre aspas
    int e = src.indexOf('"', s + 1);
    if (e < 0) return "";
    return src.substring(s + 1, e);
  }
  int e = s;                                   // valor sem aspas (numero/bool)
  while (e < (int)src.length() && src[e] != ',' && src[e] != '}' &&
         src[e] != ' ' && src[e] != '\r' && src[e] != '\n') e++;
  return src.substring(s, e);
}

// Tenta extrair credenciais de um payload (JSON ou form) e preenche a captura.
bool credsFromPayload(const String& payload) {
  String u = extractJsonField(payload, "username");
  if (!u.length()) u = extractJsonField(payload, "user");
  if (!u.length()) u = extractJsonField(payload, "login");
  String p = extractJsonField(payload, "password");
  if (!p.length()) p = extractJsonField(payload, "pass");
  if (!u.length() && !p.length()) {            // tenta form-urlencoded
    u = firstFormField(payload, HTTP_USER_KEYS,
                       sizeof(HTTP_USER_KEYS) / sizeof(HTTP_USER_KEYS[0]));
    p = firstFormField(payload, HTTP_PASS_KEYS,
                       sizeof(HTTP_PASS_KEYS) / sizeof(HTTP_PASS_KEYS[0]));
  }
  if (u.length() || p.length()) {
    lastCapture.username = u;
    lastCapture.password = p;
    return true;
  }
  return false;
}

// Le um unico frame WebSocket do cliente e devolve o payload (desmascarado).
String wsReadFrame(WiFiClient& client) {
  unsigned long t0 = millis();
  while (client.available() < 2 && client.connected() && millis() - t0 < 4000) delay(5);
  if (client.available() < 2) return "";

  uint8_t b0 = client.read();
  uint8_t b1 = client.read();
  bool masked = b1 & 0x80;
  uint64_t len = b1 & 0x7F;

  auto waitFor = [&](int n) {
    unsigned long tt = millis();
    while (client.available() < n && client.connected() && millis() - tt < 2000) delay(5);
  };

  if (len == 126) { waitFor(2); if (client.available() < 2) return "";
                    len = (client.read() << 8) | client.read(); }
  else if (len == 127) { waitFor(8); if (client.available() < 8) return "";
                    len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | client.read(); }

  if (len > 4096) len = 4096;                  // limite de seguranca

  uint8_t mask[4] = {0, 0, 0, 0};
  if (masked) { waitFor(4); if (client.available() < 4) return "";
                for (int i = 0; i < 4; i++) mask[i] = client.read(); }

  String payload;
  for (uint64_t i = 0; i < len; i++) {
    waitFor(1);
    if (!client.available()) break;
    uint8_t c = client.read();
    payload += char(masked ? (c ^ mask[i % 4]) : c);
  }
  (void)b0;
  return payload;
}

/*
 * Trata a comunicacao WebSocket. Faz o handshake HTTP Upgrade, completa com
 * "101 Switching Protocols" e le a primeira mensagem em busca de credenciais.
 */
void handleWsListener() {
  if (!listenerRunning || !listenerServer) return;

  if (!listenerClient || !listenerClient.connected()) {
    WiFiClient newClient = listenerServer->available();
    if (newClient) {
      listenerClient = newClient;
      logLine("Conexao: " + listenerClient.remoteIP().toString());
    }
  }

  if (!listenerClient || !listenerClient.connected()) return;
  if (!listenerClient.available()) return;

  // 1) Le o handshake (cabecalhos HTTP) ate "\r\n\r\n".
  String request;
  unsigned long t0 = millis();
  while (millis() - t0 < 800) {
    while (listenerClient.available()) {
      char c = listenerClient.read();
      request += c;
      if (request.length() > 4096) break;
    }
    if (request.indexOf("\r\n\r\n") >= 0) break;
    if (!listenerClient.connected()) break;
    delay(2);
  }
  if (request.length() == 0) return;

  String ip  = listenerClient.remoteIP().toString();
  String key = extractHeader(request, "Sec-WebSocket-Key");

  // Se nao for um upgrade WebSocket valido, trata como HTTP normal (captura).
  if (key.length() == 0) {
    String response;
    analyzeHttpRequest("WS", request, ip, response);
    listenerClient.print(response);
    listenerClient.stop();
    return;
  }

  // Captura credenciais ja presentes no handshake (Authorization/cookie).
  newCapture("WS", ip, request);
  lastCapture.scheme = "Handshake";
  String authLine = extractHeader(request, "Authorization");
  String cookie   = extractHeader(request, "Cookie");
  if (authLine.length()) {
    fillCredsFromAuthLine(authLine);
  } else if (cookie.length()) {
    lastCapture.rawAuth = "Cookie: " + cookie;
  }

  // 2) Completa o handshake (101) para receber a primeira mensagem.
  String accept = wsAcceptKey(key);
  String resp;
  resp  = "HTTP/1.1 101 Switching Protocols\r\n";
  resp += "Upgrade: websocket\r\n";
  resp += "Connection: Upgrade\r\n";
  resp += "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
  listenerClient.print(resp);

  // 3) Le a primeira mensagem e tenta extrair credenciais do payload.
  String payload = wsReadFrame(listenerClient);
  if (payload.length()) {
    lastCapture.rawRequest += "\r\n--- WS FRAME ---\r\n" + payload;
    if (credsFromPayload(payload) && lastCapture.scheme == "Handshake") {
      lastCapture.scheme = "WS-Login";
    }
  }

  // Houve credencial/token? (Authorization, cookie ou user/pass no frame)
  bool captured = authLine.length() || cookie.length() ||
                  lastCapture.username.length() || lastCapture.password.length();

  if (captured) {
    logLine("CREDENCIAL WS de " + ip + "!");   // fica na tela p/ salvar com 'S'
  } else {
    // Sem credencial: grava o request/handshake completo no SD e nao polui a tela.
    if (saveCaptureToSD(lastCapture)) logLine("Request WS salvo no SD.");
    lastCapture.valid = false;
  }
  listenerClient.stop();
}

// ============================================================================
//  [TELNET] Listener Telnet multi-porta (lista CSV de portas)  -- ETAPA 6
// ----------------------------------------------------------------------------
//  Emula um prompt "login:/Password:" classico em VARIAS portas ao mesmo
//  tempo (ex.: 80,554,22,443). Captura usuario e senha em texto puro,
//  ignora a negociacao IAC e registra a porta em que a conexao chegou.
// ============================================================================

// Reinicia o estado da sessao Telnet.
void telnetReset() {
  telnetState  = TN_USER;
  telnetUser   = "";
  telnetLine   = "";
  telnetActive = false;
}

void handleTelnetListener() {
  if (!listenerRunning) return;

  // Sem cliente ativo: varre todas as portas em busca de uma nova conexao.
  if (!listenerClient || !listenerClient.connected()) {
    for (int i = 0; i < mCount; i++) {
      if (!mServers[i]) continue;
      WiFiClient newClient = mServers[i]->available();
      if (newClient) {
        listenerClient = newClient;
        activePort     = mPorts[i];
        telnetReset();
        telnetActive = true;
        logLine("Conexao porta " + String(activePort) + ": " +
                listenerClient.remoteIP().toString());
        listenerClient.print("\r\nUbuntu 22.04 LTS\r\n");
        listenerClient.print("login: ");
        break;
      }
    }
  }

  if (!listenerClient || !listenerClient.connected()) return;
  if (!telnetActive) return;

  // Le os bytes disponiveis, removendo sequencias IAC (0xFF + 2 bytes).
  while (listenerClient.available()) {
    uint8_t c = listenerClient.read();
    if (c == 0xFF) {                            // IAC: descarta o comando
      if (listenerClient.available()) listenerClient.read();
      if (listenerClient.available()) listenerClient.read();
      continue;
    }
    if (c == '\r') continue;                    // ignora CR
    if (c == '\n') {                            // fim de linha
      if (telnetState == TN_USER) {
        telnetUser  = telnetLine;
        telnetLine  = "";
        telnetState = TN_PASS;
        listenerClient.print("Password: ");
      } else {
        // Capturou usuario + senha.
        String ip = listenerClient.remoteIP().toString();
        newCapture("Telnet", ip,
                   "Porta: " + String(activePort) + "\r\nlogin: " + telnetUser +
                   "\r\nPassword: " + telnetLine);
        lastCapture.scheme   = "PlainText";
        lastCapture.username = telnetUser;
        lastCapture.password = telnetLine;
        lastCapture.port     = String(activePort);
        logLine("CREDENCIAL porta " + String(activePort) + " de " + ip + "!");
        listenerClient.print("\r\nLogin incorrect\r\n");
        delay(50);
        listenerClient.stop();
        telnetReset();
      }
      continue;
    }
    if (c == 0x08 || c == 0x7F) {               // backspace
      if (telnetLine.length()) telnetLine.remove(telnetLine.length() - 1);
      continue;
    }
    telnetLine += char(c);
    if (telnetLine.length() > 128) telnetLine = "";   // anti-flood
  }
}

// ============================================================================
//  [ANYPORT] Detector de conexoes em varias portas
// ----------------------------------------------------------------------------
//  Escuta um conjunto de portas (lista CSV) e registra QUALQUER tentativa de
//  conexao, indicando a PORTA requisitada, o IP do cliente e os primeiros
//  bytes enviados (banner grab).
//
//  CLASSIFICACAO INTELIGENTE: detecta o protocolo pelos primeiros bytes:
//   - HTTP  (GET/POST/HEAD/...): roda analyzeHttpRequest() -> consulta os
//                                MOCKS de /Honeypot/mocks.conf, captura
//                                credenciais Basic/Digest/Form e RESPONDE
//                                ao cliente (sem isso o app iOS/Android
//                                fica em loop de retry e nao avanca).
//   - RTSP  (OPTIONS/DESCRIBE/SETUP/... + "RTSP/1.0"): envia o desafio
//                                401 Digest+Basic ou captura se ja vier
//                                com Authorization.
//   - Outro (TLS handshake, telnet bruto, etc.): comportamento original
//                                de banner-grab + log, sem resposta.
//
//  Isso permite servir HTTP mockado e capturar RTSP na MESMA sessao
//  (configure cfgPort = "80,554,6035" por exemplo).
// ============================================================================
void handleAnyListener() {
  if (!listenerRunning) return;

  for (int i = 0; i < mCount; i++) {
    if (!mServers[i]) continue;
    WiFiClient client = mServers[i]->available();
    if (!client) continue;

    uint16_t dport = mPorts[i];
    String   ip    = client.remoteIP().toString();
    logLine("Conexao porta " + String(dport) + " de " + ip);

    // Banner grab: le ate "\r\n\r\n" (fim dos headers) ou ~600ms (limite).
    String banner;
    unsigned long t0 = millis();
    while (millis() - t0 < 600) {
      while (client.available()) {
        banner += char(client.read());
        if (banner.length() > 6144) break;     // protege a memoria
      }
      if (banner.indexOf("\r\n\r\n") >= 0) break;  // headers completos
      if (banner.length() > 6144 || !client.connected()) break;
      delay(5);
    }

    // ---- Classifica o protocolo pelo banner --------------------------------
    bool isRtsp = (banner.indexOf("RTSP/") >= 0) && (
                    banner.startsWith("OPTIONS ")    || banner.startsWith("DESCRIBE ")    ||
                    banner.startsWith("SETUP ")      || banner.startsWith("PLAY ")        ||
                    banner.startsWith("TEARDOWN ")   || banner.startsWith("ANNOUNCE ")    ||
                    banner.startsWith("PAUSE ")      || banner.startsWith("RECORD ")      ||
                    banner.startsWith("GET_PARAMETER ") || banner.startsWith("SET_PARAMETER "));
    bool isHttp = !isRtsp && (
                    banner.startsWith("GET ")     || banner.startsWith("POST ")    ||
                    banner.startsWith("PUT ")     || banner.startsWith("DELETE ")  ||
                    banner.startsWith("HEAD ")    || banner.startsWith("OPTIONS ") ||
                    banner.startsWith("PATCH "));

    // ---- Caminho RTSP ------------------------------------------------------
    if (isRtsp) {
      int cseq = extractCSeq(banner);
      bool hasAuth = (banner.indexOf("Authorization:") >= 0 ||
                      banner.indexOf("authorization:") >= 0);
      if (hasAuth) {
        parseRtspAuth(banner, ip);
        if (lastCapture.valid) lastCapture.port = String(dport);
        sendRtspOk(client, cseq);
        logLine("CRED RTSP porta " + String(dport) + " de " + ip + "!");
      } else {
        // Sem credencial: grava o request bruto no SD e desafia 401.
        Capture rec;
        rec.uptime     = millis();
        rec.protocol   = "RTSP";
        rec.clientIP   = ip;
        rec.scheme     = "Request (sem credencial)";
        rec.port       = String(dport);
        rec.rawRequest = banner;
        if (saveCaptureToSD(rec)) logLine("RTSP p" + String(dport) + " -> 401 (salvo)");
        else                      logLine("RTSP p" + String(dport) + " -> 401");
        sendRtspChallenge(client, cseq);
      }
      client.stop();
      continue;
    }

    // ---- Caminho HTTP ------------------------------------------------------
    if (isHttp) {
      // Se houver Content-Length, completa a leitura do corpo (POST).
      int hdrEnd     = banner.indexOf("\r\n\r\n");
      int contentLen = extractHeader(banner, "Content-Length").toInt();
      if (hdrEnd >= 0 && contentLen > 0) {
        int bodyHave = banner.length() - (hdrEnd + 4);
        unsigned long tb = millis();
        while (bodyHave < contentLen && millis() - tb < 600) {
          while (client.available()) {
            char c = client.read();
            banner += c;
            bodyHave++;
            if (banner.length() > 8192) break;
          }
          if (!client.connected()) break;
          delay(2);
        }
      }

      String response;
      bool captured = analyzeHttpRequest("HTTP", banner, ip, response);
      client.print(response);

      // analyzeHttpRequest cria lastCapture quando captura credencial:
      // anota a porta de destino para o dashboard/SD.
      if (captured && lastCapture.valid) lastCapture.port = String(dport);

      // Sem credencial: grava o request HTTP completo no SD (paridade com
      // handleHttpListener), assim cada poll do app fica registrado.
      if (!captured) {
        Capture rec;
        rec.uptime     = millis();
        rec.protocol   = "HTTP";
        rec.clientIP   = ip;
        rec.scheme     = "Request (sem credencial)";
        rec.port       = String(dport);
        rec.rawRequest = banner;
        if (saveCaptureToSD(rec)) logLine("HTTP p" + String(dport) + " salvo");
      }
      client.stop();
      continue;
    }

    // ---- Banner desconhecido: comportamento original AnyPort ---------------
    newCapture("AnyPort", ip,
               "Porta requisitada: " + String(dport) +
               (banner.length() ? ("\r\nDados:\r\n" + banner) : "\r\n(sem dados)"));
    lastCapture.scheme = "Conn:" + String(dport);
    lastCapture.port   = String(dport);

    String authLine = extractHeader(banner, "Authorization");
    if (authLine.length()) {
      fillCredsFromAuthLine(authLine);
    } else {
      credsFromPayload(banner);   // preenche username/password se achar
    }

    if (saveCaptureToSD(lastCapture)) logLine("Tentativa porta " + String(dport) + " salva!");
    else                              logLine("Tentativa porta " + String(dport) + "!");
    client.stop();
  }
}

// ============================================================================
//  [HTTPS] Listener HTTPS (porta padrao 443)  -- ETAPA 4
// ----------------------------------------------------------------------------
//  Servidor TLS via mbedTLS sobre o socket aceito pelo WiFiServer. Apos o
//  handshake, reutiliza a mesma analise do HTTP (Basic/Digest/form).
// ============================================================================

// Callbacks de I/O do mbedTLS operando direto no socket lwIP (BIO).
static int tlsBioSend(void* ctx, const unsigned char* buf, size_t len) {
  int fd = (int)(intptr_t)ctx;
  int r = ::send(fd, buf, len, 0);
  return (r < 0) ? MBEDTLS_ERR_NET_SEND_FAILED : r;
}
static int tlsBioRecv(void* ctx, unsigned char* buf, size_t len) {
  int fd = (int)(intptr_t)ctx;
  int r = ::recv(fd, buf, len, 0);
  if (r < 0) return MBEDTLS_ERR_NET_RECV_FAILED;
  if (r == 0) return MBEDTLS_ERR_SSL_CONN_EOF;
  return r;
}

// Inicializa o contexto TLS global (carrega cert/chave). Chamado em startListener.
bool initTLS() {
  if (tlsReady) return true;
  mbedtls_x509_crt_init(&tlsCert);
  mbedtls_pk_init(&tlsKey);
  mbedtls_entropy_init(&tlsEntropy);
  mbedtls_ctr_drbg_init(&tlsDrbg);
  mbedtls_ssl_config_init(&tlsConf);

  if (mbedtls_ctr_drbg_seed(&tlsDrbg, mbedtls_entropy_func, &tlsEntropy,
                            (const unsigned char*)"honeypot-tls", 12) != 0) return false;
  if (mbedtls_x509_crt_parse(&tlsCert, (const unsigned char*)TLS_CERT_PEM,
                             sizeof(TLS_CERT_PEM)) != 0) return false;
  if (mbedtls_pk_parse_key(&tlsKey, (const unsigned char*)TLS_KEY_PEM,
                           sizeof(TLS_KEY_PEM), NULL, 0,
                           mbedtls_ctr_drbg_random, &tlsDrbg) != 0) return false;
  if (mbedtls_ssl_config_defaults(&tlsConf, MBEDTLS_SSL_IS_SERVER,
                                  MBEDTLS_SSL_TRANSPORT_STREAM,
                                  MBEDTLS_SSL_PRESET_DEFAULT) != 0) return false;
  mbedtls_ssl_conf_rng(&tlsConf, mbedtls_ctr_drbg_random, &tlsDrbg);
  mbedtls_ssl_conf_authmode(&tlsConf, MBEDTLS_SSL_VERIFY_NONE);
  if (mbedtls_ssl_conf_own_cert(&tlsConf, &tlsCert, &tlsKey) != 0) return false;

  tlsReady = true;
  return true;
}

// Libera o contexto TLS global.
void freeTLS() {
  if (!tlsReady) return;
  mbedtls_ssl_config_free(&tlsConf);
  mbedtls_x509_crt_free(&tlsCert);
  mbedtls_pk_free(&tlsKey);
  mbedtls_ctr_drbg_free(&tlsDrbg);
  mbedtls_entropy_free(&tlsEntropy);
  tlsReady = false;
}

void handleHttpsListener() {
  if (!listenerRunning || !listenerServer || !tlsReady) return;

  WiFiClient client = listenerServer->available();
  if (!client) return;

  String ip = client.remoteIP().toString();
  int fd = client.fd();
  // Garante socket bloqueante com timeout de recepcao (handshake estavel).
  struct timeval tv; tv.tv_sec = 5; tv.tv_usec = 0;
  ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  int fl = ::fcntl(fd, F_GETFL, 0);
  ::fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);

  mbedtls_ssl_context ssl;
  mbedtls_ssl_init(&ssl);
  bool ok = (mbedtls_ssl_setup(&ssl, &tlsConf) == 0);
  if (ok) {
    mbedtls_ssl_set_bio(&ssl, (void*)(intptr_t)fd, tlsBioSend, tlsBioRecv, NULL);

    int hs;
    while ((hs = mbedtls_ssl_handshake(&ssl)) != 0) {
      if (hs != MBEDTLS_ERR_SSL_WANT_READ && hs != MBEDTLS_ERR_SSL_WANT_WRITE) { ok = false; break; }
    }
  }

  if (ok) {
    // Le o request descriptografado (cabecalhos + corpo via Content-Length).
    String request;
    unsigned char buf[512];
    unsigned long t0 = millis();
    while (millis() - t0 < 2000) {
      int n = mbedtls_ssl_read(&ssl, buf, sizeof(buf));
      if (n > 0) { for (int i = 0; i < n; i++) request += char(buf[i]);
                   t0 = millis(); if (request.length() > 8192) break; }
      else if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) { delay(2); }
      else break;
      if (request.indexOf("\r\n\r\n") >= 0) {
        int contentLen = extractHeader(request, "Content-Length").toInt();
        int hdrEnd = request.indexOf("\r\n\r\n");
        if (contentLen == 0 || (int)request.length() - (hdrEnd + 4) >= contentLen) break;
      }
    }

    if (request.length()) {
      String response;
      bool captured = analyzeHttpRequest("HTTPS", request, ip, response);
      mbedtls_ssl_write(&ssl, (const unsigned char*)response.c_str(), response.length());

      // Mesmo sem credencial, registra o request HTTPS completo no SD.
      if (!captured) {
        Capture rec;
        rec.uptime     = millis();
        rec.protocol   = "HTTPS";
        rec.clientIP   = ip;
        rec.scheme     = "Request (sem credencial)";
        rec.rawRequest = request;
        if (saveCaptureToSD(rec)) logLine("Request HTTPS salvo no SD.");
      }
    }
    mbedtls_ssl_close_notify(&ssl);
  } else {
    logLine("TLS handshake falhou: " + ip);
  }

  mbedtls_ssl_free(&ssl);
  client.stop();
}

// ============================================================================
//  [SSH] Listener SSH (porta padrao 22)  -- ETAPA 5
// ----------------------------------------------------------------------------
//  Usa o LibSSH-ESP32 (bloqueante) em uma task dedicada. Aceita autenticacao
//  por senha, captura usuario+senha e NEGA o login (para induzir novas
//  tentativas). A captura e entregue a UI por flag + buffers.
// ============================================================================

// Loop de autenticacao de uma sessao: captura a primeira senha tentada.
static void sshCaptureSession(ssh_session session, const String& ip) {
  ssh_message message;
  int attempts = 0;
  do {
    message = ssh_message_get(session);
    if (!message) break;
    if (ssh_message_type(message) == SSH_REQUEST_AUTH &&
        ssh_message_subtype(message) == SSH_AUTH_METHOD_PASSWORD) {
      const char* u = ssh_message_auth_user(message);
      const char* p = ssh_message_auth_password(message);
      sshCapUser = u ? String(u) : "";
      sshCapPass = p ? String(p) : "";
      sshCapIP   = ip;
      sshHasCapture = true;                     // sinaliza a thread de UI
      attempts++;
    }
    // Sempre nega, mantendo apenas senha como metodo aceito.
    ssh_message_auth_set_methods(message, SSH_AUTH_METHOD_PASSWORD);
    ssh_message_reply_default(message);
    ssh_message_free(message);
  } while (attempts < 3);
}

// Task do servidor SSH: vive enquanto sshShouldRun for verdadeiro.
static void sshServerTask(void* pv) {
  libssh_begin();

  ssh_bind sshbind = ssh_bind_new();
  ssh_key  hostkey = NULL;
  if (ssh_pki_generate(SSH_KEYTYPE_ED25519, 0, &hostkey) != SSH_OK) {
    logLine("SSH: falha ao gerar host key");
    ssh_bind_free(sshbind);
    sshShouldRun = false; sshTaskHandle = NULL;
    vTaskDelete(NULL);
    return;
  }
  ssh_bind_options_set(sshbind, SSH_BIND_OPTIONS_BINDPORT_STR, String(sshPort).c_str());
  ssh_bind_options_set(sshbind, SSH_BIND_OPTIONS_IMPORT_KEY, hostkey);  // posse transferida

  if (ssh_bind_listen(sshbind) < 0) {
    logLine("SSH: erro ao escutar porta");
    ssh_bind_free(sshbind);
    sshShouldRun = false; sshTaskHandle = NULL;
    vTaskDelete(NULL);
    return;
  }
  sshBindHandle = sshbind;
  logLine("SSH ativo na porta " + String(sshPort));

  while (sshShouldRun) {
    ssh_session session = ssh_new();
    int r = ssh_bind_accept(sshbind, session);   // bloqueante
    if (!sshShouldRun) { ssh_free(session); break; }
    if (r == SSH_OK) {
      String ip = "ssh-client";
      if (ssh_handle_key_exchange(session) == SSH_OK) {
        sshCaptureSession(session, ip);
      }
      ssh_disconnect(session);
    }
    ssh_free(session);
  }

  sshBindHandle = NULL;
  ssh_bind_free(sshbind);
  ssh_finalize();
  sshTaskHandle = NULL;
  vTaskDelete(NULL);
}

// Inicia a task do servidor SSH.
void startSshTask(uint16_t port) {
  if (sshTaskHandle) return;
  sshPort       = port;
  sshShouldRun  = true;
  sshHasCapture = false;
  // Stack generoso: libssh + cripto exigem bastante pilha.
  xTaskCreatePinnedToCore(sshServerTask, "sshd", 16384, NULL,
                          tskIDLE_PRIORITY + 2, &sshTaskHandle, 0);
}

// Sinaliza parada e fecha o socket de escuta para destravar o accept.
void stopSshTask() {
  sshShouldRun = false;
  if (sshBindHandle) ssh_bind_free(sshBindHandle);  // fecha o fd e destrava accept
  // A task se auto-destroi ao sair do laco.
  unsigned long t0 = millis();
  while (sshTaskHandle && millis() - t0 < 2000) delay(20);
}

// Chamada no loop principal: transfere a captura feita pela task SSH.
void handleSshListener() {
  if (sshHasCapture) {
    newCapture("SSH", sshCapIP, "user=" + sshCapUser + "\npass=" + sshCapPass);
    lastCapture.scheme   = "Password";
    lastCapture.username = sshCapUser;
    lastCapture.password = sshCapPass;
    sshHasCapture = false;
    logLine("CREDENCIAL SSH!");
  }
}

// Despachante de protocolo (chamado pelo loop).
void handleActiveListener() {
  switch (selectedProtocol) {
    case PROTO_RTSP:   handleRtspListener();  break;
    case PROTO_HTTP:   handleHttpListener();  break;
    case PROTO_WS:     handleWsListener();    break;
    case PROTO_HTTPS:  handleHttpsListener(); break;
    case PROTO_SSH:    handleSshListener();   break;
    case PROTO_TELNET: handleTelnetListener();break;
    case PROTO_ANY:    handleAnyListener();   break;
  }
}

// ============================================================================
//  [UI] Interface grafica - drawUI() e telas
// ----------------------------------------------------------------------------
//  Layout base (240x135, fonte 6x8 px): cabecalho no topo, corpo no meio,
//  barra de dicas/ajuda na base.
// ============================================================================

// Indice do campo em foco na Tela 1 (posicao dentro da lista dinamica abaixo).
int netField = 0;
// Foco na Tela 2: 0 = lista de protocolos, 1 = campo de porta.
int protoFocus = 0;

NetFieldId netFields[12];   // campos atualmente visiveis, em ordem
int        netFieldCount = 0;

// (Re)constroi a lista de campos visiveis conforme modo de rede e de IP.
void buildNetFields() {
  int n = 0;
  netFields[n++] = NFI_MODE;
  if (netMode == NET_AP) {
    netFields[n++] = NFI_AP_SSID;
    netFields[n++] = NFI_AP_PASS;
    netFields[n++] = NFI_AP_GW;
  } else {
    netFields[n++] = NFI_STA_SSID;
    netFields[n++] = NFI_STA_PASS;
    netFields[n++] = NFI_IPMODE;
    if (ipMode == IP_STATIC) {
      netFields[n++] = NFI_STA_IP;
      netFields[n++] = NFI_STA_GW;
      netFields[n++] = NFI_STA_MASK;
      netFields[n++] = NFI_STA_DNS;
    }
  }
  netFields[n++] = NFI_LANG;
  netFieldCount = n;
  if (netField >= netFieldCount) netField = netFieldCount - 1;
}

// Desenha um cabecalho padrao com titulo.
void drawHeader(const String& title) {
  M5Cardputer.Display.fillRect(0, 0, SCR_W, 14, TFT_DARKGREEN);
  M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_DARKGREEN);
  M5Cardputer.Display.setTextSize(1);
  M5Cardputer.Display.setCursor(3, 3);
  M5Cardputer.Display.print(title);
}

// Desenha a barra de dicas na base da tela.
void drawHints(const String& hints) {
  M5Cardputer.Display.fillRect(0, SCR_H - 11, SCR_W, 11, TFT_NAVY);
  M5Cardputer.Display.setTextColor(TFT_CYAN, TFT_NAVY);
  M5Cardputer.Display.setTextSize(1);
  M5Cardputer.Display.setCursor(3, SCR_H - 10);
  M5Cardputer.Display.print(hints);
}

// Desenha um campo "rotulo: valor", destacando se estiver selecionado.
void drawField(int y, const String& label, const String& value, bool selected) {
  uint16_t fg = selected ? TFT_BLACK  : TFT_WHITE;
  uint16_t bg = selected ? TFT_YELLOW : TFT_BLACK;
  M5Cardputer.Display.fillRect(0, y, SCR_W, 12, bg);
  M5Cardputer.Display.setTextColor(fg, bg);
  M5Cardputer.Display.setCursor(3, y + 2);
  M5Cardputer.Display.print(label + value);
  if (selected) M5Cardputer.Display.print("_");  // cursor de edicao
}

// Retorna rotulo e valor exibidos para um campo da Tela 1.
// isToggle indica campos alternados com SPACE (sem cursor de edicao).
void netFieldText(NetFieldId id, String& label, String& value, bool& isToggle) {
  isToggle = false;
  switch (id) {
    case NFI_MODE:     label = T(T_MODE);     value = (netMode == NET_AP ? "AP" : "STA"); isToggle = true; break;
    case NFI_AP_SSID:  label = T(T_SSID);     value = cfgSSID;    break;
    case NFI_AP_PASS:  label = T(T_PASS);     value = cfgPass;    break;
    case NFI_AP_GW:    label = T(T_GW);       value = cfgGateway; break;
    case NFI_STA_SSID: label = T(T_STA_SSID); value = cfgStaSSID; break;
    case NFI_STA_PASS: label = T(T_STA_PASS); value = cfgStaPass; break;
    case NFI_IPMODE:   label = T(T_IPMODE);   value = (ipMode == IP_DHCP ? "DHCP" : "STATIC"); isToggle = true; break;
    case NFI_STA_IP:   label = T(T_IP);       value = cfgStaIP;   break;
    case NFI_STA_GW:   label = T(T_GW);       value = cfgStaGW;   break;
    case NFI_STA_MASK: label = T(T_MASK);     value = cfgStaMask; break;
    case NFI_STA_DNS:  label = T(T_DNS);      value = cfgStaDNS;  break;
    case NFI_LANG:     label = T(T_LANG);     value = langName(uiLang); isToggle = true; break;
  }
}

// ----- Tela 1: Configuracao de Rede (AP ou STA) ----------------------------
void drawNetworkScreen() {
  buildNetFields();
  drawHeader(T(T_NET_TITLE));
  M5Cardputer.Display.setTextSize(1);

  // Espacamento vertical adaptado a quantidade de campos visiveis.
  int step = (netFieldCount > 7) ? 11 : 12;
  int y    = 16;
  for (int i = 0; i < netFieldCount; i++) {
    String label, value; bool isToggle;
    netFieldText(netFields[i], label, value, isToggle);
    bool sel = (netField == i);
    uint16_t fg = sel ? TFT_BLACK : TFT_WHITE;
    uint16_t bg = sel ? TFT_YELLOW : TFT_BLACK;
    M5Cardputer.Display.fillRect(0, y, SCR_W, step, bg);
    M5Cardputer.Display.setTextColor(fg, bg);
    M5Cardputer.Display.setCursor(3, y + 2);
    // Campos de texto mostram cursor "_"; toggles mostram setas "<>".
    M5Cardputer.Display.print(label + value + (sel ? (isToggle ? " <>" : "_") : ""));
    y += step;
  }

  drawHints(T(T_HINT_NET));
}

// ----- Tela 2: Selecao de Protocolo ----------------------------------------
void drawProtocolScreen() {
  drawHeader(T(T_PROTO_TITLE));
  M5Cardputer.Display.setTextSize(1);

  int y = 16;
  for (int i = 0; i < PROTO_COUNT; i++) {
    bool sel = (i == selectedProtocol) && (protoFocus == 0);
    uint16_t fg, bg;
    if (sel)                          { fg = TFT_BLACK;    bg = TFT_YELLOW; }
    else if (protocolList[i].enabled) { fg = TFT_WHITE;    bg = TFT_BLACK;  }
    else                              { fg = TFT_DARKGREY; bg = TFT_BLACK;  }

    M5Cardputer.Display.fillRect(0, y, 150, 10, bg);
    M5Cardputer.Display.setTextColor(fg, bg);
    M5Cardputer.Display.setCursor(3, y + 1);
    String line = String(protocolList[i].enabled ? "[*] " : "[ ] ") + protocolList[i].name;
    if (i == PROTO_ANY) line = T(T_ANYPORT);
    if (!protocolList[i].enabled) line += T(T_SOON);
    M5Cardputer.Display.print(line);
    y += 11;
  }

  // Campo de porta(s) em largura total, abaixo da lista.
  bool multi = (selectedProtocol == PROTO_TELNET || selectedProtocol == PROTO_ANY);
  bool portSel = (protoFocus == 1);
  uint16_t pfg = portSel ? TFT_BLACK : TFT_WHITE;
  uint16_t pbg = portSel ? TFT_YELLOW : TFT_BLACK;
  M5Cardputer.Display.fillRect(0, y + 1, SCR_W, 11, pbg);
  M5Cardputer.Display.setTextColor(pfg, pbg);
  M5Cardputer.Display.setCursor(3, y + 2);
  M5Cardputer.Display.print(String(multi ? T(T_PORTS) : T(T_PORT)) +
                            cfgPort + (portSel ? "_" : ""));

  drawHints(T(T_HINT_PROTO));
}

// ----- Tela 3: Dashboard do Listener ---------------------------------------
void drawDashboardScreen() {
  drawHeader(T(T_DASH_TITLE));
  M5Cardputer.Display.setTextSize(1);

  // Status da rede (AP cria SoftAP / STA conecta numa rede) + protocolo.
  M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5Cardputer.Display.setCursor(3, 17);
  if (netMode == NET_AP) {
    M5Cardputer.Display.print("AP:" + cfgSSID + " " + WiFi.softAPIP().toString());
  } else {
    M5Cardputer.Display.print("STA:" + cfgStaSSID + " " +
                              (staConnected ? staIP : String("--")));
  }
  M5Cardputer.Display.setCursor(3, 27);
  String netInfo = (netMode == NET_AP)
      ? (String("  ") + T(T_CLIENTS) + String(WiFi.softAPgetStationNum()))
      : (String("  ") + (ipMode == IP_DHCP ? "DHCP" : "STATIC"));
  M5Cardputer.Display.print(protocolList[selectedProtocol].name +
                            String(":") + cfgPort + netInfo);

  // Estado do cartao SD.
  M5Cardputer.Display.setCursor(3, 37);
  if (sdReady) {
    M5Cardputer.Display.setTextColor(TFT_GREEN, TFT_BLACK);
    M5Cardputer.Display.print(T(T_SD_OK));
  } else {
    M5Cardputer.Display.setTextColor(TFT_RED, TFT_BLACK);
    M5Cardputer.Display.print(T(T_SD_MISSING));
  }

  // Area de captura em destaque OU area de log.
  if (lastCapture.valid) {
    M5Cardputer.Display.fillRect(0, 48, SCR_W, 64, TFT_MAROON);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_MAROON);
    M5Cardputer.Display.setCursor(3, 50);
    M5Cardputer.Display.print(String(T(T_CAPTURE)) + lastCapture.scheme + ")");
    M5Cardputer.Display.setCursor(3, 62);
    M5Cardputer.Display.print("IP  : " + lastCapture.clientIP +
                              (lastCapture.port.length() ? ("  P:" + lastCapture.port) : ""));
    M5Cardputer.Display.setCursor(3, 74);
    M5Cardputer.Display.print("User: " + lastCapture.username);
    M5Cardputer.Display.setCursor(3, 86);
    M5Cardputer.Display.print("Pass: " + lastCapture.password);
    M5Cardputer.Display.setCursor(3, 98);
    M5Cardputer.Display.setTextColor(lastCapture.saved ? TFT_GREEN : TFT_YELLOW, TFT_MAROON);
    M5Cardputer.Display.print(lastCapture.saved ? T(T_SAVED) : T(T_SAVE_PROMPT));
  } else {
    // Log normal (aguardando conexoes).
    M5Cardputer.Display.setTextColor(TFT_GREEN, TFT_BLACK);
    int y = 50;
    for (int i = 0; i < LOG_LINES; i++) {
      M5Cardputer.Display.setCursor(3, y);
      M5Cardputer.Display.print(logAt(i));
      y += 10;
    }
  }

  drawHints(T(T_HINT_DASH));
}

// ----------------------------------------------------------------------------
// [SPLASH] Tela de abertura (~1s) com a figura de um pote de mel em pixelart.
// ----------------------------------------------------------------------------
//  A arte e desenhada a partir de um "bitmap" de caracteres, cada caractere
//  vira um bloco quadrado (pixel) escalado na tela. Identidade visual do app.
// ----------------------------------------------------------------------------
void drawSplash() {
  auto& d = M5Cardputer.Display;

  // Mapa de cores (paleta tipo "mel/ambar") para cada caractere da arte.
  const uint16_t cOut  = d.color565( 70,  40,   5);  // o = contorno marrom
  const uint16_t cRim  = d.color565(165, 100,  20);  // r = aro/tampa
  const uint16_t cPot  = d.color565(235, 150,  35);  // p = corpo ambar
  const uint16_t cShd  = d.color565(180, 110,  15);  // d = sombra (lado direito)
  const uint16_t cHon  = d.color565(255, 205,  60);  // h = mel (faixa clara)
  const uint16_t cBee  = d.color565(255, 200,  30);  // b = abelha (amarelo)
  const uint16_t cBlk  = d.color565( 25,  25,  25);  // k = listra preta
  const uint16_t cWng  = d.color565(205, 230, 255);  // w = asa

  // Figura: pote de mel com pegador (drip) no topo e uma abelha ao lado.
  static const char* art[] = {
    "          oo          ",
    "          oo     wbw  ",
    "         ohho   wbkbw ",
    "         ohho    wbw  ",
    "   orrrrrrrrrrrrrro   ",
    "   orrrrrrrrrrrrrro   ",
    "   oppppppppppppddo   ",
    "   oppppppppppppddo   ",
    "   oppppppppppppddo   ",
    "   ohhhhhhhhhhhhhho   ",
    "   ohhhhhhhhhhhhhho   ",
    "   oppppppppppppddo   ",
    "   oppppppppppppddo   ",
    "    oppppppppppddo    ",
    "     oooooooooooo     "
  };
  const int rows = sizeof(art) / sizeof(art[0]);
  int maxw = 0;
  for (int r = 0; r < rows; r++) { int l = strlen(art[r]); if (l > maxw) maxw = l; }

  const int px = 5;                       // tamanho de cada "pixel" da arte
  const int gw = maxw * px, gh = rows * px;
  const int ox = (SCR_W - gw) / 2;
  const int oy = 14;

  d.fillScreen(TFT_BLACK);
  for (int r = 0; r < rows; r++) {
    int len = strlen(art[r]);
    for (int c = 0; c < len; c++) {
      uint16_t col; bool on = true;
      switch (art[r][c]) {
        case 'o': col = cOut; break;
        case 'r': col = cRim; break;
        case 'p': col = cPot; break;
        case 'd': col = cShd; break;
        case 'h': col = cHon; break;
        case 'b': col = cBee; break;
        case 'k': col = cBlk; break;
        case 'w': col = cWng; break;
        default:  on  = false; break;     // espaco = transparente
      }
      if (on) d.fillRect(ox + c * px, oy + r * px, px, px, col);
    }
  }

  // Titulo e subtitulo (identidade visual).
  d.setTextSize(2);
  d.setTextColor(cHon, TFT_BLACK);
  String title = "HONEYPOT";
  d.setCursor((SCR_W - (int)title.length() * 12) / 2, oy + gh + 6);
  d.print(title);

  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  String sub = "Credential Listener";
  d.setCursor((SCR_W - (int)sub.length() * 6) / 2, oy + gh + 24);
  d.print(sub);

  delay(1000);                            // exibe por ~1 segundo
}

// Despachante principal de desenho. Limpa a tela e chama a sub-tela atual.
void drawUI() {
  M5Cardputer.Display.fillScreen(TFT_BLACK);
  switch (currentScreen) {
    case SCREEN_NETWORK:   drawNetworkScreen();   break;
    case SCREEN_PROTOCOL:  drawProtocolScreen();  break;
    case SCREEN_DASHBOARD: drawDashboardScreen(); break;
  }
  needRedraw = false;
}

// ============================================================================
//  [SOFTAP] Sobe o ponto de acesso Wi-Fi com IP/Gateway configurados
// ============================================================================
void startSoftAP() {
  IPAddress gw, subnet(255, 255, 255, 0);
  if (!gw.fromString(cfgGateway)) gw = IPAddress(192, 168, 4, 1);

  WiFi.mode(WIFI_AP);
  // O IP do AP e o proprio Gateway; o DHCP do ESP32 distribui a faixa local.
  WiFi.softAPConfig(gw, gw, subnet);
  bool ok = WiFi.softAP(cfgSSID.c_str(), cfgPass.c_str());

  logLine(ok ? ("AP no ar: " + WiFi.softAPIP().toString())
             : "Falha ao subir AP!");
  staConnected = false;
}

// ============================================================================
//  [STA] Conecta a uma rede Wi-Fi existente (IP fixo ou DHCP)
// ----------------------------------------------------------------------------
//  Retorna true se obteve conexao dentro do timeout. Em IP fixo, aplica
//  IP/Gateway/Mascara/DNS via WiFi.config() antes do begin().
// ============================================================================
bool startSTA() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);

  if (ipMode == IP_STATIC) {
    IPAddress ip, gw, mask, dns;
    bool ok = ip.fromString(cfgStaIP)   &&
              gw.fromString(cfgStaGW)   &&
              mask.fromString(cfgStaMask);
    if (!dns.fromString(cfgStaDNS)) dns = gw;   // DNS invalido => usa o gateway
    if (!ok) {
      logLine("IP fixo invalido!");
      return false;
    }
    if (!WiFi.config(ip, gw, mask, dns)) {
      logLine("Falha ao aplicar IP fixo.");
      return false;
    }
  }

  logLine(T(T_CONNECTING));
  WiFi.begin(cfgStaSSID.c_str(), cfgStaPass.c_str());

  // Aguarda conexao por ate ~15s, mantendo a UI responsiva.
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    M5Cardputer.update();
    delay(100);
  }

  staConnected = (WiFi.status() == WL_CONNECTED);
  if (staConnected) {
    staIP = WiFi.localIP().toString();
    logLine(String(T(T_STA_OK)) + staIP);
  } else {
    staIP = "";
    logLine(T(T_STA_FAIL));
  }
  return staConnected;
}

// Sobe a rede conforme o modo selecionado (AP cria SoftAP; STA conecta).
// No modo STA, retorna false se a conexao falhar (listener nao deve subir).
bool startNetwork() {
  if (netMode == NET_AP) { startSoftAP(); return true; }
  return startSTA();
}

// ============================================================================
//  [KEYBOARD] Leitura do teclado - handleKeyboard()
// ----------------------------------------------------------------------------
//  Captura uma unica acao por pressionamento (debounce via isChange()).
//  Despacha conforme a tela atual.
// ============================================================================

// Acrescenta os caracteres digitados a um campo, com filtro opcional.
// mode: 0=qualquer, 1=somente digitos, 2=digitos e ponto (IP), 3=digitos e virgula
void appendChars(String& field, const std::vector<char>& word, int mode) {
  for (char c : word) {
    if (mode == 1 && !isDigit(c)) continue;                 // somente digitos
    if (mode == 2 && !(isDigit(c) || c == '.')) continue;   // IP: digitos e ponto
    if (mode == 3 && !(isDigit(c) || c == ',')) continue;   // lista de portas
    field += c;
  }
}

void handleKeyboard() {
  if (!M5Cardputer.Keyboard.isChange()) return;
  if (!M5Cardputer.Keyboard.isPressed()) return;

  Keyboard_Class::KeysState st = M5Cardputer.Keyboard.keysState();

  switch (currentScreen) {

    // ------------------- TELA 1: CONFIGURACAO DE REDE ---------------------
    case SCREEN_NETWORK: {
      buildNetFields();
      NetFieldId id = netFields[netField];

      if (st.tab) {
        netField = (netField + 1) % netFieldCount;   // proximo campo visivel
      } else if (st.enter) {
        saveConfig();                                 // persiste no SD (se disponivel)
        currentScreen = SCREEN_PROTOCOL;              // avanca para selecao de protocolo
      } else if (st.space && (id == NFI_MODE || id == NFI_IPMODE || id == NFI_LANG)) {
        // Campos alternaveis (toggle) reagem ao SPACE.
        if      (id == NFI_MODE)   netMode = (netMode == NET_AP) ? NET_STA : NET_AP;
        else if (id == NFI_IPMODE) ipMode  = (ipMode == IP_DHCP) ? IP_STATIC : IP_DHCP;
        else if (id == NFI_LANG)   uiLang  = (uiLang + 1) % LANG_COUNT;
        buildNetFields();                             // a lista pode ter mudado
      } else if (st.del) {
        // Apaga o ultimo caractere do campo de texto em foco.
        switch (id) {
          case NFI_AP_SSID:  if (cfgSSID.length())    cfgSSID.remove(cfgSSID.length() - 1); break;
          case NFI_AP_PASS:  if (cfgPass.length())    cfgPass.remove(cfgPass.length() - 1); break;
          case NFI_AP_GW:    if (cfgGateway.length()) { cfgGateway.remove(cfgGateway.length() - 1); updateDhcpRange(); } break;
          case NFI_STA_SSID: if (cfgStaSSID.length()) cfgStaSSID.remove(cfgStaSSID.length() - 1); break;
          case NFI_STA_PASS: if (cfgStaPass.length()) cfgStaPass.remove(cfgStaPass.length() - 1); break;
          case NFI_STA_IP:   if (cfgStaIP.length())   cfgStaIP.remove(cfgStaIP.length() - 1); break;
          case NFI_STA_GW:   if (cfgStaGW.length())   cfgStaGW.remove(cfgStaGW.length() - 1); break;
          case NFI_STA_MASK: if (cfgStaMask.length()) cfgStaMask.remove(cfgStaMask.length() - 1); break;
          case NFI_STA_DNS:  if (cfgStaDNS.length())  cfgStaDNS.remove(cfgStaDNS.length() - 1); break;
          default: break;
        }
      } else if (!st.word.empty()) {
        // Digitacao em campos de texto (mode 2 = IP: digitos e ponto).
        switch (id) {
          case NFI_AP_SSID:  appendChars(cfgSSID, st.word, 0); break;
          case NFI_AP_PASS:  appendChars(cfgPass, st.word, 0); break;
          case NFI_AP_GW:    appendChars(cfgGateway, st.word, 2); updateDhcpRange(); break;
          case NFI_STA_SSID: appendChars(cfgStaSSID, st.word, 0); break;
          case NFI_STA_PASS: appendChars(cfgStaPass, st.word, 0); break;
          case NFI_STA_IP:   appendChars(cfgStaIP, st.word, 2); break;
          case NFI_STA_GW:   appendChars(cfgStaGW, st.word, 2); break;
          case NFI_STA_MASK: appendChars(cfgStaMask, st.word, 2); break;
          case NFI_STA_DNS:  appendChars(cfgStaDNS, st.word, 2); break;
          default: break;
        }
      }
      needRedraw = true;
      break;
    }

    // ------------------- TELA 2: SELECAO DE PROTOCOLO ---------------------
    case SCREEN_PROTOCOL: {
      if (st.word.size() && st.word[0] == '`') {   // backtick = voltar
        currentScreen = SCREEN_NETWORK;
      } else if (st.tab) {
        protoFocus = (protoFocus + 1) % 2;          // alterna lista <-> porta
      } else if (st.space && protoFocus == 0) {
        // Percorre a lista de protocolos e ajusta a porta padrao.
        selectedProtocol = (selectedProtocol + 1) % PROTO_COUNT;
        if (selectedProtocol == PROTO_TELNET)      cfgPort = TELNET_DEFAULT_PORTS;
        else if (selectedProtocol == PROTO_ANY)    cfgPort = ANYPORT_DEFAULT_PORTS;
        else                                       cfgPort = String(protocolList[selectedProtocol].defPort);
      } else if (st.del && protoFocus == 1) {
        if (cfgPort.length()) cfgPort.remove(cfgPort.length() - 1);
      } else if (!st.word.empty() && protoFocus == 1) {
        // Telnet/AnyPort aceitam lista (digitos + virgula); demais so digitos.
        bool multi = (selectedProtocol == PROTO_TELNET || selectedProtocol == PROTO_ANY);
        appendChars(cfgPort, st.word, multi ? 3 : 1);
      } else if (st.enter) {
        // Inicia o listener apenas se o protocolo escolhido estiver ativo.
        if (!protocolList[selectedProtocol].enabled) {
          logLine(String(protocolList[selectedProtocol].name) + " indisponivel.");
        } else {
          saveConfig();                      // persiste protocolo/porta no SD
          // AP sempre sobe; STA so inicia o listener se conectar com sucesso.
          if (startNetwork()) startListener();
          // Vai ao dashboard de qualquer forma (mostra log de sucesso/falha).
          currentScreen = SCREEN_DASHBOARD;
        }
      }
      needRedraw = true;
      break;
    }

    // ------------------- TELA 3: DASHBOARD --------------------------------
    case SCREEN_DASHBOARD: {
      bool keyS     = (!st.word.empty() && (st.word[0] == 's' || st.word[0] == 'S'));
      bool keyBack  = (!st.word.empty() && st.word[0] == '`');

      if (keyBack) {
        // Para o listener e volta para a selecao de protocolo.
        stopListener();
        if (netMode == NET_AP) WiFi.softAPdisconnect(true);
        else                   WiFi.disconnect(true);
        staConnected = false;
        currentScreen = SCREEN_PROTOCOL;
      } else if ((keyS || st.enter) && lastCapture.valid && !lastCapture.saved) {
        // Salva a captura atual no cartao SD.
        if (saveCaptureToSD(lastCapture)) {
          lastCapture.saved = true;
          logLine("Captura salva no SD.");
        } else {
          logLine("ERRO: SD ausente/falhou!");
        }
      }
      needRedraw = true;
      break;
    }
  }
}

// ============================================================================
//  [CORE] setup() e loop()
// ============================================================================
void setup() {
  // Inicializa o Cardputer (tela, teclado, etc.).
  auto cfg = M5.config();
  M5Cardputer.begin(cfg);
  M5Cardputer.Display.setRotation(1);          // paisagem 240x135
  M5Cardputer.Display.setTextSize(1);

  // Identidade visual: splash pixelart por ~1s antes de abrir a UI.
  drawSplash();

  // Monta o SD, carrega configuracoes salvas e calcula o range DHCP.
  initSD();
  loadConfig();             // aplica SSID/Senha/Gateway/Protocolo/Porta/Idioma
  loadMocks();              // carrega respostas mockadas (/Honeypot/mocks.conf)
  updateDhcpRange();
  logLine("Honeypot pronto.");

  // Comeca na tela de configuracao de rede.
  currentScreen = SCREEN_NETWORK;
  needRedraw = true;
}

void loop() {
  // Atualiza o estado dos perifericos (obrigatorio para o teclado).
  M5Cardputer.update();

  // Trata entrada do usuario.
  handleKeyboard();

  // Executa a logica do listener somente no dashboard.
  if (currentScreen == SCREEN_DASHBOARD) {
    handleActiveListener();

    // Redesenho periodico para refletir clientes/uptime mesmo sem teclas.
    static unsigned long lastTick = 0;
    if (millis() - lastTick > 700) { lastTick = millis(); needRedraw = true; }
  }

  // Redesenha apenas quando necessario.
  if (needRedraw) drawUI();

  delay(5);  // alivia a CPU sem prejudicar a responsividade
}

