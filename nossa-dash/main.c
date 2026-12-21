// Nossa Dash: dashboard própria no estilo SteamOS. Start abre o menu.
#include <dirent.h>
#include <unistd.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include <arpa/inet.h>

#include "covers.h"
#include "ftp.h"
#include "system.h"
#include "transfer.h"
#include "ui.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/net.h"
#include "xsdk/present.h"
#include "xsdk/texture.h"
#include "xsdk/xam.h"

enum { MAX_ITEMS = 128, TABS = 5, CARDS = 3, MAX_RECENT = 8, MAX_FILES = 256, ROWS = 15, MAX_FOLDERS = 16 };

typedef struct {
	char name[64];
	char path[256];
	bool game;
} Item;

static Item items[MAX_ITEMS];
static int count;
static bool scanning_games;
// itens da aba atual
static int shown[MAX_ITEMS];
static int shown_count;

// favoritos e recentes, guardados em game:\dados.txt
static char favs[MAX_ITEMS][256];
static int fav_count;
static char recents[MAX_RECENT][256];
static int recent_count;
static bool reverse_order;
static int theme;
static bool download_covers = true;
static bool ftp_allowed = true;
static bool show_stats;
static int screen_size = 100;
// pastas de jogos escolhidas pelo usuário e itens ocultos
static char folders[MAX_FOLDERS][256];
static int folder_count;
static char hidden[MAX_ITEMS][256];
static int hidden_count;

static int find(char list[][256], int n, const char *path)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(list[i], path))
			return i;
	return -1;
}

static void save_data(void)
{
	FILE *f = fopen("game:\\dados.txt", "wb");
	if (!f)
		return;
	fprintf(f, "O %d\n", reverse_order);
	fprintf(f, "T %d\n", theme);
	fprintf(f, "C %d\n", download_covers);
	fprintf(f, "N %d\n", ftp_allowed);
	fprintf(f, "D %d\n", show_stats);
	fprintf(f, "Z %d\n", screen_size);
	for (int i = 0; i < fav_count; i++)
		fprintf(f, "F %s\n", favs[i]);
	for (int i = 0; i < recent_count; i++)
		fprintf(f, "R %s\n", recents[i]);
	for (int i = 0; i < folder_count; i++)
		fprintf(f, "P %s\n", folders[i]);
	for (int i = 0; i < hidden_count; i++)
		fprintf(f, "H %s\n", hidden[i]);
	fclose(f);
}

static void load_data(void)
{
	FILE *f = fopen("game:\\dados.txt", "rb");
	if (!f)
		return;
	char line[300];
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strlen(line) < 3)
			continue;
		if (line[0] == 'O')
			reverse_order = line[2] == '1';
		else if (line[0] == 'C')
			download_covers = line[2] != '0';
		else if (line[0] == 'Z') {
			const int size = atoi(line + 2);
			if (size >= 80 && size <= 100)
				screen_size = size;
		} else if (line[0] == 'D')
			show_stats = line[2] == '1';
		else if (line[0] == 'N')
			ftp_allowed = line[2] != '0';
		else if (line[0] == 'T')
			theme = line[2] >= '0' && line[2] < '0' + 7 ? line[2] - '0' : 0;
		else if (line[0] == 'F' && fav_count < MAX_ITEMS)
			snprintf(favs[fav_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'R' && recent_count < MAX_RECENT)
			snprintf(recents[recent_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'P' && folder_count < MAX_FOLDERS)
			snprintf(folders[folder_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'H' && hidden_count < MAX_ITEMS)
			snprintf(hidden[hidden_count++], 256, "%.255s", line + 2);
	}
	fclose(f);
}

static void toggle_favorite(const char *path)
{
	const int i = find(favs, fav_count, path);
	if (i >= 0)
		memmove(favs[i], favs[i + 1], (size_t)(--fav_count - i) * 256);
	else if (fav_count < MAX_ITEMS)
		snprintf(favs[fav_count++], 256, "%s", path);
	save_data();
}

// Montagem de pacote STFS (xam 0x269), como o Freestyle Dash faz; 0xFE = nenhum usuário.
uint32_t XamContentOpenFile(uint32_t user_index, const char *root, const char *path, uint32_t flags,
	uint32_t unknown1, uint32_t unknown2, uint32_t *unknown3);

// Pacote GOD/Arcade: o arquivo sem extensão dentro de 00007000, 000D0000 ou 00080000.
static bool is_package(const char *path)
{
	return strstr(path, "\\00007000\\") || strstr(path, "\\000D0000\\") || strstr(path, "\\00080000\\");
}

// Abrir o arquivo do pacote direto derruba para a dash da Microsoft: monta como godpkg: e abre o default.xex de dentro.
static void launch_package(const char *path)
{
	char device[300];
	if (!strncasecmp(path, "hdd:\\", 5))
		snprintf(device, sizeof device, "\\Device\\Harddisk0\\Partition1\\%s", path + 5);
	else if (!strncasecmp(path, "usb:\\", 5))
		snprintf(device, sizeof device, "\\Device\\Mass0\\%s", path + 5);
	else
		snprintf(device, sizeof device, "%s", path);
	const uint32_t r = XamContentOpenFile(0xFE, "godpkg", device, 0x4000043, 0, 0, NULL);
	xsdk_log_write("dash: montar %s -> 0x%08X", device, (unsigned)r);
	if (r != 0)
		return;
	xsdk_launch("godpkg:\\default.xex", NULL, 0);
	xsdk_log_write("dash: nao abriu godpkg:\\default.xex");
	XamContentClose("\\??\\godpkg", NULL);
}

// Anota nos recentes e abre; só volta se não conseguir.
static void launch(const char *path)
{
	char copy[256];
	snprintf(copy, sizeof copy, "%s", path);
	int i = find(recents, recent_count, copy);
	if (i < 0)
		i = recent_count < MAX_RECENT ? recent_count++ : MAX_RECENT - 1;
	memmove(recents[1], recents[0], (size_t)i * 256);
	memcpy(recents[0], copy, 256);
	save_data();
	if (is_package(copy)) {
		launch_package(copy);
		return;
	}
	xsdk_launch(copy, NULL, 0);
	xsdk_log_write("dash: nao abriu %s", copy);
}


// Os dois primeiros bytes do TitleID são a editora. Só estas contam como jogo;
// homebrew não tem TitleID ou usa um código próprio, e vai para Programas.
static bool is_retail_game(const char *xex)
{
	static const char *const publishers =
		"AC AH AQ AS AT AV BA BL BM BS BU CC CK CM CT CV DC EA EM ES FS GE GV HB HE HP HS IF IG IP IS "
		"JA JW KA KN KO KU LA LS MD MJ MS MW MY NK NM PC PL RS SA SC SE SF SN SQ SW TC TD TH TK TM TQ TT "
		"US VC VE VG VU WB WP WR XA XB XK XL XM YB ZD ";
	const uint32_t id = title_id(xex);
	const char code[4] = { (char)(id >> 24), (char)(id >> 16), ' ', 0 };
	return code[0] >= 'A' && code[1] >= '0' && strstr(publishers, code) != NULL;
}

// Entra na lista a pasta que tiver default.xex ou um .xex com o nome dela.
static bool add_if_title(const char *folder, const char *name)
{
	char path[256];
	const char *tries[] = { "default", name };
	for (int i = 0; i < 2; i++) {
		if (snprintf(path, sizeof path, "%s\\%s.xex", folder, tries[i]) >= (int)sizeof path)
			continue;
		FILE *f = fopen(path, "rb");
		if (!f)
			continue;
		fclose(f);
		bool skip = false;
		for (int k = 0; k < count; k++)
			skip |= !strcasecmp(items[k].path, path);
		for (int k = 0; k < hidden_count; k++)
			skip |= !strcmp(hidden[k], path);
		if (!skip && count < MAX_ITEMS) {
			snprintf(items[count].name, sizeof items[count].name, "%.63s", name);
			items[count].game = scanning_games && is_retail_game(path);
			snprintf(items[count].path, sizeof items[count].path, "%s", path);
			xsdk_log_write("dash: %s", path);
			count++;
		}
		return true;
	}
	return false;
}

static void scan(const char *base)
{
	DIR *dir = opendir(base);
	if (!dir)
		return;
	struct dirent *e;
	while ((e = readdir(dir)) != NULL) {
		// o exploit e a própria dash ficam de fora
		if (e->d_name[0] == '.' || !strncasecmp(e->d_name, "BadUpdatePayload", 16) || !strcasecmp(e->d_name, "NossaDash"))
			continue;
		char folder[256];
		const char *sep = base[strlen(base) - 1] == '\\' ? "" : "\\";
		if (snprintf(folder, sizeof folder, "%s%s%s", base, sep, e->d_name) < (int)sizeof folder)
			add_if_title(folder, e->d_name);
	}
	closedir(dir);
}

// Jogos e Arcade instalados (GOD): Content\0000000000000000\<TitleID>\00007000 ou 000D0000\<pacote>.
// Abre-se o próprio arquivo do pacote; o XAM monta e roda o default.xex de dentro.
static void add_package(const char *path)
{
	uint8_t head[0x512];
	FILE *f = fopen(path, "rb");
	if (!f)
		return;
	const size_t n = fread(head, 1, sizeof head, f);
	fclose(f);
	if (n < sizeof head || (memcmp(head, "LIVE", 4) && memcmp(head, "PIRS", 4) && memcmp(head, "CON ", 4)))
		return;
	for (int k = 0; k < count; k++)
		if (!strcasecmp(items[k].path, path))
			return;
	for (int k = 0; k < hidden_count; k++)
		if (!strcmp(hidden[k], path))
			return;
	if (count >= MAX_ITEMS)
		return;
	// nome de exibição em UTF-16 big endian, em 0x411; fora do ASCII vira o mais próximo possível
	char name[64];
	int len = 0;
	for (int i = 0; i < 63 && len < 63; i++) {
		const unsigned c = (unsigned)head[0x411 + i * 2] << 8 | head[0x412 + i * 2];
		if (!c)
			break;
		name[len++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
	}
	name[len] = 0;
	const uint32_t id = (uint32_t)head[0x360] << 24 | head[0x361] << 16 | head[0x362] << 8 | head[0x363];
	if (!len)
		snprintf(name, sizeof name, "%08X", (unsigned)id);
	snprintf(items[count].name, sizeof items[count].name, "%s", name);
	snprintf(items[count].path, sizeof items[count].path, "%s", path);
	// homebrew empacotado (XeXMenu, C0DE9999) vai para Programas
	items[count].game = is_retail_game(path);
	xsdk_log_write("dash: GOD %s (%s)", path, name);
	count++;
}

// Procura <TitleID>\00007000 (GOD), 000D0000 (Arcade) e 00080000 (demo) logo abaixo de base.
static void scan_god_root(const char *base, int depth)
{
	DIR *titles = opendir(base);
	if (!titles)
		return;
	struct dirent *t;
	while ((t = readdir(titles)) != NULL) {
		if (t->d_name[0] == '.' || !strcasecmp(t->d_name, "FFFE07D1") || !strcasecmp(t->d_name, "NossaDash"))
			continue;
		char sub[256];
		if (snprintf(sub, sizeof sub, "%s\\%s", base, t->d_name) >= (int)sizeof sub)
			continue;
		static const char *const kinds[] = { "00007000", "000D0000", "00080000" };
		bool any = false;
		for (int k = 0; k < 3; k++) {
			char folder[256];
			if (snprintf(folder, sizeof folder, "%s\\%s", sub, kinds[k]) >= (int)sizeof folder)
				continue;
			DIR *packs = opendir(folder);
			if (!packs)
				continue;
			any = true;
			struct dirent *e;
			while ((e = readdir(packs)) != NULL) {
				char path[256];
				// a pasta .data ao lado guarda os blocos; o pacote é o arquivo sem extensão
				if (e->d_name[0] == '.' || strchr(e->d_name, '.') ||
					snprintf(path, sizeof path, "%s\\%s", folder, e->d_name) >= (int)sizeof path)
					continue;
				add_package(path);
			}
			closedir(packs);
		}
		// Games\Nome do jogo\<TitleID>\00007000: desce mais um nível
		if (!any && depth > 0)
			scan_god_root(sub, depth - 1);
	}
	closedir(titles);
}

static void scan_packages(const char *drive)
{
	char base[128];
	// Content\<perfil ou 0000000000000000>\<TitleID>\...
	snprintf(base, sizeof base, "%sContent", drive);
	scan_god_root(base, 1);
}

static int by_name(const void *a, const void *b)
{
	const int r = strcasecmp(((const Item *)a)->name, ((const Item *)b)->name);
	return reverse_order ? -r : r;
}

// TitleID do jogo no leitor, 0 sem disco. Quem olha é uma thread à parte, porque o leitor demora a responder.
static volatile uint32_t disc_id;
static volatile bool disc_moved;

static void scan_all(void)
{
	// o disco só é consultado ao abrir a dash e ao atualizar com Y, sem thread em segundo plano
	disc_id = transfer_busy() ? disc_id : title_id("dvd:\\default.xex");
	static const char *const drives[] = { "hdd:\\", "usb:\\" };
	static const char *const game_dirs[] = { "Games", "Jogos", "XBOX 360", "XBLA", "Xbox Original" };
	count = 0;
	// primeiro as pastas de jogos, pra que o item já entre marcado como jogo
	scanning_games = true;
	for (int d = 0; d < 2; d++)
		for (int g = 0; g < 5; g++) {
			char base[128];
			snprintf(base, sizeof base, "%s%s", drives[d], game_dirs[g]);
			scan(base);
			scan_god_root(base, 1);
		}
	for (int i = 0; i < folder_count; i++) {
		scan(folders[i]);
		scan_god_root(folders[i], 1);
	}
	for (int d = 0; d < 2; d++)
		scan_packages(drives[d]);
	scanning_games = false;
	for (int d = 0; d < 2; d++) {
		char base[128];
		scan(drives[d]);
		snprintf(base, sizeof base, "%sApps", drives[d]);
		scan(base);
	}
	qsort(items, (size_t)count, sizeof items[0], by_name);
	// o jogo que está no leitor vem na frente de todos
	if (disc_id && count < MAX_ITEMS) {
		memmove(&items[1], &items[0], (size_t)count * sizeof items[0]);
		snprintf(items[0].name, sizeof items[0].name, "Disco no leitor");
		snprintf(items[0].path, sizeof items[0].path, "dvd:\\default.xex");
		items[0].game = true;
		count++;
	}
	xsdk_log_write("dash: %d itens", count);
}

static bool ftp_on;
static bool hide_armed;

// Grava o quadro (BGRA, 1280x720) em game:\\tela.raw para o PC conferir.
static bool save_screen(uint32_t address)
{
	XsdkTexture frame;
	if (!NT_SUCCESS(xsdk_gpu_wait(xsdk_gpu_fence(), 1000)) ||
		!NT_SUCCESS(xsdk_texture_init(&frame, XSDK_FORMAT_A8R8G8B8, 1280, 720, 1, true)))
		return false;
	xsdk_texture_attach(&frame, xsdk_present_pixels(address));
	const size_t bytes = 1280 * 720 * 4;
	uint32_t *pixels = malloc(bytes);
	if (!pixels)
		return false;
	// o quadro inteiro numa gravação só: linha por linha levava mais de 30 s
	xsdk_texture_download_rows(&frame, 0, 0, 720, pixels, 1280 * 4);
	FILE *f = fopen("game:\\tela.raw", "wb");
	bool ok = f != NULL;
	if (f) {
		setvbuf(f, NULL, _IONBF, 0);
		ok = fwrite(pixels, 1, bytes, f) == bytes;
		ok = fclose(f) == 0 && ok;
	}
	free(pixels);
	return ok;
}

static const char *const tab_names[TABS] = { "Jogos", "Programas", "Favoritos", "Recentes", "Tudo" };

static void filter(int tab)
{
	shown_count = 0;
	if (tab == 3) {
		for (int r = 0; r < recent_count; r++)
			for (int i = 0; i < count; i++)
				if (!strcmp(items[i].path, recents[r]))
					shown[shown_count++] = i;
		return;
	}
	for (int i = 0; i < count; i++)
		if (tab == 4 || (tab == 2 ? find(favs, fav_count, items[i].path) >= 0 : (tab == 0) == items[i].game))
			shown[shown_count++] = i;
}

// ---- explorador de arquivos (só navega e abre .xex) ----
typedef struct {
	char name[64];
	bool folder;
	long size;
} Entry;

static Entry files[MAX_FILES];
static int file_count, file_sel;
static char cwd[256]; // vazio = lista de unidades

static int by_entry(const void *a, const void *b)
{
	const Entry *x = a, *y = b;
	return x->folder != y->folder ? y->folder - x->folder : strcasecmp(x->name, y->name);
}

static void browse(const char *path)
{
	char target[256];
	snprintf(target, sizeof target, "%s", path);
	file_count = file_sel = 0;
	snprintf(cwd, sizeof cwd, "%s", target);
	if (!target[0]) {
		files[file_count++] = (Entry){ "hdd:", true, 0 };
		files[file_count++] = (Entry){ "usb:", true, 0 };
		return;
	}
	DIR *dir = opendir(target);
	if (!dir)
		return;
	struct dirent *e;
	while (file_count < MAX_FILES && (e = readdir(dir)) != NULL) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		char full[320];
		struct stat st = { 0 };
		snprintf(full, sizeof full, "%s%s", target, e->d_name);
		stat(full, &st);
		snprintf(files[file_count].name, sizeof files[0].name, "%.63s", e->d_name);
		files[file_count].folder = S_ISDIR(st.st_mode);
		files[file_count++].size = (long)st.st_size;
	}
	closedir(dir);
	qsort(files, (size_t)file_count, sizeof files[0], by_entry);
}

static void browse_up(void)
{
	const size_t n = strlen(cwd);
	if (n <= 5) {
		browse("");
		return;
	}
	char parent[256];
	snprintf(parent, sizeof parent, "%.*s", (int)n - 1, cwd);
	char *slash = strrchr(parent, '\\');
	if (slash)
		slash[1] = 0;
	browse(parent);
}

static void browse_open(void)
{
	if (!file_count)
		return;
	char next[330];
	const Entry *e = &files[file_sel];
	if (e->folder) {
		snprintf(next, sizeof next, "%s%s\\", cwd, e->name);
		if (strlen(next) < sizeof cwd)
			browse(next);
		return;
	}
	const char *dot = strrchr(e->name, '.');
	snprintf(next, sizeof next, "%s%s", cwd, e->name);
	// o exploit não se abre por aqui
	if (dot && !strcasecmp(dot, ".xex") && !strstr(cwd, "BadUpdatePayload") && strlen(next) < 256)
		launch(next);
}

static void toggle_folder(void)
{
	if (!cwd[0] || !file_count || !files[file_sel].folder)
		return;
	char path[330];
	snprintf(path, sizeof path, "%s%s", cwd, files[file_sel].name);
	if (strlen(path) > 255)
		return;
	const int i = find(folders, folder_count, path);
	if (i >= 0)
		memmove(folders[i], folders[i + 1], (size_t)(--folder_count - i) * 256);
	else if (folder_count < MAX_FOLDERS)
		snprintf(folders[folder_count++], 256, "%.255s", path);
	save_data();
	scan_all();
}

#include "screens.inc"

static bool fopen_ok(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f)
		fclose(f);
	return f != NULL;
}

int main(void)
{
	xsdk_log_write("dash: v6.5");
	mkdir("game:\\sys", 0777);
	NTSTATUS status = xsdk_gpu_open();
	uint32_t width = 0, height = 0;
	if (NT_SUCCESS(status))
		status = xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &width, &height);
	if (!NT_SUCCESS(status) || !ui_init()) {
		xsdk_log_write("dash: video falhou: 0x%08X", (unsigned)status);
		return 1;
	}
	load_data();
	scan_all();
	ftp_set_enabled(ftp_allowed);
	ftp_on = ftp_start();
	// Primeira vez que abre: mostra o setup (estilo, capas, abrir ao ligar). O marcador só é gravado ao concluir.
	bool setup = !fopen_ok("game:\\primeira-vez.txt");
	int setup_sel = 0;
	bool setup_boot = true;
	const char *setup_message = "";
	ui_set_scale(screen_size);
	covers_start(download_covers);
	int tab = 0, selected = 0, row = 0, card = 0, view = HOME;
	filter(tab);
	// under: tela por baixo do menu; slide: animações que voltam a zero
	int under = HOME, last_selected = 0, last_view = HOME;
	float row_slide = 0, menu_slide = 0;
	// Começa com tudo apertado: o A que abriu a dash não conta.
	uint16_t before = 0xFFFF;
	for (;;) {
		INPUT_STATE input = { 0 };
		if (XamInputGetState(0, 0, &input) != ERROR_SUCCESS)
			input = (INPUT_STATE){ 0 };
		uint16_t now = input.gamepad.buttons;
		if (input.gamepad.thumb_lx < -16000)
			now |= INPUT_GAMEPAD_DPAD_LEFT;
		if (input.gamepad.thumb_lx > 16000)
			now |= INPUT_GAMEPAD_DPAD_RIGHT;
		if (input.gamepad.thumb_ly > 16000)
			now |= INPUT_GAMEPAD_DPAD_UP;
		if (input.gamepad.thumb_ly < -16000)
			now |= INPUT_GAMEPAD_DPAD_DOWN;
		uint16_t pressed = (uint16_t)((now & ~before) | ftp_key_wanted());
		before = now;
		if (setup) {
			const int sup = pressed & INPUT_GAMEPAD_DPAD_UP ? 1 : 0, sdown = pressed & INPUT_GAMEPAD_DPAD_DOWN ? 1 : 0;
			const int sstep = (pressed & INPUT_GAMEPAD_DPAD_RIGHT ? 1 : 0) - (pressed & INPUT_GAMEPAD_DPAD_LEFT ? 1 : 0);
			const bool ok = pressed & INPUT_GAMEPAD_A;
			setup_sel = (setup_sel + sdown - sup + SETUP_ITEMS) % SETUP_ITEMS;
			if (setup_sel == 0 && sstep)
				theme = (theme + sstep + THEMES) % THEMES;
			if (setup_sel == 1 && (sstep || ok)) {
				download_covers = !download_covers;
				covers_set_download(download_covers);
			}
			if (setup_sel == 2 && (sstep || ok))
				setup_boot = !setup_boot;
			if (setup_sel == 3 && sstep) {
				const int size = screen_size + sstep;
				if (size >= 80 && size <= 100) {
					screen_size = size;
					ui_set_scale(screen_size);
				}
			}
			if ((setup_sel == SETUP_ITEMS - 1 && ok) || (pressed & (INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK))) {
				const char *result = "";
				if (setup_boot && !system_autoboot())
					result = system_set_autoboot(true);
				autoboot = system_autoboot();
				save_data();
				FILE *mark = fopen("game:\\primeira-vez.txt", "wb");
				if (mark) {
					fputs("setup feito\n", mark);
					fclose(mark);
				}
				setup = false;
				message = result;
			}
			pressed = 0;
		}
		if ((pressed & (INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) && view != MENU) {
			if (view == HOME || view == LIBRARY)
				under = view;
			view = MENU;
			menu_sel = 0;
			confirm = -1;
			message = "";
			pressed = 0;
		}
		const int up = pressed & INPUT_GAMEPAD_DPAD_UP ? 1 : 0, down = pressed & INPUT_GAMEPAD_DPAD_DOWN ? 1 : 0;
		const int step = (pressed & INPUT_GAMEPAD_DPAD_RIGHT ? 1 : 0) - (pressed & INPUT_GAMEPAD_DPAD_LEFT ? 1 : 0);
		if (view == MENU || view == SETTINGS || view == POWER) {
			const int n = view == MENU ? MENU_ITEMS : view == SETTINGS ? SETTINGS_ITEMS : POWER_ITEMS;
			if (up || down) {
				menu_sel = (menu_sel + down - up + n) % n;
				confirm = -1;
			}
			if (view == SETTINGS && menu_sel == 7 && step) {
				const int size = screen_size + step * 1;
				if (size >= 80 && size <= 100) {
					screen_size = size;
					ui_set_scale(screen_size);
					save_data();
				}
			}
			if (pressed & (INPUT_GAMEPAD_B | INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) {
				view = view == MENU ? under : MENU;
				menu_sel = 0;
				confirm = -1;
				message = "";
			} else if ((pressed & INPUT_GAMEPAD_A) && view == MENU) {
				if (menu_sel <= 1) {
					view = under = menu_sel ? LIBRARY : HOME;
				} else if (menu_sel == 2) {
					view = DISC;
				} else if (menu_sel == 3) {
					browse("");
					view = FILES;
				} else if (menu_sel == 4) {
					message = "";
					view = NET;
				} else if (menu_sel == 5) {
					autoboot = system_autoboot();
					view = SETTINGS;
				} else if (menu_sel == 6) {
					view = INFO;
				} else if (menu_sel == 7) {
					launch("hdd:\\Games\\XeXMenu\\default.xex");
				} else {
					view = POWER;
				}
				menu_sel = 0;
			} else if ((pressed & INPUT_GAMEPAD_A) && view == SETTINGS) {
				if (menu_sel == 0) {
					// mexe no boot: pede confirmação
					if (confirm == 0) {
						message = system_set_autoboot(!autoboot);
						autoboot = system_autoboot();
						confirm = -1;
					} else {
						confirm = 0;
					}
				} else if (menu_sel == 1) {
					theme = (theme + 1) % THEMES;
					save_data();
				} else if (menu_sel == 7) {
					// ajustado com esquerda e direita
				} else if (menu_sel == 6) {
					show_stats = !show_stats;
					save_data();
				} else if (menu_sel == 5) {
					ftp_allowed = !ftp_allowed;
					ftp_set_enabled(ftp_allowed);
					save_data();
				} else if (menu_sel == 4) {
					download_covers = !download_covers;
					covers_set_download(download_covers);
					covers_retry();
					save_data();
				} else {
					if (menu_sel == 2)
						reverse_order = !reverse_order;
					else
						hidden_count = 0;
					save_data();
					scan_all();
					selected = 0;
					filter(tab);
				}
			} else if ((pressed & INPUT_GAMEPAD_A) && view == POWER) {
				if (menu_sel == 2) {
					view = HOME;
				} else if (confirm == menu_sel) {
					system_power(menu_sel == 1);
					confirm = -1;
				} else {
					confirm = menu_sel;
				}
			}
		} else if (view == DISC) {
			if (pressed & INPUT_GAMEPAD_B)
				view = under;
			else if (transfer_busy() && (pressed & INPUT_GAMEPAD_X))
				transfer_cancel();
			else if (pressed & INPUT_GAMEPAD_A)
				transfer_disc();
		} else if (view == NET) {
			if (pressed & INPUT_GAMEPAD_B)
				view = under;
			if (pressed & INPUT_GAMEPAD_A) {
				// só volta daqui se não conseguir abrir
				xsdk_launch("flash:\\dash.xex", NULL, 0);
				message = "Não abriu. Ao sair de um jogo, segure Y para ir ao painel.";
			}
		} else if (view == INFO) {
			if (pressed & INPUT_GAMEPAD_Y) {
				hidden_count = 0;
				save_data();
				scan_all();
				selected = 0;
				filter(tab);
			}
			if (pressed & INPUT_GAMEPAD_B)
				view = HOME;
		} else if (view == FILES) {
			const int move = down - up + step * ROWS;
			if (file_count && move) {
				file_sel += move;
				file_sel = file_sel < 0 ? 0 : file_sel >= file_count ? file_count - 1 : file_sel;
			}
			if (pressed & INPUT_GAMEPAD_A)
				browse_open();
			if (pressed & INPUT_GAMEPAD_X) {
				toggle_folder();
				selected = 0;
				filter(tab);
			}
			if (pressed & INPUT_GAMEPAD_B) {
				if (cwd[0])
					browse_up();
				else
					view = HOME;
			}
		} else {
			int new_tab = tab;
			bool refresh = false;
			if (pressed & INPUT_GAMEPAD_LEFT_SHOULDER)
				new_tab = (tab + TABS - 1) % TABS;
			if (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER)
				new_tab = (tab + 1) % TABS;
			if (view == LIBRARY) {
				row = 0;
				const int jump = selected + (down - up) * COLUMNS;
				if (jump >= 0 && jump < shown_count)
					selected = jump;
				if (pressed & INPUT_GAMEPAD_B && !shown_count)
					view = under = HOME;
			} else {
				// no PS4 e no PS5 os atalhos ficam em cima
				const bool above = themes[theme].style == STYLE_PS4 || themes[theme].style == STYLE_PS5;
				if (up)
					row = above;
				if (down)
					row = !above;
			}
			if (card >= shortcut_count())
				card = 0;
			if (row == 0 && selected + step >= 0 && selected + step < shown_count)
				selected += step;
			if (row == 1 && card + step >= 0 && card + step < shortcut_count())
				card += step;
			if ((pressed & INPUT_GAMEPAD_X) && row == 0 && shown_count) {
				toggle_favorite(items[shown[selected]].path);
				refresh = tab == 2;
			}
			// ocultar pede B duas vezes no mesmo item
			static int to_hide = -1;
			if (pressed & ~INPUT_GAMEPAD_B)
				to_hide = -1;
			if ((pressed & INPUT_GAMEPAD_B) && row == 0 && shown_count) {
				if (to_hide == shown[selected] && hidden_count < MAX_ITEMS) {
					snprintf(hidden[hidden_count++], 256, "%s", items[to_hide].path);
					save_data();
					scan_all();
					refresh = true;
					to_hide = -1;
				} else {
					to_hide = shown[selected];
				}
			}
			hide_armed = to_hide >= 0;
			if (pressed & INPUT_GAMEPAD_Y) {
				scan_all();
				covers_retry();
				refresh = true;
			}
			if (pressed & INPUT_GAMEPAD_A) {
				if (row == 0 && shown_count) {
					launch(items[shown[selected]].path);
				} else if (row == 1) {
					// SteamOS tem 3 cartões; os consoles, 5 atalhos
					static const int steam_views[CARDS] = { FILES, SETTINGS, LIBRARY };
					static const int console_views[SHORTCUTS] = { LIBRARY, FILES, NET, SETTINGS, POWER };
					const int target = themes[theme].style == STYLE_STEAM ? steam_views[card] : console_views[card];
					{
						under = target == LIBRARY ? LIBRARY : HOME;
						menu_sel = 0;
						confirm = -1;
						message = "";
						if (target == FILES)
							browse("");
						if (target == SETTINGS)
							autoboot = system_autoboot();
						view = target;
					}
				}
			}
			if (new_tab != tab || refresh) {
				tab = new_tab;
				selected = 0;
				filter(tab);
			}
		}

		const bool disc_new = disc_moved;
		disc_moved = false;
		if (transfer_changed() || disc_new) {
			scan_all();
			selected = 0;
			filter(tab);
		}

		const char *run = ftp_run_wanted();
		if (run) {
			char path[128];
			snprintf(path, sizeof path, "game:\\%s", run);
			xsdk_launch(path, NULL, 0);
			xsdk_log_write("dash: nao abriu %s", path);
		}

		if (view == HOME && last_view == HOME && selected != last_selected)
			row_slide = selected > last_selected ? 198 : -198;
		if (view == MENU && last_view != MENU && last_view != SETTINGS && last_view != POWER)
			menu_slide = 360;
		last_selected = selected;
		last_view = view;
		row_slide *= 0.72f;
		menu_slide *= 0.70f;

		uint32_t address;
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000)))
			break;
		xsdk_gpu_set_target(width, height);
		ui_begin();
		const bool panel = view == MENU || view == SETTINGS || view == POWER;
		const int back = panel ? under : view;
		if (back == FILES)
			draw_files();
		else if (back == DISC)
			draw_disc();
		else if (back == NET)
			draw_net();
		else if (back == INFO)
			draw_info();
		else if (back == LIBRARY)
			draw_library(tab, selected);
		else
			draw_home(tab, selected, row, card, row_slide);
		if (view == MENU)
			draw_panel("Nossa Dash", menu_items, menu_icons, MENU_ITEMS, menu_slide);
		else if (view == SETTINGS)
			draw_settings(menu_slide);
		else if (view == POWER)
			draw_panel("Energia", power_items, NULL, POWER_ITEMS, menu_slide);
		if (setup)
			draw_setup(setup_sel, setup_boot, setup_message);
		draw_ftp();
		if (show_stats)
			draw_stats();
		ui_end();
		// copia pra tela e já limpa com o fundo pro próximo quadro
		xsdk_gpu_resolve(address, width, height, BG);
		if (ftp_shot_wanted())
			ftp_shot_done(save_screen(address));
		xsdk_present_end();
	}
	xsdk_present_close();
	xsdk_gpu_close();
	return 0;
}
