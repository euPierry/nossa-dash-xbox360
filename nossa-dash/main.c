// Nossa Dash: dashboard própria para Xbox 360, em seis estilos. Start abre o menu.
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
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

#include "chat.h"
#include "community.h"
#include "covers.h"
#include "ftp.h"
#include "looks.h"
#include "package.h"
#include "ports.h"
#include "system.h"
#include "transfer.h"
#include "update.h"
#include "work.h"
#include "ui.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/net.h"
#include "xsdk/present.h"
#include "xsdk/texture.h"
#include "xsdk/thread.h"
#include "xsdk/xam.h"

#ifdef NOSSA_SWITCH
#define VERSION NOSSA_VERSAO
#else
#define VERSION "0.3"
#endif

enum { MAX_ITEMS = 256, MAX_RECENT = 12, MAX_FILES = 256, MAX_FOLDERS = 16, MAX_TOP = 10 };

typedef struct {
	char name[64];
	char path[256];
	bool game;
	// o que a dash achou, antes do que a pessoa mudou
	bool first_game;
	char first_name[64];
} Item;

static Item items[MAX_ITEMS];
static int count;
// a procura roda noutra thread e enche esta lista; a tela troca quando termina
static Item found[MAX_ITEMS];
static int found_count;
static bool scanning_games;
// itens da aba atual
static int shown[MAX_ITEMS];
static int shown_count;

// favoritos e recentes, guardados em game:\dados.txt
static char favs[MAX_ITEMS][256];
static int fav_count;
static char recents[MAX_RECENT][256];
static int recent_count;
// quantas vezes cada um foi aberto, para os mais abertos do estilo Catálogo
static struct {
	char path[256];
	int times;
} opens[MAX_ITEMS];
static int open_count;
static bool reverse_order;
static bool download_covers = true;
static bool ftp_allowed = true;
static bool show_stats;
static int screen_size = 100;
static bool chat_auto; // entra sozinho no chat ao abrir a Comunidade
// pastas de jogos escolhidas pelo usuário e itens ocultos
static char folders[MAX_FOLDERS][256];
static int folder_count;
static char hidden[MAX_ITEMS][256];
static int hidden_count;

#include "styles.inc"
#include "drives.inc"
#include "profiles.inc"

static int find(char list[][256], int n, const char *path)
{
	for (int i = 0; i < n; i++)
		if (same_path(list[i], path))
			return i;
	return -1;
}

static void save_data(void)
{
	FILE *f = fopen("game:\\dados.txt", "wb");
	if (!f)
		return;
	fprintf(f, "O %d\n", reverse_order);
	fprintf(f, "E %d\n", theme);
	fprintf(f, "I %X\n", (unsigned)owned);
	if (skin[0])
		fprintf(f, "S %s\n", skin);
	fprintf(f, "C %d\n", download_covers);
	fprintf(f, "N %d\n", ftp_allowed);
	fprintf(f, "D %d\n", show_stats);
	fprintf(f, "Z %d\n", screen_size);
	fprintf(f, "L %d\n", ask_profile);
	fprintf(f, "K %d\n", chat_auto);
	for (int i = 0; i < hidden_profile_count; i++)
		fprintf(f, "U %08X%08X\n", (unsigned)(hidden_profiles[i] >> 32), (unsigned)hidden_profiles[i]);
	for (int i = 0; i < fav_count; i++)
		fprintf(f, "F %s\n", favs[i]);
	for (int i = 0; i < recent_count; i++)
		fprintf(f, "R %s\n", recents[i]);
	for (int i = 0; i < open_count; i++)
		fprintf(f, "A %d %s\n", opens[i].times, opens[i].path);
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
	bool had_store = false, first_version = true;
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
		} else if (line[0] == 'L')
			ask_profile = line[2] == '1';
		else if (line[0] == 'U' && hidden_profile_count < MAX_PROFILES)
			hidden_profiles[hidden_profile_count++] = strtoull(line + 2, NULL, 16);
		else if (line[0] == 'D')
			show_stats = line[2] == '1';
		else if (line[0] == 'K') {
			chat_auto = line[2] == '1';
			first_version = false; // a 0.2 ainda não guardava esta linha
		} else if (line[0] == 'I') {
			owned = (uint32_t)strtoul(line + 2, NULL, 16);
			had_store = true;
		} else if (line[0] == 'S')
			snprintf(skin, sizeof skin, "%.31s", line + 2);
		else if (line[0] == 'N')
			ftp_allowed = line[2] != '0';
		else if (line[0] == 'E')
			theme = line[2] >= '0' && line[2] < '0' + THEMES ? line[2] - '0' : STYLE_STEAM;
		else if (line[0] == 'T' && line[2] >= '0' && line[2] <= '7')
			// número dos temas nas primeiras versões: SteamOS (3), Xbox, Switch, PS4, PS5, Tahoe
			theme = "11134220"[line[2] - '0'] - '0';
		else if (line[0] == 'F' && fav_count < MAX_ITEMS)
			snprintf(favs[fav_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'R' && recent_count < MAX_RECENT)
			snprintf(recents[recent_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'A' && open_count < MAX_ITEMS) {
			char *path;
			const long times = strtol(line + 2, &path, 10);
			if (times > 0 && *path == ' ' && path[1]) {
				opens[open_count].times = (int)times;
				snprintf(opens[open_count++].path, 256, "%.255s", path + 1);
			}
		} else if (line[0] == 'P' && folder_count < MAX_FOLDERS)
			snprintf(folders[folder_count++], 256, "%.255s", line + 2);
		else if (line[0] == 'H' && hidden_count < MAX_ITEMS)
			snprintf(hidden[hidden_count++], 256, "%.255s", line + 2);
	}
	fclose(f);
	open_styles(had_store, first_version);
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
	const char *dot = strrchr(path, '.');
	if (dot && !strcasecmp(dot, ".xex")) // programa solto ao lado do pacote
		return false;
	return strstr(path, "\\00007000\\") || strstr(path, "\\000D0000\\") || strstr(path, "\\00080000\\");
}

// Para tudo que mexe em arquivos antes de trocar de programa ou desligar (ver work.h).
static void go_quiet(void)
{
	transfer_cancel();
	if (!work_quiet(8000))
		xsdk_log_write("dash: saindo com uma tarefa ainda aberta");
}

// Abre outro programa; só volta se não conseguir.
static void open_program(const char *path)
{
	go_quiet();
	xsdk_launch(path, NULL, 0);
	work_resume();
	xsdk_log_write("dash: nao abriu %s", path);
}

// Abrir o arquivo do pacote direto derruba para a dash da Microsoft: monta como godpkg: e abre o default.xex de dentro.
static void launch_package(const char *path)
{
	char device[300];
	const int d = drive_of(path);
	if (d >= 0)
		snprintf(device, sizeof device, "%s%s", drives[d].device, path + strlen(drives[d].name));
	else
		snprintf(device, sizeof device, "%s", path);
	go_quiet();
	const uint32_t r = XamContentOpenFile(0xFE, "godpkg", device, 0x4000043, 0, 0, NULL);
	xsdk_log_write("dash: montar %s -> 0x%08X", device, (unsigned)r);
	if (r != 0) {
		work_resume();
		return;
	}
	open_program("godpkg:\\default.xex");
	XamContentClose("\\??\\godpkg", NULL);
}

static int times_opened(const char *path)
{
	for (int i = 0; i < open_count; i++)
		if (same_path(opens[i].path, path))
			return opens[i].times;
	return 0;
}

static void count_open(const char *path)
{
	// todo disco tem o mesmo caminho: contar juntaria jogos diferentes
	if (!strncmp(path, "dvd:", 4))
		return;
	// os mais abertos são só de jogos
	for (int i = 0; i < count; i++)
		if (!items[i].game && same_path(items[i].path, path))
			return;
	int at = 0;
	while (at < open_count && !same_path(opens[at].path, path))
		at++;
	if (at == open_count && open_count < MAX_ITEMS) {
		opens[open_count++].times = 0;
	} else if (at == open_count) {
		// lista cheia: sai o menos aberto
		at = 0;
		for (int i = 1; i < open_count; i++)
			at = opens[i].times < opens[at].times ? i : at;
		opens[at].times = 0;
	}
	snprintf(opens[at].path, sizeof opens[at].path, "%s", path);
	opens[at].times++;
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
	count_open(copy);
	save_data();
	if (is_package(copy)) {
		launch_package(copy);
		return;
	}
	open_program(copy);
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

// Plugins de sistema (o AnyLink) só enxergam "Hdd:" se o nome existir também do lado do sistema; sem
// isso ele não acha o firmware do dongle nem guarda as configurações. Se já existir, a chamada só recusa.
static void link_system_drives(void)
{
	static const char *const names[] = { "\\System??\\Hdd:", "\\System??\\Hdd1:" };
	static const char disk[] = "\\Device\\Harddisk0\\Partition1";
	const ANSI_STRING target = { sizeof disk - 1, sizeof disk, disk };
	for (int i = 0; i < 2; i++) {
		const uint16_t n = (uint16_t)strlen(names[i]);
		const ANSI_STRING link = { n, (uint16_t)(n + 1), names[i] };
		xsdk_log_write("dash: nome %s: 0x%08X", names[i], (unsigned)ObCreateSymbolicLink(&link, &target));
	}
}

static bool is_program(const char *name)
{
	static const char *const programs[] = { "XeXMenu", "MoonX360", "NexusPlay", "Aurora", "DashLaunch" };
	for (int i = 0; i < 5; i++)
		if (!strcasecmp(name, programs[i]))
			return true;
	return false;
}

// Nome mostrado na tela: o título do jogo, não o nome da pasta.
static void pretty_name(char *out, size_t size, const char *folder)
{
	static const char *const titles[][2] = {
		{ "Forza_Horizon_1", "Forza Horizon" }, { "Forza_Horizon_2", "Forza Horizon 2" },
		{ "SuperMarioSunshine", "Super Mario Sunshine" }, { "Tricky_Towers", "Tricky Towers" },
		{ "XeXMenu", "XeX Menu" }, { "MoonX360", "Moonlight" }, { "NexusPlay", "Nexus Play" },
	};
	for (size_t i = 0; i < sizeof titles / sizeof titles[0]; i++)
		if (!strcasecmp(folder, titles[i][0])) {
			snprintf(out, size, "%s", titles[i][1]);
			return;
		}
	snprintf(out, size, "%.63s", folder);
	for (char *c = out; *c; c++)
		if (*c == '_')
			*c = ' ';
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
		for (int k = 0; k < found_count; k++)
			skip |= !strcasecmp(found[k].path, path);
		for (int k = 0; k < hidden_count; k++)
			skip |= same_path(hidden[k], path);
		if (!skip && found_count < MAX_ITEMS) {
			if (!package_title(folder, found[found_count].first_name, sizeof found[found_count].first_name))
				pretty_name(found[found_count].first_name, sizeof found[found_count].first_name, name);
			// tudo das pastas de jogos é jogo (ports e indies não têm TitleID de editora), menos os programas conhecidos
			found[found_count].first_game = scanning_games && !is_program(name);
			snprintf(found[found_count].path, sizeof found[found_count].path, "%s", path);
			xsdk_log_write("dash: %s", path);
			found_count++;
		}
		return true;
	}
	return false;
}

static void scan(const char *base)
{
	DIR *dir = work_closing() ? NULL : opendir(base);
	if (!dir)
		return;
	struct dirent *e;
	while (!work_closing() && (e = readdir(dir)) != NULL) {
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
	for (int k = 0; k < found_count; k++)
		if (!strcasecmp(found[k].path, path))
			return;
	for (int k = 0; k < hidden_count; k++)
		if (same_path(hidden[k], path))
			return;
	if (found_count >= MAX_ITEMS)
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
	snprintf(found[found_count].first_name, sizeof found[found_count].first_name, "%s", name);
	snprintf(found[found_count].path, sizeof found[found_count].path, "%s", path);
	// homebrew empacotado (XeXMenu, C0DE9999) vai para Programas
	found[found_count].first_game = is_retail_game(path);
	xsdk_log_write("dash: GOD %s (%s)", path, name);
	found_count++;
}

// Pasta de jogo solto (XEX): não tem pacote GOD dentro.
static bool has_default_xex(const char *folder)
{
	char path[256];
	if (snprintf(path, sizeof path, "%s\\default.xex", folder) >= (int)sizeof path)
		return false;
	FILE *file = fopen(path, "rb");
	if (!file)
		return false;
	fclose(file);
	return true;
}

// Procura <TitleID>\00007000 (GOD), 000D0000 (Arcade) e 00080000 (demo) logo abaixo de base.
static void scan_god_root(const char *base, int depth)
{
	DIR *titles = work_closing() ? NULL : opendir(base);
	if (!titles)
		return;
	struct dirent *t;
	while (!work_closing() && (t = readdir(titles)) != NULL) {
		// só pastas: testar arquivo como se fosse pasta atrasava a abertura
		if (t->d_type != DT_DIR || t->d_name[0] == '.' || !strcasecmp(t->d_name, "FFFE07D1") ||
			!strcasecmp(t->d_name, "NossaDash"))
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
			while (!work_closing() && (e = readdir(packs)) != NULL) {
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
		if (!any && depth > 0 && !has_default_xex(sub))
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

#include "edits.inc"

// TitleID do jogo no leitor, 0 sem disco. Quem olha é uma thread à parte, porque o leitor demora a responder.
static volatile uint32_t disc_id;

static volatile bool scan_wanted, scan_ready, scan_busy;

#ifdef NOSSA_SWITCH
// No Switch quem sabe os jogos é o próprio sistema (switch/sistema_switch.c).
static void add_from_console(const char *path, const char *name, bool game)
{
	for (int k = 0; k < hidden_count; k++)
		if (same_path(hidden[k], path))
			return;
	if (found_count >= MAX_ITEMS)
		return;
	Item *it = &found[found_count++];
	snprintf(it->path, sizeof it->path, "%s", path);
	snprintf(it->first_name, sizeof it->first_name, "%s", name);
	it->first_game = game;
}

static void scan_all(void)
{
	if (!system_space("hdd:\\", &drive_free[0], &drive_total[0]))
		drive_free[0] = -1;
	found_count = 0;
	porte_jogos(add_from_console);
	xsdk_log_write("dash: %d itens", found_count);
}
#else
static void scan_all(void)
{
	// o disco só é consultado ao abrir a dash e ao atualizar com Y, sem thread em segundo plano
	disc_id = transfer_busy() ? disc_id : title_id("dvd:\\default.xex");
	static const char *const game_dirs[] = { "Games", "Jogos", "XBOX 360", "XBLA", "Xbox Original" };
	const uint32_t here = drives_here = probe_drives(1);
	for (int d = 0; d < DRIVES; d++) {
		char root[16];
		snprintf(root, sizeof root, "%s\\", drives[d].name);
		if (!(here >> d & 1) || !system_space(root, &drive_free[d], &drive_total[d]))
			drive_free[d] = -1;
	}
	found_count = 0;
	// primeiro as pastas de jogos, pra que o item já entre marcado como jogo
	scanning_games = true;
	for (int d = 0; d < DRIVES; d++)
		for (int g = 0; g < 5 && here >> d & 1; g++) {
			char base[128];
			snprintf(base, sizeof base, "%s\\%s", drives[d].name, game_dirs[g]);
			scan(base);
			scan_god_root(base, 1);
		}
	for (int i = 0; i < folder_count; i++) {
		// a pasta escolhida num pendrive vale em qualquer um deles
		const char *tail = strchr(folders[i], ':');
		for (int d = 0; d < DRIVES; d++) {
			char base[300];
			if (!tail || !(here >> d & 1) || (d != drive_of(folders[i]) && !(on_stick(folders[i]) && on_stick(drives[d].name))))
				continue;
			if (snprintf(base, sizeof base, "%s%s", drives[d].name, tail + 1) < 256) {
				scan(base);
				scan_god_root(base, 1);
			}
		}
	}
	for (int d = 0; d < DRIVES; d++) {
		char base[128];
		if (!(here >> d & 1))
			continue;
		snprintf(base, sizeof base, "%s\\", drives[d].name);
		scan_packages(base);
	}
	scanning_games = false;
	for (int d = 0; d < DRIVES; d++) {
		char base[128];
		if (!(here >> d & 1))
			continue;
		snprintf(base, sizeof base, "%s\\", drives[d].name);
		scan(base);
		snprintf(base, sizeof base, "%s\\Apps", drives[d].name);
		scan(base);
	}
	// o jogo que está no leitor vem na frente de todos
	if (disc_id && found_count < MAX_ITEMS) {
		memmove(&found[1], &found[0], (size_t)found_count * sizeof found[0]);
		snprintf(found[0].first_name, sizeof found[0].first_name, "Disco no leitor");
		snprintf(found[0].path, sizeof found[0].path, "dvd:\\default.xex");
		found[0].first_game = true;
		found_count++;
	}
	xsdk_log_write("dash: %d itens", found_count);
}
#endif

static void *scan_thread(void *unused)
{
	(void)unused;
	xsdk_thread_move(5);
	if (work_begin()) {
		scan_profiles();
		__sync_synchronize();
		profiles_ready = true;
		work_end();
	}
	// com a lista da última vez já na tela, as imagens vêm antes: as duas coisas juntas brigam pelo HD
	for (int waited = 0; count && waited < 80 && !work_closing() && (waited < 10 || covers_working()); waited++)
		nanosleep(&(struct timespec){ .tv_nsec = 50000000 }, NULL);
	for (uint32_t turns = 1;; turns++, nanosleep(&(struct timespec){ .tv_nsec = 50000000 }, NULL)) {
		WORK_SCOPE(ok);
		if (!ok)
			continue;
		// pendrive colocado ou tirado: olha a cada quatro segundos
		if (turns % 80 == 0 && !scan_wanted && !scan_ready && !transfer_busy() && probe_drives(1) != drives_here)
			scan_wanted = true;
		if (scan_wanted && !scan_ready) {
			scan_wanted = false;
			scan_busy = true;
			scan_all();
			__sync_synchronize();
			// interrompida no meio, a lista está incompleta: não serve
			if (work_closing())
				scan_wanted = true;
			else
				scan_ready = true;
			scan_busy = false;
		}
	}
	return NULL;
}

// A lista da última vez fica guardada: a dash abre com ela na hora e confere o HD depois.
static void load_list(void)
{
	FILE *f = fopen("game:\\biblioteca.txt", "rb");
	if (!f)
		return;
	char line[400];
	while (count < MAX_ITEMS && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *bar = strchr(line, '|');
		if (!bar || strlen(line) < 5 || strlen(bar + 1) > 255)
			continue;
		*bar = 0;
		items[count].first_game = line[0] == 'J';
		snprintf(items[count].first_name, sizeof items[count].first_name, "%.63s", line + 2);
		snprintf(items[count++].path, sizeof items[0].path, "%.255s", bar + 1);
	}
	fclose(f);
}

static void save_list(void)
{
	FILE *f = fopen("game:\\biblioteca.txt", "wb");
	if (!f)
		return;
	for (int i = 0; i < count; i++)
		if (strncmp(items[i].path, "dvd:", 4) && !strchr(items[i].first_name, '|'))
			fprintf(f, "%c %s|%s\n", items[i].first_game ? 'J' : 'P', items[i].first_name, items[i].path);
	fclose(f);
}

static bool ftp_on;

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


// Listas da tela inicial, com o que foi aberto por último na frente. No Tahoe e no PS5 as abas Jogos e Programas têm
// cada uma a sua; no Catálogo aparecem só os jogos; nos outros estilos não há abas e aparece tudo.
// ON_DISK e ON_STICK são abas a mais, da biblioteca do Catálogo em diante; RANKED, os mais abertos.
enum { PROGRAMS = 1, FAVORITES, RECENTS, ALL_GAMES, HOME_GAMES, HOME_PROGRAMS, ON_DISK, ON_STICK, RANKED };

// Os programas ficam só na lista deles.
static bool in_tab(int t, int i)
{
	const char *path = items[i].path;
	if ((t == PROGRAMS) == items[i].game)
		return false;
	return t == RECENTS ? find(recents, recent_count, path) >= 0 : t == FAVORITES ? find(favs, fav_count, path) >= 0
		: t == ON_DISK ? drive_of(path) == 0 : t == ON_STICK ? on_stick(path) : true;
}

// Os jogos mais abertos, do primeiro ao décimo. Quem está nos recentes foi aberto ao menos uma vez, mesmo antes de haver contagem;
// no empate, vem antes o aberto por último.
static int rank_items(int out[MAX_TOP])
{
	int n = 0, times[MAX_TOP], age[MAX_TOP];
	for (int i = 0; i < count; i++) {
		if (!items[i].game || !strncmp(items[i].path, "dvd:", 4))
			continue;
		const int r = find(recents, recent_count, items[i].path), a = r < 0 ? MAX_RECENT : r;
		int t = times_opened(items[i].path);
		t = !t && r >= 0 ? 1 : t;
		int at = n;
		while (at > 0 && (t > times[at - 1] || (t == times[at - 1] && a < age[at - 1])))
			at--;
		if (!t || at == MAX_TOP)
			continue;
		for (int k = n < MAX_TOP ? n++ : MAX_TOP - 1; k > at; k--) {
			out[k] = out[k - 1];
			times[k] = times[k - 1];
			age[k] = age[k - 1];
		}
		out[at] = i;
		times[at] = t;
		age[at] = a;
	}
	return n;
}

static void filter(int list)
{
	const bool home = list == HOME_GAMES || list == HOME_PROGRAMS, games = list != HOME_PROGRAMS;
	shown_count = 0;
	if (list == RANKED) {
		shown_count = rank_items(shown);
		return;
	}
	// os abertos por último na frente, do mais novo ao mais velho
	if (list == RECENTS || home)
		for (int r = 0; r < recent_count; r++)
			for (int i = 0; i < count; i++)
				if (same_path(items[i].path, recents[r]) && shown_count < MAX_ITEMS && items[i].game == games)
					shown[shown_count++] = i;
	if (list == RECENTS)
		return;
	for (int i = 0; i < count; i++)
		if (home ? items[i].game == games && find(recents, recent_count, items[i].path) < 0 : in_tab(list, i))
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
static int pick;         // escolhendo a imagem de um jogo: 1 capa, 2 fundo; 0 é o explorador comum
static char picked[256]; // a imagem escolhida

static bool is_picture(const char *name)
{
	const char *dot = strrchr(name, '.');
	return dot && (!strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") || !strcasecmp(dot, ".png"));
}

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
		const uint32_t here = probe_drives(1);
		for (int d = 0; d < DRIVES; d++)
			if (here >> d & 1) {
				files[file_count] = (Entry){ .folder = true };
				snprintf(files[file_count++].name, sizeof files[0].name, "%s", drives[d].name);
			}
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
		if (pick && !S_ISDIR(st.st_mode) && !is_picture(e->d_name))
			continue;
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
	const char *first = strchr(cwd, '\\');
	if (!first || !first[1]) {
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
	if (pick) {
		if (strlen(next) < sizeof picked)
			snprintf(picked, sizeof picked, "%.255s", next);
		return;
	}
	// o exploit não se abre por aqui
	if (dot && !strcasecmp(dot, ".xex") && !strstr(cwd, "BadUpdatePayload") && strlen(next) < 256)
		launch(next);
}

static void toggle_folder(void)
{
	if (pick || !cwd[0] || !file_count || !files[file_sel].folder)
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
	scan_wanted = true;
}

#include "controls.inc"
#include "screens.inc"
#include "settings.inc"
#include "people.inc"

// ---- entrada ----

static int view = HOME, under = HOME; // under: tela por baixo do menu
static int listed = -1;               // lista que está em shown
static bool setup, setup_covers = true, setup_boot = true;
static int setup_step;

static bool exists(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f)
		fclose(f);
	return f != NULL;
}

static void arrange_blocks(void);
static bool on_programs(void);
static int home_panel_list(void);

// a tela de agora, ou a de baixo dos menus e dos detalhes, é a biblioteca
static bool in_library(void)
{
	const int top = view >= MENU ? under : view;
	return (top == DETAILS ? detail_from : top) == LIBRARY;
}

static int wanted_list(void)
{
	return in_library() ? tab : STYLE == STYLE_BLOCKS ? (on_programs() ? HOME_PROGRAMS : HOME_GAMES) : PAGED ? home_panel_list() : HOME_GAMES;
}

// Refaz a lista da tela com a seleção no caminho pedido, ou no primeiro.
static void relist_at(const char *path)
{
	listed = wanted_list();
	arrange_blocks();
	filter(listed);
	arrange_catalog();
	selected = 0;
	for (int i = 0; path[0] && i < shown_count; i++)
		if (!strcmp(items[shown[i]].path, path))
			selected = i;
}

// Refaz a lista da tela. keep: continua no mesmo jogo, se ele ainda estiver nela.
static void relist(bool keep)
{
	char path[256] = "";
	if (keep && selected < shown_count)
		snprintf(path, sizeof path, "%s", items[shown[selected]].path);
	relist_at(path);
}

// A procura terminou: troca a lista sem tirar a seleção do lugar. Os números em shown valem só para a lista antiga.
static void swap_list(void)
{
	char path[256] = "";
	if (selected < shown_count && selected > 0)
		snprintf(path, sizeof path, "%s", items[shown[selected]].path);
#ifdef NOSSA_SWITCH
	if (!count && found_count) // na primeira vez a tela abriu vazia, com os atalhos marcados: passa para os jogos
		zone = Z_GAMES;
#endif
	memcpy(items, found, sizeof items);
	count = found_count;
	covers_retry(); // pode ser um pendrive que acabou de chegar, com as capas dele
	save_list();
	relist_at(path);
}


static bool same_items(void)
{
	for (int i = 0; i < count; i++)
		if (strcmp(items[i].path, found[i].path) || strcmp(items[i].name, found[i].name) || items[i].game != found[i].game)
			return false;
	return true;
}

static void open_settings(int which, bool rows_too)
{
	autoboot = system_autoboot();
	section = which;
	row_sel = 0;
	in_rows = rows_too;
	confirm = -1;
	message = "";
	view = SETTINGS;
}

static void open_who(void)
{
	who_sel = -1;
	view = WHO;
}

static void open_community(void);
static void open_shop(int from);
static void input_home(uint16_t pressed, int dx, int dy);


static void go(int target)
{
	pick = 0;
	switch (target) {
	case GO_HOME:
		zone = Z_GAMES;
		card = 0;
		home_page = AT_START;
		view = HOME;
		break;
	case GO_FAVORITES:
	case GO_LIBRARY:
	case GO_PROGRAMS:
		tab = target == GO_FAVORITES ? FAVORITES : target == GO_PROGRAMS ? PROGRAMS : tab == PROGRAMS ? ALL_GAMES : tab;
		on_lists = false;
		view = LIBRARY;
		break;
	case GO_DISC:
		view = DISC;
		break;
	case GO_FILES:
		browse("");
		view = FILES;
		break;
	case GO_NET:
		open_settings(SEC_NET, true);
		break;
	case GO_PADS:
		open_settings(SEC_PADS, true);
		break;
	case GO_WHO:
		open_who();
		break;
	case GO_COMMUNITY:
		open_community();
		break;
	case GO_SHOP:
		open_shop(HOME);
		break;
	case GO_SETTINGS:
		open_settings(SEC_LOOK, false);
		break;
	default:
		under = view == MENU ? under : view;
		view = POWER;
		menu_sel = 0;
		menu_slide = 1;
		confirm = -1;
		return;
	}
	if (view == HOME || view == LIBRARY)
		under = view;
}

static void open_options(void)
{
	under = view;
	view = OPTIONS;
	menu_sel = 0;
	menu_slide = 1;
	confirm = -1;
}

// look: um tema da comunidade feito sobre esse estilo, ou NULL. Quem chama guarda os ajustes, se for para ficar.
static void set_look(int style, const Look *look)
{
	wear(style, look);
	zone = Z_GAMES;
	card = 0;
	home_page = AT_START;
	on_lists = false;
	listed = -1; // a tela inicial de cada estilo tem a sua lista
}

static void set_theme(int to) { set_look(to, NULL); }

static void input_setup(uint16_t pressed, int dx)
{
	const bool ok = pressed & INPUT_GAMEPAD_A;
	if (setup_step == SETUP_STYLE && dx)
		set_theme((theme + dx + THEMES) % THEMES);
	if (setup_step == SETUP_COVERS && dx)
		setup_covers = !setup_covers;
	if (setup_step == SETUP_BOOT && dx)
		setup_boot = !setup_boot;
	if (setup_step == SETUP_SIZE && dx && screen_size + dx >= 80 && screen_size + dx <= 100)
		ui_set_scale(screen_size += dx);
	if ((pressed & INPUT_GAMEPAD_B) && setup_step > SETUP_WELCOME) {
		setup_step--;
	} else if (ok && setup_step < SETUP_DONE) {
		setup_step++;
	} else if (ok) {
		download_covers = setup_covers;
		covers_set_download(download_covers);
		covers_retry();
		if (setup_boot != system_autoboot())
			message = system_set_autoboot(setup_boot);
		if (!skin[0])
			owned |= BIT(theme); // o escolhido já fica instalado
		save_data();
		// só marca como feito aqui, no último passo
		FILE *mark = fopen("game:\\primeira-vez.txt", "wb");
		if (mark) {
			fputs("feito\n", mark);
			fclose(mark);
		}
		setup = false;
		go(GO_HOME);
	}
}

static char edit_path[256]; // o jogo que está sendo mudado

static void open_panel(int which)
{
	view = which;
	menu_sel = 0;
	menu_slide = 1;
}

#include "community.inc"
#include "notice.inc"
// as abas da Loja, que os estilos abaixo abrem direto
enum { TAB_ALL, TAB_PORTS, TAB_EMULATORS, TAB_APPS, TAB_THEMES, TAB_MINE, SHOP_TABS };
#include "blocks.inc"
#include "panels.inc"
#include "shelf.inc"
#include "themes.inc"
#include "shop.inc"

static void edit_choice(int item)
{
	const Item *it = &items[item];
	snprintf(edit_path, sizeof edit_path, "%s", it->path);
	switch (menu_sel) {
	case 0:
		key_open(it->name);
		keys_for = KEYS_NAME;
		keys_title = "Nome do jogo";
		open_panel(KEYS);
		break;
	case 1:
	case 2:
		pick = menu_sel;
		browse("");
		view = FILES;
		break;
	case 3: {
		const bool game = !it->game;
		set_edit(edit_path, NULL, game ? "J" : "P");
		toast(game ? "Agora está em Jogos" : "Agora está em Programas");
		relist_at(edit_path);
		break;
	}
	case 4:
		if (!cover_set(edit_path, ART_COVER, NULL) || !cover_set(edit_path, ART_BANNER, NULL)) {
			toast("Espere a outra imagem terminar");
			break;
		}
		set_edit(edit_path, "", "-");
		toast("Voltou ao original");
		relist_at(edit_path);
		break;
	}
}

static void input_keys(uint16_t pressed, int dx, int dy)
{
	key_x = (key_x + dx + KEY_COLUMNS) % KEY_COLUMNS;
	key_y = (key_y + dy + KEY_ROWS) % KEY_ROWS;
	if (pressed & INPUT_GAMEPAD_A)
		key_add(key_text(key_y, key_x));
	if (pressed & INPUT_GAMEPAD_X)
		key_erase();
	if (pressed & INPUT_GAMEPAD_Y)
		key_add(" ");
	if (pressed & (INPUT_GAMEPAD_LEFT_SHOULDER | INPUT_GAMEPAD_RIGHT_SHOULDER))
		key_upper = !key_upper;
	if (pressed & INPUT_GAMEPAD_B)
		view = under;
	if ((pressed & INPUT_GAMEPAD_START) && keys_for != KEYS_NAME) {
		view = under;
		keys_done();
	} else if (pressed & INPUT_GAMEPAD_START) {
		// sem espaços sobrando; vazio volta ao nome original
		size_t n = strlen(typed);
		while (n && typed[n - 1] == ' ')
			typed[--n] = 0;
		set_edit(edit_path, typed + strspn(typed, " "), NULL);
		relist_at(edit_path);
		view = under;
	}
}

static void who_done(void)
{
	char line[80];
	if (sign_failed)
		snprintf(line, sizeof line, "Não deu para trocar de perfil");
	else if (signed_xuid)
		snprintf(line, sizeof line, "Entrou como %s", signed_name);
	else
		snprintf(line, sizeof line, "Jogando sem perfil");
	toast(line);
	if (view == WHO)
		view = under;
}

static void input_who(uint16_t pressed, int dx)
{
	int list[MAX_PROFILES + 1];
	const int n = who_list(list);
	if (sign_step != SIGN_IDLE)
		return;
	if (who_sel >= 0 && who_sel + dx >= 0 && who_sel + dx < n)
		who_sel += dx;
	if (pressed & INPUT_GAMEPAD_B) {
		view = under;
	} else if ((pressed & INPUT_GAMEPAD_A) && who_sel >= 0) {
		if (!sign_start(list[who_sel] < 0 ? 0 : profiles[list[who_sel]].xuid))
			view = under; // a janela do Xbox cuida do resto
		else if (sign_step == SIGN_IDLE)
			who_done();
	}
}

// Uma vez por quadro com a tela de perfis aberta: aponta para quem já entrou assim que a lista chega.
static void who_frame(void)
{
	int list[MAX_PROFILES + 1];
	if (who_sel >= 0 || !profiles_ready)
		return;
	const int n = who_list(list);
	refresh_signed();
	who_sel = 0;
	for (int i = 0; i < n; i++)
		if (list[i] >= 0 && profiles[list[i]].xuid == signed_xuid)
			who_sel = i;
}

static void input_panel(uint16_t pressed, int dy)
{
	const int n = view == MENU ? MENU_ITEMS : view == OPTIONS ? OPTION_ITEMS : view == EDIT ? EDIT_ITEMS : view == PERSON ? PERSON_ITEMS : POWER_ITEMS;
	if (dy) {
		menu_sel = (menu_sel + dy + n) % n;
		confirm = -1;
	}
	if (pressed & (INPUT_GAMEPAD_B | INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) {
		view = under;
		confirm = -1;
		return;
	}
	if (!(pressed & INPUT_GAMEPAD_A))
		return;
	if (view == MENU) {
		static const uint8_t targets[MENU_ITEMS] = { GO_HOME, GO_LIBRARY, GO_PROGRAMS, GO_SHOP, GO_COMMUNITY, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
		go(targets[menu_sel]);
	} else if (view == PERSON) {
		view = under;
		person_choice(menu_sel);
	} else if (view == POWER) {
		if (menu_sel == 2) {
			view = under;
		} else if (confirm == menu_sel) {
			go_quiet();
			system_power(menu_sel == 1);
			confirm = -1;
		} else {
			confirm = menu_sel;
		}
	} else {
		const int from = view;
		view = under;
		if (selected >= shown_count)
			return;
		const int item = shown[selected];
		if (from == EDIT) {
			edit_choice(item);
		} else if (menu_sel == 0) {
			launch(items[item].path);
		} else if (menu_sel == 1) {
			toggle_favorite(items[item].path);
			relist(true);
		} else if (menu_sel == 2) {
			// todo disco tem o mesmo caminho: o nome de um ficaria em todos
			if (strncmp(items[item].path, "dvd:", 4))
				open_panel(EDIT);
			else
				toast("Copie o jogo para o HD para poder editar");
		} else if (menu_sel == 3 && hidden_count < MAX_ITEMS) {
			// sai da lista na hora; a procura confirma depois
			snprintf(hidden[hidden_count++], 256, "%s", items[item].path);
			memmove(&items[item], &items[item + 1], (size_t)(--count - item) * sizeof items[0]);
			save_data();
			save_list();
			relist(false);
		}
	}
}

// ---- loja ----

// from: HOME, ou SETTINGS, que abre já nos temas
static void open_shop(int from)
{
	view = under = SHOP;
	shop = shop_home = SHOP_LIST;
	shop_query[0] = 0;
	group_reset();
	shop_back = from;
	on_mine = false;
	still = 0;
	ports_frame(true);
	ports_look();
	looks_refresh();
	shop_fill();
	if (from == SETTINGS) {
		shop_tab = TAB_THEMES;
		if (shop_sel < THEME_AT)
			shop_pick(THEME_AT);
	}
}

static void show_shop_tab(int to)
{
	int row[SHOP_MAX];
	shop_tab = to;
	if (!shop_in_tab(shop_sel) && shop_shown(row))
		shop_pick(row[0]);
}

// De outra tela, direto na página de um item de shop_picks.
static void open_shop_at(int pick)
{
	const int from = view;
	open_shop(HOME);
	shop_back = from;
	if (pick >= 0 && pick < ports_count()) {
		shop_tab = TAB_ALL;
		shop_pick(pick);
		shop = SHOP_DETAILS;
		shop_pressed = 0;
	}
}

static void show_grid(void)
{
	shop = shop_home = SHOP_GRID;
	on_mine = false;
	group_reset();
}

static void shop_search(const char *text)
{
	snprintf(shop_query, sizeof shop_query, "%s", text);
	show_grid();
	// o que não está nesta aba pode estar em outra
	int found[SHOP_MAX];
	if (!grid_shown(found))
		shop_tab = TAB_ALL;
}

static void ask_remove(int i);

static void get_port(int i)
{
	char line[96];
	if (port_install(i) || !port_place(i))
		return;
	snprintf(line, sizeof line, port_place(i) == 1 ? "%s é o próximo da fila" : "%s entrou na fila, em %dº", port_at(i)->name, port_place(i));
	toast(line);
}

static void input_grid(uint16_t pressed, int dx, int dy)
{
	int all[SHOP_MAX], total;
	Group groups[GROUPS];
	const int n = grid_shown(all), at = place_of(all, n, shop_sel), columns = grid_columns(), m = shop_groups(groups, &total) + 2;
	const int turn = (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER ? 1 : 0) - (pressed & INPUT_GAMEPAD_LEFT_SHOULDER ? 1 : 0);
	if (pressed & INPUT_GAMEPAD_B) {
		if (shop_query[0]) {
			shop_query[0] = 0;
			group_reset();
		} else {
			shop = shop_home = SHOP_LIST;
		}
		return;
	}
	if (pressed & INPUT_GAMEPAD_START) {
		open_keyboard(KEYS_SHOP, "Buscar na Loja", 24);
		return;
	}
	if (turn) {
		shop_tab = (shop_tab + turn + SHOP_TABS) % SHOP_TABS;
		group_reset();
		if (looks_failed())
			looks_refresh();
		if (grid_shown(all))
			shop_pick(all[0]);
		return;
	}
	if (on_groups) {
		if (dy && group_at + dy >= 0 && group_at + dy < m) {
			group_at += dy;
			if (group_at)
				snprintf(group_name, sizeof group_name, "%s", group_at > 1 ? groups[group_at - 2].name : "");
			if (group_at && grid_shown(all))
				shop_pick(all[0]);
		} else if ((pressed & INPUT_GAMEPAD_A) && !group_at) {
			open_keyboard(KEYS_SHOP, "Buscar na Loja", 24);
		} else if ((dx > 0 || (pressed & INPUT_GAMEPAD_A)) && n) {
			on_groups = false;
		}
		return;
	}
	if (at < 0 || (dx < 0 && at % columns == 0)) {
		on_groups = on_groups || dx < 0;
		return;
	}
	if (dx && at % columns + dx < columns && at + dx < n)
		shop_pick(all[at + dx]);
	else if (dy < 0 && at >= columns)
		shop_pick(all[at - columns]);
	else if (dy > 0 && at / columns < (n - 1) / columns)
		shop_pick(all[at + columns < n ? at + columns : n - 1]); // a última linha pode ser mais curta
	if (pressed & (INPUT_GAMEPAD_A | INPUT_GAMEPAD_Y)) {
		shop = SHOP_DETAILS;
		shop_pressed = 0;
	} else if (pressed & INPUT_GAMEPAD_X) {
		const ThemeItem *t = theme_of(shop_sel);
		// um atrás do outro, sem sair da grade
		if (!t && port_state(shop_sel) == PORT_NEW && !port_busy(shop_sel) && !port_queued(shop_sel))
			get_port(shop_sel);
		else if (!t || t->have)
			ask_remove(shop_sel);
	}
}

static int open_anyway = -1; // o item que já avisou que abrir cancela os downloads

static void shop_do(int i)
{
	const ThemeItem *t = theme_of(i);
	if (t) {
		if (theme_loading(t))
			return;
		if (!t->have || t->newer)
			theme_get(t, false);
		else if (!theme_in_use(t))
			theme_use(t);
		return;
	}
	if (port_busy(i) || port_queued(i))
		return;
	const int state = port_state(i);
	if (state == PORT_NEW || state == PORT_BROKEN) {
		get_port(i);
	} else if (state == PORT_LACKS) {
		shop = SHOP_LACKS;
	} else if ((package_busy() || ports_waiting()) && !(open_anyway == i && toast_frames > 0)) {
		open_anyway = i;
		toast("Abrir agora cancela os downloads. Aperte A de novo para abrir");
	} else {
		char path[256];
		open_anyway = -1;
		port_program(i, path, sizeof path);
		launch(path);
		toast("Não consegui abrir. Tente baixar de novo");
	}
}

// O X: remover, cancelar o que está baixando, ou experimentar um tema que ainda não está aqui.
static void ask_remove(int i)
{
	const ThemeItem *t = theme_of(i);
	if (t) {
		if (theme_loading(t) || (t->have && theme_fixed(t)))
			return;
		if (!t->have) {
			start_trial(t);
			return;
		}
		shop_from = shop;
		shop = SHOP_REMOVE;
		return;
	}
	if (port_queued(i)) {
		port_unqueue(i);
		shop_pressed = 0;
	} else if (port_busy(i)) {
		package_cancel();
	} else if (port_state(i) != PORT_NEW && !port_by_hand(i)) {
		shop_from = shop;
		shop = SHOP_REMOVE;
	}
}

static void input_shop(uint16_t pressed, int dx, int dy)
{
	shop_settle();
	const int i = shop_sel;
	if (shop == SHOP_GRID && !shop_empty()) {
		input_grid(pressed, dx, dy);
	} else if (shop_empty() || shop == SHOP_LIST) {
		int row[SHOP_MAX], mine[SHOP_MAX];
		const int n = shop_shown(row), m = shop_mine(mine);
		if (pressed & INPUT_GAMEPAD_B) {
			view = under = shop_back;
			return;
		}
		if (shop_empty())
			return;
		if (pressed & INPUT_GAMEPAD_START) {
			open_keyboard(KEYS_SHOP, "Buscar na Loja", 24);
			return;
		}
		if (!on_mine && dy > 0) {
			show_grid();
			return;
		}
		const int turn = (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER ? 1 : 0) - (pressed & INPUT_GAMEPAD_LEFT_SHOULDER ? 1 : 0);
		if (turn) {
			shop_tab = (shop_tab + turn + SHOP_TABS) % SHOP_TABS;
			on_mine = false;
			if (looks_failed())
				looks_refresh();
			if (!shop_in_tab(shop_sel) && shop_shown(row))
				shop_pick(row[0]);
			return;
		}
		const int at = place_of(row, n, i), spot = place_of(mine, m, i);
		if (on_mine) {
			if (dy && spot + dy >= 0 && spot + dy < m)
				shop_pick(mine[spot + dy]);
			if (dx > 0 || !m) {
				on_mine = false;
				// da outra aba: mostra a fila em que ele está
				if (!shop_in_tab(shop_sel))
					shop_tab = 0;
			}
		} else if (dx < 0 && at <= 0) {
			if (m) {
				on_mine = true;
				shop_pick(spot >= 0 ? i : mine[0]);
			}
		} else if (dx && at + dx < n) {
			shop_pick(row[at + dx]);
		}
		if (pressed & INPUT_GAMEPAD_A)
			shop_do(shop_sel);
		else if (pressed & INPUT_GAMEPAD_Y) {
			shop = SHOP_DETAILS;
			shop_pressed = 0;
		} else if (pressed & INPUT_GAMEPAD_X)
			ask_remove(shop_sel);
	} else if (shop == SHOP_DETAILS) {
		int buttons[3];
		const int n = shop_buttons(i, buttons);
		if (dx && shop_pressed + dx >= 0 && shop_pressed + dx < n)
			shop_pressed += dx;
		if (pressed & INPUT_GAMEPAD_B)
			shop = shop_home;
		else if (pressed & INPUT_GAMEPAD_X)
			ask_remove(i);
		else if ((pressed & INPUT_GAMEPAD_A) && shop_pressed < n) {
			if (buttons[shop_pressed] == PB_MAIN)
				shop_do(i);
			else if (buttons[shop_pressed] == PB_UPDATE)
				get_port(i);
			else
				ask_remove(i);
		}
	} else if (shop == SHOP_LACKS) {
		if (pressed & INPUT_GAMEPAD_B)
			shop = shop_home;
		else if ((pressed & INPUT_GAMEPAD_A) && !port_asked) {
			ports_look();
			port_asked = 45;
		}
	} else if (pressed & INPUT_GAMEPAD_B) {
		shop = shop_from;
	} else if (pressed & INPUT_GAMEPAD_A) {
		shop = shop_from;
		shop_pressed = 0;
		if (theme_of(i))
			theme_drop(theme_of(i));
		else
			port_remove(i);
	}
}

// O que terminou em segundo plano, uma vez por quadro, com a loja aberta ou não.
static void shop_frame(void)
{
	char kept[16] = "", line[96];
	themes_frame();
	const bool on_port = shop_sel < THEME_AT;
	if (on_port && shop_sel < ports_count())
		snprintf(kept, sizeof kept, "%s", port_at(shop_sel)->id);
	if (ports_frame(view == SHOP || (view >= MENU && under == SHOP)) && on_port) {
		// a lista nova pode estar em outra ordem
		shop_sel = 0;
		for (int i = 0; i < ports_count(); i++)
			if (!strcmp(port_at(i)->id, kept))
				shop_sel = i;
		if (!ports_count() || strcmp(port_at(shop_sel)->id, kept))
			shop = shop_home;
	}
	const int state = package_state(), i = port_working();
	const char *name = i >= 0 ? port_at(i)->name : "";
	if (state == PACKAGE_READY || state == PACKAGE_REMOVED) {
		const bool gone = state == PACKAGE_REMOVED;
		if (!port_waits++) {
			ports_look();
			scan_wanted = true;
		}
		// espera olhar o HD antes de contar, para a tela não voltar a "Baixar" por um instante
		const int now = i < 0 ? -1 : port_state(i);
		if (i >= 0 && port_waits < 180 && (gone ? now != PORT_NEW : now != PORT_LACKS && (now != PORT_DONE || port_old(i))))
			return;
		port_waits = 0;
		snprintf(line, sizeof line, gone ? package_left_over() ? "%s removido. Os seus arquivos ficaram na pasta" : "%s removido" : "%s instalado", name);
		package_seen();
		// a tela do que falta já diz que instalou; com mais gente na fila, não atrapalha quem está escolhendo
		if (!gone && now == PORT_LACKS && view == SHOP && i == shop_sel && shop != SHOP_REMOVE && !ports_waiting()) {
			shop = SHOP_LACKS;
		} else {
			if (!gone && now == PORT_LACKS)
				snprintf(line, sizeof line, "%s instalado. Ainda falta copiar arquivos", name);
			toast(line);
		}
	} else if (state == PACKAGE_FAILED || state == PACKAGE_CANCELLED) {
		if (ports_retry())
			snprintf(line, sizeof line, "A internet falhou. %s volta para a fila", name);
		else
			snprintf(line, sizeof line, "%s", state == PACKAGE_FAILED ? package_error() : "Download cancelado");
		toast(line);
		package_seen();
		ports_look();
	}
	if (view == SHOP && shop == SHOP_LACKS && shop_sel < THEME_AT && port_state(shop_sel) == PORT_DONE) {
		shop = shop_home;
		port_asked = 0;
		toast("Achei os arquivos. É só jogar");
	} else if (port_asked > 0 && --port_asked == 0 && view == SHOP && shop == SHOP_LACKS) {
		snprintf(line, sizeof line, "Ainda não achei %s nessa pasta", port_at(shop_sel)->lacks);
		toast(line);
	}
}

static void act(const Row *r)
{
	// o que mexe no boot ou derruba a tela pede um segundo A
	const bool careful = r->action == DO_BOOT || r->action == DO_RESTART || r->action == DO_OFF || r->action == DO_MICROSOFT;
	if (careful && confirm != r->action) {
		confirm = r->action;
		return;
	}
	confirm = -1;
	message = "";
	switch (r->action) {
	case DO_THEME: {
		const Look *mine;
		const int look = r->arg - LOOK_ROW;
		if (look < 0)
			set_theme(r->arg);
		else if (look < looks_installed(&mine))
			set_look(mine[look].base, &mine[look]);
		save_data();
		break;
	}
	case DO_SHOP:
		open_shop(SETTINGS);
		break;
	case DO_STATS:
		show_stats = !show_stats;
		save_data();
		break;
	case DO_ORDER:
		reverse_order = !reverse_order;
		save_data();
		apply_edits(items, count);
		listed = -1;
		break;
	case DO_COVERS:
		download_covers = !download_covers;
		covers_set_download(download_covers);
		covers_retry();
		save_data();
		break;
	case DO_HIDDEN:
		hidden_count = 0;
		save_data();
		scan_wanted = true;
		break;
	case DO_ASK:
		ask_profile = !ask_profile;
		save_data();
		break;
	case DO_WHO:
		open_who();
		break;
	case DO_UPDATE:
		if (update_state() != UPDATE_FOUND)
			notice_check();
		else if (notice_busy())
			message = "Espere a cópia dos jogos acabar para atualizar.";
		else
			notice_install();
		break;
	case DO_PROFILE:
		toggle_profile(r->arg);
		save_data();
		break;
	case DO_FOLDERS:
		pick = 0;
		message = "";
		browse("");
		view = FILES;
		break;
	case DO_RESCAN:
		scan_wanted = true;
		covers_retry();
		break;
	case DO_BOOT:
		message = system_set_autoboot(!autoboot);
		autoboot = system_autoboot();
		break;
	case DO_MICROSOFT:
		// só volta daqui se não conseguir abrir
		open_program("flash:\\dash.xex");
		message = "Não abriu. Reinicie o console segurando RB.";
		break;
	case DO_RESTART:
		go_quiet();
		system_power(true);
		break;
	case DO_OFF:
		go_quiet();
		system_power(false);
		break;
	case DO_XEXMENU: {
		const char *found_path = NULL;
		for (int i = 0; i < count; i++)
			if (strstr(items[i].path, "XeXMenu") || !strcasecmp(items[i].name, "XeX Menu"))
				found_path = items[i].path;
		if (found_path)
			launch(found_path);
		message = found_path ? "O XeXMenu não abriu." : "O XeXMenu não está no HD.";
		break;
	}
	case DO_SETUP:
		setup = true;
		setup_step = SETUP_WELCOME;
		setup_covers = download_covers;
		setup_boot = autoboot;
		break;
	case DO_CHAT:
		chat_auto = !chat_auto;
		if (!chat_auto)
			chat_stop();
		save_data();
		break;
	case DO_FTP:
		ftp_allowed = !ftp_allowed;
		ftp_set_enabled(ftp_allowed);
		save_data();
		break;
	case DO_SCAN:
		if (link_status.scanning)
			link_stop_scan();
		else
			link_scan();
		break;
	case DO_DEVICE:
		if (link_status.devices[r->arg].connected)
			link_disconnect();
		else
			link_connect(link_status.devices[r->arg].mac);
		break;
	case DO_FILES:
		pick = 0;
		browse("");
		view = FILES;
		break;
	case DO_DISC:
		view = DISC;
		break;
	}
}

static void input_settings(uint16_t pressed, int dx, int dy)
{
	if (!in_rows) {
		const int next = section + dy;
		if (dy && next >= 0 && next < SECTIONS) {
			if (section == SEC_PADS)
				link_leave();
			section = next;
			row_sel = 0;
			message = "";
		}
		if ((pressed & INPUT_GAMEPAD_A) || dx > 0) {
			in_rows = true;
			row_sel = section == SEC_LOOK ? look_row() : 0;
		} else if (pressed & INPUT_GAMEPAD_B) {
			if (section == SEC_PADS)
				link_leave();
			view = under;
		}
		return;
	}
	const Row *r = &rows[row_sel];
	if (pressed & INPUT_GAMEPAD_B) {
		in_rows = false;
		confirm = -1;
		return;
	}
	if (r->kind == ROW_SLIDER && dx && !dy) {
		if (screen_size + dx >= 80 && screen_size + dx <= 100) {
			ui_set_scale(screen_size += dx);
			save_data();
		}
		return;
	}
	if (dx || dy) {
		const int next = move_rows(dx, dy);
		if (next == row_sel && dx < 0)
			in_rows = false;
		row_sel = next;
		confirm = -1;
		return;
	}
	if ((pressed & INPUT_GAMEPAD_Y) && r->action == DO_DEVICE)
		link_forget(link_status.devices[r->arg].mac);
	if (pressed & INPUT_GAMEPAD_A)
		act(r);
}

static void input_files(uint16_t pressed, int dx, int dy)
{
	const int move = dy + dx * 10;
	if (file_count && move) {
		file_sel += move;
		file_sel = file_sel < 0 ? 0 : file_sel >= file_count ? file_count - 1 : file_sel;
	}
	if (pressed & INPUT_GAMEPAD_A)
		browse_open();
	if (picked[0]) {
		toast(cover_set(edit_path, pick == 1 ? ART_COVER : ART_BANNER, picked) ? "Preparando a imagem..." : "Espere a outra imagem terminar");
		picked[0] = 0;
		pick = 0;
		view = under;
		return;
	}
	if (pressed & INPUT_GAMEPAD_X)
		toggle_folder();
	if (pressed & INPUT_GAMEPAD_B) {
		if (cwd[0]) {
			browse_up();
		} else {
			pick = 0;
			view = under;
		}
	}
}

static void refresh_all(void)
{
	scan_wanted = true;
	covers_retry();
}

// ---- estilo Catálogo ----

static char detail_path[256]; // o jogo que está aberto nos detalhes

static void open_details(void)
{
	snprintf(detail_path, sizeof detail_path, "%s", items[shown[selected]].path);
	detail_from = view;
	detail_sel = 0;
	view = under = DETAILS;
}

static void close_details(void)
{
	view = under = detail_from;
}

// A lista pode mudar por baixo dos detalhes (escondido, fora da aba, pendrive tirado): acha o jogo de novo ou volta.
static void check_details(void)
{
	if (view != DETAILS || (selected < shown_count && !strcmp(items[shown[selected]].path, detail_path)))
		return;
	relist_at(detail_path);
	if (selected >= shown_count || strcmp(items[shown[selected]].path, detail_path))
		close_details();
}

static void move_details(int dx, int dy)
{
	if (STYLE == STYLE_PANELS) {
		// o botão de jogar à esquerda e as opções à direita
		if (dx)
			detail_sel = dx < 0 ? DETAIL_PLAY : detail_sel ? detail_sel : DETAIL_STAR;
		else if (detail_sel + dy >= 0 && detail_sel + dy < DETAIL_ITEMS)
			detail_sel += dy;
	} else if (STYLE != STYLE_BLOCKS) {
		detail_sel = (detail_sel + dy + DETAIL_ITEMS) % DETAIL_ITEMS;
	} else if (detail_sel <= DETAIL_NAME) {
		// a coluna da esquerda; o último dela também começa a fileira de baixo
		const int to = detail_sel + dy;
		detail_sel = dx > 0 ? DETAIL_COVER : to >= 0 && to <= DETAIL_NAME ? to : detail_sel;
	} else {
		detail_sel = dy < 0 ? DETAIL_STAR : detail_sel + dx < DETAIL_ITEMS ? detail_sel + dx : detail_sel;
	}
}

static void input_details(uint16_t pressed, int dx, int dy)
{
	if (selected >= shown_count)
		return;
	const int item = shown[selected];
	move_details(dx, dy);
	if (pressed & INPUT_GAMEPAD_B) {
		close_details();
		return;
	}
	if ((pressed & INPUT_GAMEPAD_X) || ((pressed & INPUT_GAMEPAD_A) && detail_sel == DETAIL_STAR)) {
		toggle_favorite(items[item].path);
		relist(true);
	} else if (!(pressed & INPUT_GAMEPAD_A)) {
		return;
	} else if (detail_sel == DETAIL_PLAY) {
		launch(items[item].path);
	} else if (detail_sel == DETAIL_MORE) {
		open_panel(OPTIONS);
		confirm = -1;
	} else if (!strncmp(items[item].path, "dvd:", 4)) {
		toast("Copie o jogo para o HD para poder editar");
	} else {
		// as três primeiras opções de Editar são o nome, a capa e o fundo
		menu_sel = detail_sel - DETAIL_NAME;
		edit_choice(item);
	}
}

static void change_tab(int to)
{
	tab = to;
	relist(false);
}

// LB e RB passam pelas áreas da dash. As listas de jogos ficam dentro da biblioteca, no direcional.
static void turn_area(int by)
{
	int to = area_now();
	do
		to = (to + by + AREAS) % AREAS;
	while (!area_shown(to));
	zone = Z_GAMES;
	card = 0;
	on_lists = false;
	home_page = areas[to].page;
	view = under = areas[to].tab ? LIBRARY : HOME;
	if (areas[to].tab)
		tab = areas[to].tab;
	relist(false);
}

static int turn_of(uint16_t pressed)
{
	return (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER ? 1 : 0) - (pressed & INPUT_GAMEPAD_LEFT_SHOULDER ? 1 : 0);
}

// O foco está nas listas da biblioteca: o direcional anda entre elas, e na direção dos jogos volta para eles.
static void input_lists(uint16_t pressed, int dx, int dy)
{
	const bool aside = LISTS_ASIDE;
	const int by = aside ? dy : dx;
	int k = list_now();
	for (k += by; by && k >= 0 && k < LISTS; k += by)
		if (list_shown(k)) {
			change_tab(lists[k].tab);
			break;
		}
	if (shown_count && ((aside ? dx : dy) > 0 || (pressed & INPUT_GAMEPAD_A)))
		on_lists = false;
	if (pressed & INPUT_GAMEPAD_Y)
		refresh_all();
	if (pressed & INPUT_GAMEPAD_B)
		view = under = HOME;
}

static void input_library(uint16_t pressed, int dx, int dy)
{
	const bool programs = tab == PROGRAMS;
	const int columns = PAGED && programs ? MAX_ITEMS : grids[theme].columns, side = turn_of(pressed);
	if (side && STYLE != STYLE_BLOCKS) {
		turn_area(side);
		return;
	}
	on_lists = !programs && (on_lists || !shown_count);
	if (on_lists) {
		input_lists(pressed, dx, dy);
		return;
	}
	if (!programs && (LISTS_ASIDE ? dx < 0 && selected % columns == 0 : dy < 0 && (STYLE == STYLE_BLOCKS ? selected % 2 == 0 : selected < columns))) {
		on_lists = true;
		return;
	}
	if (STYLE == STYLE_BLOCKS) {
		// duas fileiras: de cima para baixo e depois para o lado
		const int to = selected + dx * 2 + dy;
		if (dy ? selected / 2 == to / 2 && to >= 0 && to < shown_count : dx < 0 ? to >= 0 : dx > 0 && selected / 2 < (shown_count - 1) / 2)
			selected = to < shown_count ? to : shown_count - 1;
		dx = dy = 0;
	}
	if (dx && selected + dx >= 0 && selected + dx < shown_count && selected / columns == (selected + dx) / columns)
		selected += dx;
	if (dy < 0 && selected >= columns)
		selected -= columns;
	if (dy > 0 && selected / columns < (shown_count - 1) / columns)
		selected = selected + columns < shown_count ? selected + columns : shown_count - 1;
	if (pressed & INPUT_GAMEPAD_B)
		view = under = HOME;
	// o Y abre os detalhes; com a lista vazia, procura de novo
	if ((pressed & INPUT_GAMEPAD_Y) && selected >= shown_count)
		refresh_all();
	if (selected >= shown_count || view != LIBRARY)
		return;
	if (pressed & INPUT_GAMEPAD_Y) {
		open_details();
		return;
	}
	if (pressed & INPUT_GAMEPAD_X) {
		toggle_favorite(items[shown[selected]].path);
		relist(true);
	}
	if (pressed & INPUT_GAMEPAD_A)
		launch(items[shown[selected]].path);
}

// ---- estilo Xbox 360 ----

// põe em selected o jogo que não está escolhido, como nos blocos; false se ele não está na lista
static bool select_item(int item)
{
	for (int i = 0; i < shown_count; i++)
		if (shown[i] == item) {
			selected = i;
			return true;
		}
	return false;
}

// step: pelo direcional, que entra pelo bloco do lado; LB e RB voltam ao que estava escolhido na aba
static void turn_page(int by, bool step)
{
	if (block_page + by < 0 || block_page + by >= PAGES)
		return;
	if (step)
		enter_page(block_page + by, by > 0);
	else
		block_page += by;
	fix_block(block_page);
	relist(false); // os programas têm uma lista só deles
}

static void open_door(int act, int arg)
{
	if (act == TO_LIBRARY) {
		tab = arg;
		on_lists = false;
		selected = 0;
		view = under = LIBRARY;
	} else if (act == TO_SHOP) {
		open_shop(HOME);
		show_shop_tab(arg);
	} else if (act == TO_COMMUNITY) {
		open_community();
		ctab = arg;
	} else if (act == TO_SECTION) {
		open_settings(arg, true);
		row_sel = arg == SEC_LOOK ? look_row() : 0;
	} else if (act == TO_RESCAN) {
		refresh_all();
	} else {
		go(arg);
	}
}

static void input_blocks(uint16_t pressed, int dx, int dy)
{
	fix_block(block_page);
	if (dx || dy) {
		const int to = near_block(dx, dx ? 0 : dy);
		if (to >= 0)
			block_sel[block_page] = to;
		else if (dx)
			turn_page(dx, true);
	}
	if (pressed & INPUT_GAMEPAD_LEFT_SHOULDER)
		turn_page(-1, false);
	if (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER)
		turn_page(1, false);
	if ((pressed & INPUT_GAMEPAD_B) && block_page != PAGE_HOME) {
		block_page = PAGE_HOME;
		relist(false);
	}
	const Block b = *block_now();
	if (b.item < 0) {
		if ((pressed & INPUT_GAMEPAD_A) && b.kind != B_EMPTY)
			open_door(b.act, b.arg);
	} else if (pressed & INPUT_GAMEPAD_A) {
		launch(items[b.item].path);
	} else if (pressed & INPUT_GAMEPAD_X) {
		toggle_favorite(items[b.item].path);
		relist(true);
	} else if ((pressed & INPUT_GAMEPAD_Y) && select_item(b.item)) {
		open_details();
	}
}

// ---- estilos Painéis e Estante ----

static void input_panels(uint16_t pressed, int dx, int dy)
{
	const int side = turn_of(pressed);
	if (side) {
		turn_area(side);
		return;
	}
	if (home_page) {
		int n;
		const Door *doors = page_doors(&n);
		int *sel = &door_sel[home_page];
		if (dx && *sel + dx >= 0 && *sel + dx < n)
			*sel += dx;
		if (pressed & INPUT_GAMEPAD_B)
			home_page = AT_START;
		else if (pressed & INPUT_GAMEPAD_A)
			open_door(doors[*sel].act, doors[*sel].arg);
		return;
	}
	if (dy) {
		do
			panel_list = (panel_list + dy + PANEL_LISTS) % PANEL_LISTS;
		while (!panel_list_shown(panel_list));
		relist(false);
	}
	if ((pressed & INPUT_GAMEPAD_B) && panel_list) {
		panel_list = 0;
		relist(false);
	}
	const bool wraps = STYLE == STYLE_SHELF && shelf_wraps();
	if (dx && (wraps || (selected + dx >= 0 && selected + dx < shown_count))) {
		selected = (selected + dx + shown_count) % shown_count;
		slide = dx;
	}
	if (selected >= shown_count) {
		if (pressed & INPUT_GAMEPAD_Y)
			refresh_all();
	} else if (pressed & INPUT_GAMEPAD_A) {
		launch(items[shown[selected]].path);
	} else if (pressed & INPUT_GAMEPAD_Y) {
		open_details();
	} else if (pressed & INPUT_GAMEPAD_X) {
		toggle_favorite(items[shown[selected]].path);
		relist(true);
		if (!shown_count) {
			fix_panel_list();
			relist(false);
		}
	}
}

// ---- os outros ----

// as fileiras da tela inicial de cada estilo, de cima para baixo
static const uint8_t *home_rows(int *n)
{
	static const uint8_t below[] = { Z_GAMES, Z_KEYS }, ps5[] = { Z_KEYS, Z_GAMES, Z_PLAY }, series[] = { Z_KEYS, Z_GAMES, Z_DOORS },
		catalog[] = { Z_KEYS, Z_PLAY, Z_GAMES, Z_TOP, Z_PILES };
	*n = STYLE == STYLE_CATALOG ? 5 : STYLE == STYLE_PS5 || STYLE == STYLE_XBOX ? 3 : 2;
	return STYLE == STYLE_CATALOG ? catalog : STYLE == STYLE_PS5 ? ps5 : STYLE == STYLE_XBOX ? series : below;
}

static void input_home(uint16_t pressed, int dx, int dy)
{
	if (STYLE == STYLE_BLOCKS) {
		input_blocks(pressed, dx, dy);
		return;
	}
	if (PAGED) {
		input_panels(pressed, dx, dy);
		return;
	}
	if (turn_of(pressed)) {
		turn_area(turn_of(pressed));
		return;
	}
	int n, total;
	const uint8_t *order = home_rows(&n), *k = keys(&total);
	if (pressed & INPUT_GAMEPAD_B)
		zone = Z_GAMES;
	fix_zone();
	int at = 0;
	// no PS5 a Loja e a Comunidade estão na mesma fileira dos jogos
	while (at < n - 1 && order[at] != (zone == Z_DOORS && STYLE == STYLE_PS5 ? Z_GAMES : zone))
		at++;
	for (int next = at + dy; dy && next >= 0 && next < n; next += dy)
		if (row_shown(order[next])) {
			zone = order[next];
			card = 0;
			break;
		}
	if (zone == Z_GAMES) {
		if (dx && selected + dx >= 0 && selected + dx < home_count()) {
			selected += dx;
			slide = dx;
			still = 0;
		} else if (dx < 0 && STYLE == STYLE_PS5) {
			zone = Z_DOORS;
			card = 1;
		}
	} else if (zone == Z_TOP) {
		top_sel += top_sel + dx >= 0 && top_sel + dx < top_count ? dx : 0;
	} else if (zone == Z_PILES) {
		pile_sel += pile_sel + dx >= 0 && pile_sel + dx < pile_count ? dx : 0;
	} else if (zone == Z_DOORS && STYLE == STYLE_PS5 && dx > 0 && card == 1) {
		zone = Z_GAMES;
		card = 0;
	} else {
		const int last = (zone == Z_KEYS ? total : zone == Z_DOORS || STYLE == STYLE_CATALOG ? 2 : 3) - 1;
		card += card + dx >= 0 && card + dx <= last ? dx : 0;
	}
	const bool ok = pressed & INPUT_GAMEPAD_A;
	if (ok && zone == Z_KEYS) {
		go(k[card]);
		return;
	}
	if (ok && zone == Z_DOORS) {
		go(card ? GO_COMMUNITY : GO_SHOP);
		return;
	}
	if (ok && zone == Z_PILES) {
		open_door(TO_LIBRARY, piles[pile_sel].tab);
		return;
	}
	const int item = ON_GAME ? home_item() : -1;
	if (item < 0) {
		if (ok && zone == Z_GAMES && STYLE == STYLE_PS5)
			go(GO_LIBRARY);
		else if (pressed & INPUT_GAMEPAD_Y)
			refresh_all();
		return;
	}
	if ((pressed & INPUT_GAMEPAD_Y) || (ok && zone == Z_PLAY && card == 1)) {
		if (select_item(item))
			open_details();
	} else if ((pressed & INPUT_GAMEPAD_X) || (ok && zone == Z_PLAY && card == 2)) {
		toggle_favorite(items[item].path);
		relist(true);
	} else if (ok) {
		launch(items[item].path);
	}
}

// Segurar uma direção repete, primeiro devagar.
static uint16_t repeat(uint16_t now, uint16_t pressed)
{
	enum { ARROWS = INPUT_GAMEPAD_DPAD_UP | INPUT_GAMEPAD_DPAD_DOWN | INPUT_GAMEPAD_DPAD_LEFT | INPUT_GAMEPAD_DPAD_RIGHT };
	static int held;
	static uint16_t last;
	const uint16_t arrows = now & ARROWS;
	held = arrows && arrows == last ? held + 1 : 0;
	last = arrows;
	return held > 24 && held % 6 == 0 ? pressed | arrows : pressed;
}

#ifdef NOSSA_SWITCH
// O botão HOME sem jogo aberto: fecha o que estiver na tela e volta ao primeiro item do início.
static void home_button(void)
{
	if (notice || setup || trying || sign_step != SIGN_IDLE)
		return;
	if (view == SETTINGS && section == SEC_PADS)
		link_leave();
	go(GO_HOME);
	block_page = PAGE_HOME;
	on_lists = false;
	relist_at("");
}
#endif

static void input(uint16_t pressed)
{
	const int dy = (pressed & INPUT_GAMEPAD_DPAD_DOWN ? 1 : 0) - (pressed & INPUT_GAMEPAD_DPAD_UP ? 1 : 0);
	const int dx = (pressed & INPUT_GAMEPAD_DPAD_RIGHT ? 1 : 0) - (pressed & INPUT_GAMEPAD_DPAD_LEFT ? 1 : 0);
	if (notice) {
		input_notice(pressed, dx);
		return;
	}
	if (setup) {
		input_setup(pressed, dx);
		return;
	}
	if (trying) {
		input_trial(pressed, dx, dy);
		return;
	}
	if (view == KEYS) {
		input_keys(pressed, dx, dy);
		return;
	}
	if (view == WHO) {
		input_who(pressed, dx);
		return;
	}
	if (view == COMMUNITY) {
		panel_closed();
		// BACK abre o menu, como nas outras telas; START fica para quem escreve
		if (!(pressed & INPUT_GAMEPAD_BACK)) {
			input_community(pressed, dx, dy);
			return;
		}
	}
	const bool panel = view >= MENU;
	// START sobre um jogo abre as opções dele, menos na tela inicial do SteamOS e dos que vieram depois, onde é o caminho do menu; BACK é sempre o menu
	if (!panel && (pressed & INPUT_GAMEPAD_START) && selected < shown_count &&
		((view == LIBRARY && !on_lists) || (view == HOME && ON_GAME && !STEAMY))) {
		open_options();
		return;
	}
	// na fila e na grade da Loja, START é a busca
	const bool search = view == SHOP && (shop == SHOP_LIST || shop == SHOP_GRID) && !shop_empty() && !(pressed & INPUT_GAMEPAD_BACK);
	if (!panel && !search && (pressed & (INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK))) {
		if (view == SETTINGS && section == SEC_PADS)
			link_leave();
		if (view == HOME || view == LIBRARY)
			under = view;
		else
			view = under;
		pick = 0;
		view = MENU;
		menu_sel = 0;
		menu_slide = 1;
		confirm = -1;
		return;
	}
	if (panel)
		input_panel(pressed, dy);
	else if (view == SETTINGS)
		input_settings(pressed, dx, dy);
	else if (view == FILES)
		input_files(pressed, dx, dy);
	else if (view == DETAILS)
		input_details(pressed, dx, dy);
	else if (view == SHOP)
		input_shop(pressed, dx, dy);
	else if (view == DISC) {
		if (pressed & INPUT_GAMEPAD_B)
			view = under;
		else if (transfer_busy() && (pressed & INPUT_GAMEPAD_X))
			transfer_cancel();
		else if (!transfer_busy() && (pressed & INPUT_GAMEPAD_A))
			transfer_disc();
	} else if (view == LIBRARY)
		input_library(pressed, dx, dy);
	else
		input_home(pressed, dx, dy);
}

static void draw(void)
{
	const int back = view >= MENU ? under : view;
	covers_frame();
	if (setup) {
		draw_setup(setup_step, setup_covers, setup_boot);
		return;
	}
	if (back == WHO)
		draw_who();
	else if (back == COMMUNITY)
		draw_community();
	else if (back == FILES)
		draw_files();
	else if (back == DISC)
		draw_disc();
	else if (back == SHOP)
		draw_shop();
	else if (back == SETTINGS)
		draw_settings();
	else if (back == DETAILS)
		draw_details(detail_from == LIBRARY);
	else if (back == LIBRARY)
		draw_library();
	else
		draw_home();
	if (view == MENU) {
		draw_panel("Nossa Dash", menu_items, menu_icons, MENU_ITEMS);
	} else if (view == POWER) {
		draw_panel("Energia", power_items, power_icons, POWER_ITEMS);
	} else if (view == OPTIONS && selected < shown_count) {
		const Item *it = &items[shown[selected]];
		const char *const names[] = { it->game ? "Jogar" : "Abrir",
			find(favs, fav_count, it->path) >= 0 ? "Tirar dos favoritos" : "Favoritar", "Editar", "Esconder", "Cancelar" };
		draw_panel(it->name, names, option_icons, OPTION_ITEMS);
	} else if (view == EDIT && selected < shown_count) {
		const Item *it = &items[shown[selected]];
		const char *const names[] = { "Mudar o nome", "Trocar a capa", "Trocar o fundo", it->game ? "Passar para Programas" : "Passar para Jogos",
			"Voltar ao original", "Cancelar" };
		const UiIcon icons[] = { ICON_KEYBOARD, ICON_PHOTO, ICON_DESKTOP, it->game ? ICON_APPS : ICON_PAD, ICON_REFRESH, ICON_CLOSE };
		draw_panel(it->name, names, icons, EDIT_ITEMS);
	} else if (view == KEYS) {
		draw_keys();
	} else if (view == PERSON) {
		const char *names[PERSON_ITEMS];
		person_names(names);
		static const UiIcon icons[PERSON_ITEMS] = { ICON_KEYBOARD, ICON_STAR, ICON_PAD, ICON_HIDE, ICON_CLOSE };
		draw_panel(person, names, icons, PERSON_ITEMS);
	}
	draw_notice();
	if (trying)
		draw_trial_bar();
	draw_toast();
	draw_ftp();
	if (show_stats)
		draw_stats();
}

// Plugins de sistema a carregar junto com a dash, um caminho por linha (\Device\Harddisk0\Partition1\...).
// Existe enquanto a dash abre com plugins. Se o console travar nessa hora, ela sobra e a próxima abertura vai sem eles.
#define PLUGINS_MARK "game:\\plugins-abrindo.txt"

static void load_plugins(void)
{
	if (exists(PLUGINS_MARK)) {
		xsdk_log_write("dash: a ultima abertura parou com os plugins, desta vez vai sem eles");
		remove(PLUGINS_MARK);
		return;
	}
	FILE *f = fopen("game:\\plugins.txt", "rb");
	if (!f)
		return;
	FILE *mark = fopen(PLUGINS_MARK, "wb");
	if (mark) {
		fputs("abrindo\n", mark);
		fclose(mark);
	}
	char line[260];
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '\\')
			xsdk_log_write("dash: plugin %s 0x%08X", line, (unsigned)system_load_plugin(line));
	}
	fclose(f);
}

// Depois da troca a dash abre de novo já na versão nova, que acha este aviso e conta o que houve.
#define UPDATED_MARK "game:\\atualizada.txt"

static void open_updated(void)
{
	static bool tried;
	if (tried)
		return;
	tried = true;
	FILE *f = fopen(UPDATED_MARK, "wb");
	if (f) {
		fputs(update_version(), f);
		fclose(f);
	}
	// só volta daqui se não conseguir abrir
	open_program(update_program());
	notice = NOTICE_OFF;
	toast("Atualizada. Desligue e ligue o Xbox para usar");
}

static void tell_updated(void)
{
	if (!exists(UPDATED_MARK))
		return;
	remove(UPDATED_MARK);
	toast("Nossa Dash " VERSION " instalada");
}

int main(void)
{
	xsdk_log_write("dash: v" VERSION);
	system_log_memory("antes dos plugins");
	load_plugins();
	system_log_memory("depois dos plugins");
	NTSTATUS status = xsdk_gpu_open();
	uint32_t width = 0, height = 0;
	if (NT_SUCCESS(status))
		status = xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &width, &height);
	if (!NT_SUCCESS(status) || !ui_init()) {
		xsdk_log_write("dash: video falhou: 0x%08X", (unsigned)status);
		return 1;
	}
	link_system_drives();
	drives_here = probe_drives(1); // dá nome às unidades antes de a lista guardada procurar as capas
	looks_open(style_keys, THEMES);
	load_data();
	{
		// um tema da comunidade que sumiu do HD deixa só o estilo de base dele
		const Look *look = looks_find(skin);
		wear(look ? look->base : theme, look);
		if (!look)
			owned |= BIT(theme);
	}
	load_edits();
	load_list();
	apply_edits(items, count);
	ui_set_scale(screen_size);
	setup = !exists("game:\\primeira-vez.txt");
	const bool turned_on = just_turned_on();
	if (turned_on && ask_profile && !setup)
		open_who();
	covers_start(download_covers);
	scan_wanted = true;
	pthread_t thread;
	if (pthread_create(&thread, NULL, scan_thread, NULL) == 0)
		pthread_detach(thread);
	update_repair();
	tell_updated();
	notice_start(turned_on);
	ftp_set_enabled(ftp_allowed);
	ftp_on = ftp_start();
	xsdk_log_write("dash: %d itens da lista guardada", count);
	// Começa com tudo apertado: o A que abriu a dash não conta.
	uint16_t before = 0xFFFF;
	uint32_t frames = 0;
	for (;;) {
		INPUT_STATE state = { 0 };
		if (XamInputGetState(0, 0, &state) != ERROR_SUCCESS)
			state = (INPUT_STATE){ 0 };
		uint16_t now = state.gamepad.buttons;
		if (state.gamepad.thumb_lx < -16000)
			now |= INPUT_GAMEPAD_DPAD_LEFT;
		if (state.gamepad.thumb_lx > 16000)
			now |= INPUT_GAMEPAD_DPAD_RIGHT;
		if (state.gamepad.thumb_ly > 16000)
			now |= INPUT_GAMEPAD_DPAD_UP;
		if (state.gamepad.thumb_ly < -16000)
			now |= INPUT_GAMEPAD_DPAD_DOWN;
		const uint16_t pressed = repeat(now, (uint16_t)(now & ~before)) | ftp_key_wanted();
		before = now;

		if (scan_ready) {
			apply_edits(found, found_count);
			const bool same = found_count == count && same_items();
			if (!same) {
				swap_list();
				scene_now = scene_before = -1;
			}
			__sync_synchronize();
			scan_ready = false;
		}
		if (sign_frame())
			who_done();
		if (view == WHO)
			who_frame();
		community_frame();
		shop_frame();
		const int swapped = cover_set_result();
		if (swapped)
			toast(swapped > 0 ? "Imagem trocada" : "Essa imagem não serve: use JPG ou PNG de até 12 megapixels");
		if (transfer_changed())
			scan_wanted = true;
		notice_frame(pressed);
#ifdef NOSSA_SWITCH
		const char *advice = porte_aviso();
		if (advice)
			toast(advice);
		if (porte_inicio())
			home_button();
#endif
		if (update_state() == UPDATE_READY && !notice_busy())
			open_updated();
		if (wanted_list() != listed)
			relist(true);
		if (pressed)
			input(pressed);
		if (wanted_list() != listed)
			relist(false);
		check_details();

		const char *run = ftp_run_wanted();
		if (run) {
			char path[128];
			snprintf(path, sizeof path, "game:\\%s", run);
			open_program(path);
		}
		slide *= 0.74f;
		menu_slide *= 0.70f;
		if (slide < 0.004f && slide > -0.004f)
			slide = 0;

		uint32_t address;
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000)))
			break;
		xsdk_gpu_set_target(width, height);
		ui_begin();
		draw();
		ui_end();
		// copia pra tela e já limpa com o fundo pro próximo quadro
		xsdk_gpu_resolve(address, width, height, BG);
		if (ftp_shot_wanted())
			ftp_shot_done(save_screen(address));
		xsdk_present_end();
		if (++frames == 1)
			xsdk_log_write("dash: primeira tela");
		if (frames == 180) // uns três segundos sem travar
			remove(PLUGINS_MARK);
	}
	xsdk_present_close();
	xsdk_gpu_close();
	return 0;
}
