// Capas por Wi-Fi: busca no Raspberry as imagens que faltam. É um programa à parte, aberto pela dash, que volta para ela no fim:
// assim a parte de rede não gasta a memória da dash nem consegue travá-la.
#define _GNU_SOURCE
#include <errno.h>
#include <fat.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <dswifi9.h>
#include <netinet/in.h>

#include "../fonte/gfx.h"
#include "../fonte/imagens.h"
#include "../fonte/sistema.h"

#define NETWORK "NossaDash" // a rede que o Raspberry cria, sem senha
enum { PORT = 8360, MAX_GAMES = 800, MAX_OWN = 400 };
enum { ACCENT = (int)0xFF1A9FFF, WHITE = (int)0xFFFFFFFF, DIM = (int)0xFF8F98A0 };

char sys_root[128];
bool sys_dsi;
void sys_rest(void) {} // aqui ninguém espera pela tela
bool sys_work(void (*job)(void), int ms) { job(); return true; }
void sys_quick_seek(FILE *f) {}

static uint16_t *vram_low = (uint16_t *)0x06200000;
static Picture picture; // a última que chegou
static char title[100], status[200], detail[160], picture_name[96];
static int done_now, done_all;
static bool stopping;

static uint32_t ms(void) { return (uint32_t)(cpuGetTiming() / (BUS_CLOCK / 1000)); }

static void draw(void)
{
	g_target(g_screen[TOP]);
	g_gradient(0, 0, 256, 192, 0xFF1B2838, 0xFF0B0E14);
	if (picture.image.px) {
		int w = picture.image.w, h = picture.image.h;
		if (h > 128) {
			w = w * 128 / h;
			h = 128;
		}
		g_shadow(128 - w / 2, 88 - h / 2, w, h, 3, 8, 0x90000000);
		g_stretch(&picture.image, 128 - w / 2, 88 - h / 2, w, h, 3, 256);
		g_center(128, 164, F_BOLD, WHITE, 236, picture_name);
	} else {
		g_round(104, 52, 48, 48, 10, 0xFF2C9BF0, 0xFF1568B8);
		g_icon(ICON_PHOTO, 112, 60, 32, WHITE);
		g_center(128, 112, F_HEAD, WHITE, 0, "Capas por Wi-Fi");
	}
	g_target(g_screen[BOTTOM]);
	g_rect(0, 0, 256, 192, 0xFF0E1116);
	g_center(128, 34, F_NAME, WHITE, 240, title);
	g_center(128, 56, F_BODY, DIM, 240, status);
	if (done_all) {
		g_round(24, 82, 208, 10, 5, 0xFF2A3038, 0xFF2A3038);
		const int w = 208 * done_now / done_all;
		if (w >= 10)
			g_round(24, 82, w, 10, 5, 0xFF45B6FF, ACCENT);
	}
	// a explicação em até três linhas, separadas por \n
	const char *s = detail;
	for (int y = 106; *s && y < 160; y += 15) {
		char line[80];
		const size_t n = strcspn(s, "\n");
		snprintf(line, sizeof line, "%.*s", (int)n, s);
		g_center(128, y, F_SMALL, DIM, 244, line);
		s += n + (s[n] == '\n');
	}
	g_rect(0, 174, 256, 18, 0xFF000000);
	g_circle(234 - g_width(F_SMALL, "Voltar"), 183, 12, WHITE);
	g_center(234 - g_width(F_SMALL, "Voltar"), 178, F_TINY, 0xFF000000, 0, "B");
	g_right(248, 178, F_SMALL, WHITE, "Voltar");
	DC_FlushRange(g_screen[TOP], SCREEN_W * SCREEN_H * 2);
	DC_FlushRange(g_screen[BOTTOM], SCREEN_W * SCREEN_H * 2);
	swiWaitForVBlank();
	dmaCopyWords(3, g_screen[TOP], (void *)0x06000000, SCREEN_W * SCREEN_H * 2);
	dmaCopyWords(3, g_screen[BOTTOM], vram_low, SCREEN_W * SCREEN_H * 2);
}

static void say(const char *t, const char *s, const char *d)
{
	snprintf(title, sizeof title, "%s", t);
	snprintf(status, sizeof status, "%s", s);
	snprintf(detail, sizeof detail, "%s", d);
	draw();
}

// espera um quadro; true quando a pessoa pediu para parar
static bool tick(void)
{
	swiWaitForVBlank();
	scanKeys();
	stopping = stopping || keysDown() & KEY_B;
	return stopping;
}

static void leave(void)
{
	if (Wifi_CheckInit()) {
		Wifi_DisconnectAP();
		Wifi_DisableWifi();
		for (int i = 0; i < 10; i++)
			swiWaitForVBlank();
	}
	exit(0); // a dash deixou o caminho de volta pronto
}

static void finish(const char *t, const char *s, const char *d)
{
	say(t, s, d);
	do {
		swiWaitForVBlank();
		scanKeys();
	} while (!(keysDown() & (KEY_A | KEY_B | KEY_START | KEY_TOUCH)));
	leave();
}

static const char *full(const char *path)
{
	static char to[300];
	snprintf(to, sizeof to, "%s%s", sys_root, path);
	return to;
}

// ---- a rede ----

static struct in_addr server;

static bool join(void)
{
	say("Procurando o Raspberry", "Rede " NETWORK, "");
	Wifi_ScanMode();
	Wifi_AccessPoint ap;
	bool found = false;
	for (uint32_t from = ms(); !found && ms() - from < 25000;) {
		if (tick())
			leave();
		for (int i = Wifi_GetNumAP() - 1; i >= 0 && !found; i--)
			found = Wifi_GetAPData(i, &ap) == WIFI_RETURN_OK && !strcmp(ap.ssid, NETWORK) && ap.security_type == AP_SECURITY_OPEN;
	}
	if (!found)
		return false;
	say("Conectando ao Raspberry", "Rede " NETWORK, "");
	for (int turn = 0; turn < 3; turn++) {
		Wifi_SetIP(0, 0, 0, 0, 0);
		if (Wifi_ConnectOpenAP(&ap))
			continue;
		for (uint32_t from = ms(); ms() - from < 20000;) {
			if (tick())
				leave();
			const int now = Wifi_AssocStatus();
			if (now == ASSOCSTATUS_ASSOCIATED) {
				struct in_addr mask, dns1, dns2;
				Wifi_GetIPInfo(&server, &mask, &dns1, &dns2); // quem deu o endereço é o próprio Raspberry
				return true;
			}
			if (now == ASSOCSTATUS_CANNOTCONNECT)
				break;
		}
		Wifi_DisconnectAP();
	}
	return false;
}

enum { LOST = -1, STOPPED = -2, NO_ROOM = -3 };

static bool again(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINPROGRESS || e == EALREADY; }

// Pede uma página e grava em `to`. Devolve o número do HTTP (200, 404...) ou um dos de cima.
static int get(const char *what, const char *to)
{
	static char text[8192];
	const int s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0)
		return LOST;
	int on = 1, code = LOST;
	ioctl(s, FIONBIO, &on);
	const struct sockaddr_in at = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr = server };
	FILE *f = NULL;
	uint32_t from = ms();
	while (connect(s, (const struct sockaddr *)&at, sizeof at) && errno != EISCONN) {
		if (!again(errno) || ms() - from > 10000)
			goto end;
		if (tick()) {
			code = STOPPED;
			goto end;
		}
	}
	const int n = snprintf(text, sizeof text, "GET %s HTTP/1.0\r\nHost: nossa-dash\r\n\r\n", what);
	for (int sent = 0; sent < n;) {
		const int k = (int)send(s, text + sent, (size_t)(n - sent), 0);
		if (k > 0)
			sent += k;
		else if (!again(errno) || ms() - from > 15000 || tick())
			goto end;
	}
	// o cabeçalho pode chegar em pedaços; depois dele, tudo é o arquivo
	int have = 0, status_code = 0;
	long left = -1;
	from = ms();
	while (left) {
		const int room = (int)sizeof text - 1 - have;
		const int k = (int)recv(s, text + have, (size_t)room, 0);
		if (k < 0) {
			// a primeira resposta demora: o Raspberry pode estar baixando da internet
			if (!again(errno) || ms() - from > (status_code ? 10000u : 60000u))
				goto end;
			if (tick()) {
				code = STOPPED;
				goto end;
			}
			continue;
		}
		if (!k)
			break;
		from = ms();
		have += k;
		if (!status_code) {
			text[have] = 0;
			char *const end = strstr(text, "\r\n\r\n"), *size = strcasestr(text, "content-length:");
			if (!end) {
				if (have >= 2048)
					goto end;
				continue;
			}
			if (sscanf(text, "HTTP/%*s %d", &status_code) != 1 || !status_code || !size || size > end)
				goto end;
			left = atol(size + 15);
			if (status_code != 200) {
				code = status_code;
				goto end;
			}
			have -= (int)(end + 4 - text);
			memmove(text, end + 4, (size_t)have);
			f = fopen(full(to), "wb");
			if (!f) {
				code = NO_ROOM;
				goto end;
			}
		}
		if (have > left)
			have = (int)left;
		if (fwrite(text, 1, (size_t)have, f) != (size_t)have) {
			code = NO_ROOM;
			goto end;
		}
		left -= have;
		have = 0;
	}
	code = left ? LOST : status_code;
end:
	closesocket(s);
	if (f && fclose(f) && code == 200)
		code = NO_ROOM;
	if (f && code != 200)
		remove(full(to));
	return code;
}

// ---- os jogos ----

typedef struct {
	char key[5], file[100], name[64];
} Game;
static Game *games;
static int game_count, fresh;

// a lista que a dash deixou: código, nome do arquivo e nome do jogo, separados por tabulação
static bool load_games(void)
{
	FILE *f = fopen(full("/NossaDash/wifi.txt"), "r");
	char line[300];
	games = calloc(MAX_GAMES, sizeof *games);
	while (f && games && game_count < MAX_GAMES && fgets(line, sizeof line, f)) {
		Game *g = &games[game_count];
		char *file = strchr(line, '\t'), *name = file ? strchr(file + 1, '\t') : NULL;
		if (!name || file - line != 4)
			continue;
		*file++ = *name++ = 0;
		name[strcspn(name, "\r\n")] = 0;
		snprintf(g->key, sizeof g->key, "%.4s", line);
		snprintf(g->file, sizeof g->file, "%s", file);
		snprintf(g->name, sizeof g->name, "%.63s", name);
		game_count++;
	}
	if (f)
		fclose(f);
	return games;
}

static bool there(const char *path)
{
	struct stat st;
	return !stat(full(path), &st);
}

// as reduzidas de antes não valem mais: a dash faz de novo
static void forget(const char *key)
{
	char path[64];
	for (const char *c = "cftb"; *c; c++) {
		snprintf(path, sizeof path, "/NossaDash/cache/%c/%s.IMG", *c, key);
		remove(full(path));
	}
}

static void show(const char *path, const char *name)
{
	Picture p = { 0 };
	if (!picture_load(full(path), 200, 128, &p))
		return;
	image_free(&picture.image);
	picture = p;
	snprintf(picture_name, sizeof picture_name, "%s", name);
}

static const char TEMP[] = "/NossaDash/wifi.tmp";

// true se dá para continuar
static bool fetch(const char *what, const char *to, const char *name)
{
	int code = LOST;
	for (int turn = 0; turn < 3 && code == LOST; turn++)
		code = get(what, TEMP);
	if (code == STOPPED)
		return false;
	if (code == LOST)
		finish("O Raspberry parou de responder", "O que já chegou está guardado", "Chegue mais perto dele e tente de novo:\na dash continua de onde parou.");
	if (code == NO_ROOM)
		finish("O cartão SD não aceitou gravar", "", "Veja se ele tem espaço livre e se a trava\ndo adaptador está solta.");
	if (code == 503)
		finish("O Raspberry está sem internet", "O que já chegou está guardado", "Veja o cabo de rede dele e tente de novo:\na dash continua de onde parou.");
	if (code != 200)
		return true; // o Raspberry não tem esta
	char from[300];
	snprintf(from, sizeof from, "%s", full(TEMP));
	remove(full(to));
	if (!rename(from, full(to))) {
		fresh++;
		if (strncmp(what, "/1/fundo", 8) && strncmp(what, "/1/print", 8))
			show(to, name); // em cima ficam só as capas
	}
	return true;
}

// a pasta de capas do Raspberry, copiada para a pasta Capas do cartão
static bool own_covers(void)
{
	typedef struct {
		int id, bytes;
		char name[100];
	} Own;
	say("Olhando as suas capas", "Pasta capas do Raspberry", "");
	const int code = get("/1/minhas", TEMP);
	if (code == STOPPED)
		return false;
	FILE *f = code == 200 ? fopen(full(TEMP), "r") : NULL;
	Own *own = f ? calloc(MAX_OWN, sizeof *own) : NULL;
	char line[200], what[40], to[120];
	int n = 0;
	while (own && n < MAX_OWN && fgets(line, sizeof line, f))
		if (sscanf(line, "%d %d %99[^\r\n]", &own[n].id, &own[n].bytes, own[n].name) == 3 && !strpbrk(own[n].name, "/\\:"))
			n++;
	if (f)
		fclose(f);
	bool go = true;
	done_all = n;
	for (int i = 0; i < n && go; i++) {
		struct stat st;
		snprintf(to, sizeof to, "/Capas/%s.jpg", own[i].name);
		done_now = i;
		if (!stat(full(to), &st) && st.st_size == own[i].bytes)
			continue;
		snprintf(what, sizeof what, "%d de %d", i + 1, n);
		say("Copiando as suas capas", what, own[i].name);
		snprintf(what, sizeof what, "/1/minha/%d", own[i].id);
		go = fetch(what, to, own[i].name);
		for (int k = 0; k < game_count; k++)
			if (!strcasecmp(games[k].file, own[i].name))
				forget(games[k].key);
	}
	free(own);
	return go;
}

static bool game_images(void)
{
	static const struct {
		const char *ask, *folder;
	} kinds[] = { { "capa", "capas" }, { "fundo", "fundos" }, { "print", "prints" } };
	char line[80], what[40], to[64], other[64];
	done_all = game_count;
	for (int i = 0; i < game_count; i++) {
		const Game *g = &games[i];
		bool said = false;
		const int before = fresh;
		done_now = i;
		for (int k = 0; k < 3; k++) {
			snprintf(to, sizeof to, "/NossaDash/%s/%s.jpg", kinds[k].folder, g->key);
			snprintf(other, sizeof other, "/NossaDash/%s/%s.png", kinds[k].folder, g->key);
			if (there(to) || there(other))
				continue;
			if (!said) {
				snprintf(line, sizeof line, "Jogo %d de %d", i + 1, game_count);
				say(g->name, line, "Capa, fundo e capturas de tela");
				said = true;
			}
			snprintf(what, sizeof what, "/1/%s/%s", kinds[k].ask, g->key);
			if (!fetch(what, to, g->name))
				return false;
		}
		if (fresh != before)
			forget(g->key);
	}
	done_now = done_all;
	return true;
}

int main(int argc, char **argv)
{
	defaultExceptionHandler();
	cpuStartTiming(0);
	sys_dsi = isDSiMode();
	videoSetMode(MODE_5_2D);
	videoSetModeSub(MODE_5_2D);
	vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	lcdMainOnTop();
	for (int s = 0; s < 2; s++)
		g_screen[s] = calloc(SCREEN_W * SCREEN_H, 2);
	if (!g_screen[0] || !g_screen[1])
		exit(0);
	if (!fatInitDefault())
		finish("O cartão SD não respondeu", "", "");
	const char *drive = fatGetDefaultDrive();
	snprintf(sys_root, sizeof sys_root, "%.*s", (int)strcspn(drive, "/"), drive);
	if (!load_games())
		finish("Faltou memória", "", "");
	say("Ligando o Wi-Fi", "", "");
	if (!Wifi_InitDefault(INIT_ONLY | WIFI_ENABLE_LED))
		finish("O Wi-Fi não ligou", "", "Desligue o console e tente de novo.");
	if (!join())
		finish("Não achei o Raspberry", "Rede " NETWORK, "Veja se ele está ligado e perto do console.\nPara preparar, siga o LEIA-ME da pasta\nNossaDash/raspberry do cartão.");
	if (get("/1/oi", TEMP) != 200)
		finish("O Raspberry não respondeu", "Conectou na rede, mas faltou o programa", "Reinicie o Raspberry e tente de novo.");
	const bool all = own_covers() && game_images();
	remove(full(TEMP));
	char line[80];
	snprintf(line, sizeof line, !fresh ? "Nada de novo desta vez" : fresh == 1 ? "1 imagem nova" : "%d imagens novas", fresh);
	finish(all ? "Pronto" : "Parou no meio", line, all ? "Aperte A para voltar à dash." : "O que já chegou está guardado.\nDa próxima vez, continua de onde parou.");
}
