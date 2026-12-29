#include "update.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "psa/crypto.h"
#include "tls.h"
#include "work.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"

#ifdef NOSSA_SWITCH
// No Switch são dois programas: o menu.nsp, no lugar do menu HOME, e o .nro. Cada um troca a si mesmo.
#define PLACE "https://github.com/euPierry/nossa-dash-xbox360/releases/download/switch/"
#define IS_MENU (!strcmp(porte_programa(), PROGRAM))
#define SHEET (IS_MENU ? "atualizar-menu.txt" : "atualizar-nro.txt")
#define FRESH "game:\\dash-nova.tmp"
#define OLD (IS_MENU ? "game:\\menu-anterior.nsp" : "game:\\nossa-dash-anterior.nro")
#define PROGRAM "game:\\menu.nsp"
#else
#define PLACE "https://github.com/euPierry/nossa-dash-xbox360/releases/latest/download/"
#define SHEET "atualizar.txt"
#define FRESH "game:\\dash-nova.xex"
#define OLD "game:\\dash-anterior.xex"
#define PROGRAM "game:\\dash.xex"
#endif
// Ensaio do aviso sem publicar versão: uma linha com outro endereço do GitHub, terminado em /. Some depois de instalar.
#define TRIAL "game:\\teste-url.txt"

enum { MAX_PROGRAM = 32 * 1024 * 1024, HEAD_BYTES = 16 * 1024, URL_BYTES = 2048, HOPS = 6, WAIT_MS = 15000, QUIET_WAIT_MS = 6000, STACK_BYTES = 256 * 1024 };

static volatile int state = UPDATE_IDLE;
static volatile uint32_t got_bytes, all_bytes;
static volatile bool quiet;	// a procura foi da dash, não da pessoa: se falhar, ninguém precisa saber
static volatile bool cancelled; // a pessoa desistiu do download
static char error_text[96];
static char mine[16], version[16], file_name[48], file_hash[65];
static uint32_t file_size;

static int fail(const char *why)
{
	snprintf(error_text, sizeof error_text, "%s", why);
	xsdk_log_write("atualizar: %s", why);
	return UPDATE_FAILED;
}

// ---- conexão segura: tls.c ----

#define again tls_again

static int receive(mbedtls_ssl_context *ssl, uint8_t *to, size_t room)
{
	int n;
	do
		n = mbedtls_ssl_read(ssl, to, room);
	while (again(n));
	return n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? 0 : n;
}

// Valor de um cabeçalho da resposta, sem os espaços da frente; NULL se não veio. Corta a linha no lugar.
static char *header(char *head, const char *name)
{
	const size_t n = strlen(name);
	for (char *line = strstr(head, "\r\n"); line; line = strstr(line, "\r\n")) {
		line += 2;
		if (strncasecmp(line, name, n) || line[n] != ':')
			continue;
		char *value = line + n + 1;
		value += strspn(value, " ");
		value[strcspn(value, "\r\n")] = 0;
		return value;
	}
	return NULL;
}

static bool ends(const char *host, const char *with)
{
	const size_t h = strlen(host), w = strlen(with);
	return h >= w && !strcasecmp(host + h - w, with) && (h == w || host[h - w - 1] == '.');
}

enum { GOT_FAILED = -1, GOT_NO_NET = -2, GOT_UNSAFE = -3, GOT_MISSING = -4, GOT_MOVED = -5 };

// Para onde vai um arquivo grande demais para a memória.
typedef struct {
	UpdateSink put;
	void *context;
	const volatile bool *stop;
} Flow;

// O resto da resposta em pedaços, começando pelo que já veio junto dos cabeçalhos.
static int pour(mbedtls_ssl_context *ssl, const Flow *flow, const uint8_t *first, size_t ready, size_t total)
{
	enum { PART = 16 * 1024 };
	uint8_t *part = malloc(PART);
	bool ok = part && (!ready || flow->put(flow->context, first, ready));
	while (ok && ready < total) {
		const int n = work_closing() || *flow->stop ? -1 : receive(ssl, part, total - ready < PART ? total - ready : PART);
		ok = n > 0 && flow->put(flow->context, part, (size_t)n);
		ready += ok ? (size_t)n : 0;
	}
	free(part);
	return ok ? (int)ready : GOT_FAILED;
}

// Um pedido. Com flow, o arquivo vai para lá em vez de to e tem de ter room bytes. Devolve os bytes do arquivo em to, ou GOT_*. Com GOT_MOVED, url passa a ser o endereço novo.
static int ask(TlsBase *safe, char *url, uint8_t *to, size_t room, bool any_host, const Flow *flow)
{
	char host[128], port[8] = "443";
	const char *rest = url + 8;
	const size_t host_bytes = strcspn(rest, "/");
	if (strncmp(url, "https://", 8) || !host_bytes || host_bytes >= sizeof host || !rest[host_bytes])
		return GOT_FAILED;
	memcpy(host, rest, host_bytes);
	host[host_bytes] = 0;
	char *colon = strchr(host, ':');
	if (colon) {
		*colon = 0;
		snprintf(port, sizeof port, "%s", colon + 1);
	}
	if (!any_host && (colon || (!ends(host, "github.com") && !ends(host, "githubusercontent.com"))))
		return GOT_UNSAFE;

	int result = GOT_FAILED;
	char *head = malloc(HEAD_BYTES);
	mbedtls_net_context net;
	mbedtls_ssl_context ssl;
	mbedtls_net_init(&net);
	mbedtls_ssl_init(&ssl);
	if (!head)
		goto end;
	int code = mbedtls_net_connect(&net, host, port, MBEDTLS_NET_PROTO_TCP);
	if (code != 0) {
		xsdk_log_write("atualizar: %s nao conectou: -0x%04X", host, (unsigned)-code);
		result = GOT_NO_NET;
		goto end;
	}
	if (mbedtls_ssl_setup(&ssl, &safe->conf) != 0 || mbedtls_ssl_set_hostname(&ssl, host) != 0)
		goto end;
	mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
	do
		code = mbedtls_ssl_handshake(&ssl);
	while (again(code));
	if (code != 0) {
		xsdk_log_write("atualizar: %s: -0x%04X, certificado 0x%X", host, (unsigned)-code, (unsigned)mbedtls_ssl_get_verify_result(&ssl));
		result = code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ? GOT_UNSAFE : GOT_NO_NET;
		goto end;
	}

	const int length = snprintf(head, HEAD_BYTES, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: NossaDash/%s\r\nAccept: */*\r\nConnection: close\r\n\r\n",
		rest + host_bytes, host, mine);
	for (int sent = 0; sent < length;) {
		code = mbedtls_ssl_write(&ssl, (const unsigned char *)head + sent, (size_t)(length - sent));
		if (again(code))
			continue;
		if (code <= 0)
			goto end;
		sent += code;
	}
	size_t have = 0;
	char *body = NULL;
	while (!body && have < HEAD_BYTES - 1) {
		if (work_closing() || cancelled)
			goto end;
		code = receive(&ssl, (uint8_t *)head + have, HEAD_BYTES - 1 - have);
		if (code <= 0)
			goto end;
		have += (size_t)code;
		head[have] = 0;
		body = strstr(head, "\r\n\r\n");
	}
	if (!body)
		goto end;
	// a parte dos cabeçalhos fica terminada em \r\n, para header() achar a última linha
	body[2] = 0;
	body += 4;
	size_t ready = have - (size_t)(body - head);
	const int status = strncmp(head, "HTTP/1.", 7) ? 0 : atoi(head + 9);
	xsdk_log_write("atualizar: %s respondeu %d", host, status);
	if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
		const char *place = header(head, "Location");
		if (place && !strncmp(place, "https://", 8) && strlen(place) < URL_BYTES) {
			snprintf(url, URL_BYTES, "%s", place);
			result = GOT_MOVED;
		}
		goto end;
	}
	if (status == 404)
		result = GOT_MISSING;
	const char *size = status == 200 ? header(head, "Content-Length") : NULL;
	const unsigned long total = size ? strtoul(size, NULL, 10) : 0;
	if (!total || total > room || ready > total)
		goto end;
	if (flow) {
		result = total == room ? pour(&ssl, flow, (const uint8_t *)body, ready, total) : GOT_FAILED;
		goto end;
	}
	memcpy(to, body, ready);
	while (ready < total) {
		got_bytes = (uint32_t)ready;
		if (work_closing() || cancelled)
			goto end;
		code = receive(&ssl, to + ready, total - ready);
		if (code <= 0)
			goto end;
		ready += (size_t)code;
	}
	got_bytes = (uint32_t)ready;
	result = (int)ready;
end:
	mbedtls_ssl_free(&ssl);
	mbedtls_net_free(&net);
	free(head);
	return result;
}

static int fetch_url(const char *address, uint8_t *to, size_t room, bool any_host, const Flow *flow);

static int fetch(const char *name, uint8_t *to, size_t room)
{
	char address[256], place[200] = PLACE;
	FILE *f = fopen(TRIAL, "rb");
	if (f) {
		if (fgets(place, sizeof place, f)) {
			place[strcspn(place, "\r\n")] = 0;
			xsdk_log_write("atualizar: ensaio, lendo de %s", place);
		}
		fclose(f);
	}
	snprintf(address, sizeof address, "%s%s", place, name);
	return fetch_url(address, to, room, false, NULL);
}

int update_get(const char *address, uint8_t *to, size_t room)
{
	const int n = fetch_url(address, to, room, false, NULL);
	return n >= 0 ? n : -1;
}

static int fetch_url(const char *address, uint8_t *to, size_t room, bool any_host, const Flow *flow)
{
	TlsBase *safe = calloc(1, sizeof *safe);
	char *url = malloc(URL_BYTES);
	int result = GOT_FAILED;
	if (safe && url && tls_base_open(safe, quiet ? QUIET_WAIT_MS : WAIT_MS)) {
		snprintf(url, URL_BYTES, "%s", address);
#ifdef NOSSA_DEBUG
		char place[200] = "";
		FILE *f = fopen("game:\\teste-url.txt", "rb");
		if (f) {
			any_host = fgets(place, sizeof place, f) != NULL;
			fclose(f);
			place[strcspn(place, "\r\n")] = 0;
			const char *name = strrchr(address, '/');
			if (any_host && name)
				snprintf(url, URL_BYTES, "%s%s", place, name + 1);
		}
#endif
		result = GOT_MOVED;
		for (int i = 0; i < HOPS && result == GOT_MOVED; i++)
			result = ask(safe, url, to, room, any_host, flow);
	}
	if (safe)
		tls_base_close(safe);
	free(safe);
	free(url);
	return result;
}

int update_stream(const char *address, uint32_t size, UpdateSink put, void *context, const volatile bool *stop)
{
	return fetch_url(address, NULL, size, false, &(Flow){ put, context, stop });
}

const char *update_why(int result)
{
	return result == GOT_NO_NET ? "Sem conexão com o GitHub. Confira a rede e tente de novo."
		: result == GOT_UNSAFE	? "A conexão não passou na conferência de segurança."
		: result == GOT_MISSING ? "O arquivo não está mais no endereço oficial."
								: "O download parou no meio. Tente de novo.";
}

static const char *why(int result)
{
	return result == GOT_NO_NET ? "Sem conexão com o GitHub. Confira a rede e tente de novo."
		: result == GOT_UNSAFE	? "A conexão não passou na conferência de segurança. Nada foi trocado."
								: "O download falhou. Aperte A para tentar de novo.";
}

// ---- conferir e trocar ----

static void hash_text(const uint8_t *data, size_t size, char text[65])
{
	uint8_t hash[32];
	mbedtls_sha256(data, size, hash, 0);
	for (int i = 0; i < 32; i++)
		snprintf(text + i * 2, 3, "%02x", hash[i]);
}

static bool newer(const char *other, const char *than)
{
	int a[2] = { 0 }, b[2] = { 0 };
	sscanf(other, "%d.%d", &a[0], &a[1]);
	sscanf(than, "%d.%d", &b[0], &b[1]);
	return a[0] > b[0] || (a[0] == b[0] && a[1] > b[1]);
}

static int look(void)
{
	char sheet[1024];
	const int n = fetch(SHEET, (uint8_t *)sheet, sizeof sheet - 1);
	if (n == GOT_MISSING) // a versão publicada ainda é de antes deste recurso
		return UPDATE_NONE;
	if (n < 0)
		return fail(why(n));
	sheet[n] = 0;
	unsigned long size = 0;
	const char *v = strstr(sheet, "versao "), *f = strstr(sheet, "arquivo ");
	if (!v || !f || sscanf(v, "versao %15s", version) != 1 || sscanf(f, "arquivo %47s %lu %64s", file_name, &size, file_hash) != 3
		|| strlen(file_hash) != 64 || strpbrk(file_name, "/\\:?") || size < 64 * 1024 || size > MAX_PROGRAM)
		return fail("O GitHub respondeu algo que não entendi. Tente mais tarde.");
	file_size = (uint32_t)size;
	xsdk_log_write("atualizar: no GitHub %s, aqui %s", version, mine);
	return newer(version, mine) ? UPDATE_FOUND : UPDATE_NONE;
}

static bool save(const char *path, const uint8_t *data, size_t size)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return false;
	bool ok = true;
	for (size_t at = 0; ok && at < size;) {
		const size_t part = size - at < 256 * 1024 ? size - at : 256 * 1024;
		ok = fwrite(data + at, 1, part, f) == part;
		at += part;
	}
	// no HD de verdade antes de seguir: a troca só pode acontecer com o arquivo novo inteiro lá
	ok = fflush(f) == 0 && fsync(fileno(f)) == 0 && ok;
	return fclose(f) == 0 && ok;
}

// Lê o arquivo inteiro; NULL se não deu ou se não tem o tamanho pedido (0 aceita qualquer um).
static uint8_t *load(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	const long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *data = n > 0 && n <= MAX_PROGRAM && (!*size || (size_t)n == *size) ? malloc((size_t)n) : NULL;
	if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
		free(data);
		data = NULL;
	}
	fclose(f);
	*size = (size_t)n;
	return data;
}

static bool is_program(const uint8_t *data)
{
#ifdef NOSSA_SWITCH
	return IS_MENU ? !memcmp(data, "PFS0", 4) : !memcmp(data + 16, "NRO0", 4);
#else
	return !memcmp(data, "XEX2", 4);
#endif
}

static int install(void)
{
	uint8_t *data = malloc(file_size);
	if (!data)
		return fail("Faltou memória. Reinicie o Xbox e tente de novo.");
	const int n = fetch(file_name, data, file_size);
	char hash[65] = "";
	if (n == (int)file_size)
		hash_text(data, file_size, hash);
	if (cancelled) {
		free(data);
		return UPDATE_FOUND;
	}
	if (n < 0 || strcasecmp(hash, file_hash) || !is_program(data)) {
		free(data);
		return fail(n < 0 ? why(n) : "O arquivo chegou com defeito. Nada foi trocado, tente de novo.");
	}
	bool ok = save(FRESH, data, file_size);
	free(data);
	// lê de volta do HD: só troca se o que ficou gravado é igual ao que foi publicado
	size_t size = file_size;
	uint8_t *back = ok ? load(FRESH, &size) : NULL;
	hash[0] = 0;
	if (back)
		hash_text(back, size, hash);
	free(back);
	if (strcasecmp(hash, file_hash)) {
		remove(FRESH);
		return fail("Não consegui gravar no HD. Veja se há espaço. Nada foi trocado.");
	}
	// a versão de agora fica guardada antes da troca, que é um passo só
	size = 0;
	uint8_t *now = load(update_program(), &size);
	ok = now && save(OLD, now, size);
	free(now);
	if (!ok || rename(FRESH, update_program()) != 0) {
		remove(FRESH);
		return fail("Não consegui trocar o arquivo da dash. A versão de agora continua.");
	}
	remove(TRIAL);
	xsdk_log_write("atualizar: %s no lugar", version);
	return UPDATE_READY;
}

// ---- segundo plano ----

static void *work(void *job)
{
	WORK_SCOPE(ok);
	int result = !ok ? UPDATE_IDLE : job ? install() : look();
	if (result == UPDATE_FAILED && quiet)
		result = UPDATE_IDLE;
	// valem só para este pedido: a lista da Comunidade usa o mesmo caminho
	quiet = cancelled = false;
	__sync_synchronize();
	state = result;
	return NULL;
}

static void start(bool installing)
{
	got_bytes = 0;
	cancelled = false;
	all_bytes = installing ? file_size : 0;
	state = installing ? UPDATE_LOADING : UPDATE_CHECKING;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, STACK_BYTES);
	pthread_t thread;
	if (pthread_create(&thread, &attr, work, installing ? (void *)1 : NULL) == 0)
		pthread_detach(thread);
	else
		state = fail("Faltou memória. Reinicie o Xbox e tente de novo.");
	pthread_attr_destroy(&attr);
}

static void check(const char *running, bool silent)
{
	quiet = silent;
	if (state == UPDATE_CHECKING || state == UPDATE_LOADING || state == UPDATE_READY)
		return;
	snprintf(mine, sizeof mine, "%s", running);
	start(false);
}

void update_check(const char *running) { check(running, false); }

void update_watch(const char *running)
{
	if (state != UPDATE_FOUND)
		check(running, true);
}

void update_install(void)
{
	if (state != UPDATE_FOUND)
		return;
	quiet = false;
	start(true);
}

void update_cancel(void)
{
	if (state == UPDATE_LOADING)
		cancelled = true;
}

bool update_cancelling(void) { return cancelled && state == UPDATE_LOADING; }

void update_repair(void)
{
	if (strcasecmp(update_program(), OLD))
		return;
	FILE *f = fopen(PROGRAM, "rb");
	if (f) {
		fclose(f);
		return;
	}
	size_t size = 0;
	uint8_t *data = load(OLD, &size);
	// pelo mesmo caminho da troca: a dash.xex só passa a existir inteira
	const bool ok = data && save(FRESH, data, size) && rename(FRESH, PROGRAM) == 0;
	free(data);
	xsdk_log_write("atualizar: a dash.xex faltava, %s", ok ? "copiada da anterior" : "e nao deu para copiar");
}

int update_state(void) { return state; }
const char *update_version(void) { return version; }
const char *update_error(void) { return error_text; }
float update_progress(void) { return all_bytes ? (float)got_bytes / (float)all_bytes : 0; }

const char *update_program(void)
{
#ifdef NOSSA_SWITCH
	return porte_programa();
#else
	static char path[128];
	const char *name = ExLoadedImageName ? strrchr(ExLoadedImageName, '\\') : NULL;
	snprintf(path, sizeof path, "game:\\%s", name && name[1] ? name + 1 : "dash.xex");
	return path;
#endif
}
