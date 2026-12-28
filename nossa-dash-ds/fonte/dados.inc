// Jogos, favoritos, recentes, perfis e ajustes, guardados em NossaDash no cartão. Incluído por dash.c.

enum { MAX_ITEMS = 800, MAX_RECENT = 12, MAX_FOLDERS = 12, MAX_TOP = 10, MAX_PROFILES = 6, MAX_PATH = 160 };

typedef struct {
	char name[64], maker[40];
	char path[MAX_PATH]; // a partir da raiz do cartão, com / no começo
	char key[12];        // o código do jogo, ou um número tirado do caminho
	bool game, card;     // card: veio de um cartucho (tem código); os outros são programas feitos em casa
	// o que a dash achou, antes do que a pessoa mudou
	bool first_game;
	char first_name[64];
	uint8_t icon[544]; // 32x32 com 16 cores e a paleta, como está na ROM
	bool has_icon;
} Item;

static Item *items; // cresce aos poucos, para a memória ir para as capas
static int count, item_room;
static int shown[MAX_ITEMS], shown_count; // os da lista de agora

typedef struct {
	uint32_t hash;
	int times;
} Opened;

// O que é de cada perfil. Os jogos entram pelo número do caminho, para caber na memória do DS.
static uint32_t favs[MAX_ITEMS], recents[MAX_RECENT];
static int fav_count, recent_count;
static Opened opens[MAX_ITEMS];
static int open_count;

// O que vale para todos os perfis.
static uint32_t hidden[MAX_ITEMS];
static int hidden_count;
static char folders[MAX_FOLDERS][MAX_PATH];
static int folder_count;
static bool reverse_order, show_stats, ask_profile, use_covers = true, touch_on = true;

typedef struct {
	char name[24];
	uint8_t colour;
} Profile;
static Profile profiles[MAX_PROFILES];
static int profile_count, profile_now;

static uint32_t hash_of(const char *s)
{
	// maiúsculas e minúsculas são o mesmo arquivo no cartão
	uint32_t h = 2166136261u;
	for (; *s; s++)
		h = (h ^ (uint8_t)tolower((uint8_t)*s)) * 16777619u;
	return h;
}

static int find(const uint32_t *list, int n, uint32_t h)
{
	for (int i = 0; i < n; i++)
		if (list[i] == h)
			return i;
	return -1;
}

static uint32_t item_hash(int n) { return hash_of(items[n].path); }
static bool is_fav(int n) { return find(favs, fav_count, item_hash(n)) >= 0; }

static const char *full_path(const char *path)
{
	static char full[300];
	snprintf(full, sizeof full, "%s%s", sys_root, path);
	return full;
}

static FILE *open_data(const char *name, const char *how)
{
	char path[64];
	snprintf(path, sizeof path, "/NossaDash/%s", name);
	return fopen(full_path(path), how);
}

static bool data_exists(const char *name)
{
	FILE *f = open_data(name, "rb");
	if (f)
		fclose(f);
	return f != NULL;
}

// Grava ao lado e troca no fim: tirar o cartão no meio não perde o arquivo antigo.
static FILE *save_begin(void) { return open_data("novo.tmp", "wb"); }

static bool save_end(FILE *f, const char *name)
{
	char from[300], to[64];
	const bool ok = !ferror(f);
	snprintf(from, sizeof from, "%s", full_path("/NossaDash/novo.tmp"));
	if (fclose(f) || !ok)
		return false;
	snprintf(to, sizeof to, "/NossaDash/%s", name);
	remove(full_path(to));
	return !rename(from, full_path(to));
}

static const char *profile_file(int p)
{
	static char name[24];
	snprintf(name, sizeof name, "perfil%d.txt", p + 1);
	return name;
}

static void save_profile(void)
{
	FILE *f = save_begin();
	if (!f)
		return;
	fprintf(f, "E %d\n", theme);
	if (skin[0])
		fprintf(f, "S %s\n", skin);
	for (int i = 0; i < fav_count; i++)
		fprintf(f, "F %08X\n", (unsigned)favs[i]);
	for (int i = 0; i < recent_count; i++)
		fprintf(f, "R %08X\n", (unsigned)recents[i]);
	for (int i = 0; i < open_count; i++)
		fprintf(f, "A %08X %d\n", (unsigned)opens[i].hash, opens[i].times);
	save_end(f, profile_file(profile_now));
}

static void save_settings(void)
{
	FILE *f = save_begin();
	if (!f)
		return;
	fprintf(f, "O %d\nD %d\nL %d\nC %d\nT %d\nU %d\nB %d\n", reverse_order, show_stats, ask_profile, use_covers, touch_on, profile_now, sys_light(-1));
	for (int i = 0; i < profile_count; i++)
		fprintf(f, "N %d %s\n", profiles[i].colour, profiles[i].name);
	for (int i = 0; i < folder_count; i++)
		fprintf(f, "P %s\n", folders[i]);
	for (int i = 0; i < hidden_count; i++)
		fprintf(f, "H %08X\n", (unsigned)hidden[i]);
	save_end(f, "dados.txt");
}

static void load_profile(int p)
{
	fav_count = recent_count = open_count = 0;
	profile_now = p;
	int style = STYLE_STEAM;
	char look[32] = "";
	FILE *f = open_data(profile_file(p), "rb");
	char line[80];
	while (f && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strlen(line) < 3)
			continue;
		const uint32_t h = (uint32_t)strtoul(line + 2, NULL, 16);
		if (line[0] == 'E')
			style = atoi(line + 2);
		else if (line[0] == 'S')
			snprintf(look, sizeof look, "%.31s", line + 2);
		else if (line[0] == 'F' && fav_count < MAX_ITEMS)
			favs[fav_count++] = h;
		else if (line[0] == 'R' && recent_count < MAX_RECENT)
			recents[recent_count++] = h;
		else if (line[0] == 'A' && open_count < MAX_ITEMS && strlen(line) > 11)
			opens[open_count++] = (Opened){ h, atoi(line + 11) };
	}
	if (f)
		fclose(f);
	const Look *l = look[0] ? look_find(look) : NULL;
	wear(l ? l->base : style >= 0 && style < THEMES ? style : STYLE_STEAM, l);
}

static void load_settings(void)
{
	FILE *f = open_data("dados.txt", "rb");
	char line[MAX_PATH + 8];
	int now = 0, light = -1;
	while (f && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strlen(line) < 3)
			continue;
		const int v = atoi(line + 2);
		switch (line[0]) {
		case 'O': reverse_order = v; break;
		case 'D': show_stats = v; break;
		case 'L': ask_profile = v; break;
		case 'C': use_covers = v; break;
		case 'T': touch_on = v; break;
		case 'U': now = v; break;
		case 'B': light = v; break;
		case 'N':
			if (profile_count < MAX_PROFILES && strlen(line) > 4) {
				profiles[profile_count].colour = (uint8_t)(v & 7);
				snprintf(profiles[profile_count++].name, sizeof profiles[0].name, "%.23s", line + 4);
			}
			break;
		case 'P':
			if (folder_count < MAX_FOLDERS)
				snprintf(folders[folder_count++], MAX_PATH, "%.*s", MAX_PATH - 1, line + 2);
			break;
		case 'H':
			if (hidden_count < MAX_ITEMS)
				hidden[hidden_count++] = (uint32_t)strtoul(line + 2, NULL, 16);
			break;
		}
	}
	if (f)
		fclose(f);
	if (!profile_count) {
		// o primeiro perfil é o dono do console
		const char *user = sys_user();
		snprintf(profiles[0].name, sizeof profiles[0].name, "%s", user[0] ? user : "Jogador");
		profile_count = 1;
	}
	if (light >= 0)
		sys_light(light);
	load_profile(now >= 0 && now < profile_count ? now : 0);
}

static void toggle_favorite(int n)
{
	const uint32_t h = item_hash(n);
	const int i = find(favs, fav_count, h);
	if (i >= 0)
		memmove(&favs[i], &favs[i + 1], (size_t)(--fav_count - i) * sizeof favs[0]);
	else if (fav_count < MAX_ITEMS)
		favs[fav_count++] = h;
	save_profile();
}

static int times_opened(uint32_t h)
{
	for (int i = 0; i < open_count; i++)
		if (opens[i].hash == h)
			return opens[i].times;
	return 0;
}

static void count_open(int n)
{
	const uint32_t h = item_hash(n);
	int i = find(recents, recent_count, h);
	if (i < 0)
		i = recent_count < MAX_RECENT ? recent_count++ : MAX_RECENT - 1;
	memmove(&recents[1], &recents[0], (size_t)i * sizeof recents[0]);
	recents[0] = h;
	for (i = 0; i < open_count && opens[i].hash != h; i++)
		;
	if (i < open_count)
		opens[i].times++;
	else if (open_count < MAX_ITEMS)
		opens[open_count++] = (Opened){ h, 1 };
	save_profile();
}

// ---- o que a pessoa trocou: nome e categoria. Uma linha por jogo em editados.txt: número, J ou P ou -, nome ----

static void apply_edits(void)
{
	for (int i = 0; i < count; i++) {
		items[i].game = items[i].first_game;
		snprintf(items[i].name, sizeof items[i].name, "%s", items[i].first_name);
	}
	FILE *f = open_data("editados.txt", "rb");
	char line[100];
	while (f && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strlen(line) < 10)
			continue;
		const uint32_t h = (uint32_t)strtoul(line, NULL, 16);
		for (int i = 0; i < count; i++)
			if (item_hash(i) == h) {
				if (line[9] != '-')
					items[i].game = line[9] == 'J';
				if (strlen(line) > 11)
					snprintf(items[i].name, sizeof items[i].name, "%.63s", line + 11);
			}
	}
	if (f)
		fclose(f);
}

// name ou kind NULL: fica como estava; "" volta ao original
static void set_edit(uint32_t h, const char *name, const char *kind)
{
	char line[100], old_name[64] = "", old_kind[2] = "-";
	FILE *f = open_data("editados.txt", "rb"), *to = save_begin();
	if (!to) {
		if (f)
			fclose(f);
		return;
	}
	while (f && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (strlen(line) < 10)
			continue;
		if ((uint32_t)strtoul(line, NULL, 16) != h) {
			fprintf(to, "%s\n", line);
			continue;
		}
		old_kind[0] = line[9];
		if (strlen(line) > 11)
			snprintf(old_name, sizeof old_name, "%.63s", line + 11);
	}
	if (f)
		fclose(f);
	name = name ? name : old_name;
	kind = kind ? kind : old_kind;
	if (name[0] || kind[0] != '-')
		fprintf(to, "%08X %c %s\n", (unsigned)h, kind[0], name);
	save_end(to, "editados.txt");
}

// ---- procurar jogos ----

static int by_name(const void *a, const void *b)
{
	const Item *x = a, *y = b;
	const int d = strcasecmp(x->name, y->name);
	return reverse_order ? -d : d;
}

// O título da ROM, em UTF-16. A última linha é quem fez; nos jogos o resto é o nome, nos programas o nome é só a primeira.
static void read_title(Item *it, const uint8_t *t)
{
	char all[256];
	int n = 0, first = -1, last = -1;
	for (int i = 0; i < 128 && n < 250; i++) {
		const unsigned c = t[i * 2] | (unsigned)t[i * 2 + 1] << 8;
		if (!c)
			break;
		if (c == '\n') {
			last = n;
			first = first < 0 ? n : first;
			all[n++] = ' ';
		} else if (c < 0x80) {
			all[n++] = c < 32 ? ' ' : (char)c;
		} else if (c < 0x800) {
			all[n++] = (char)(0xC0 | c >> 6);
			all[n++] = (char)(0x80 | (c & 63));
		} else {
			all[n++] = (char)(0xE0 | c >> 12);
			all[n++] = (char)(0x80 | (c >> 6 & 63));
			all[n++] = (char)(0x80 | (c & 63));
		}
	}
	all[n] = 0;
	if (last > 0) {
		all[last] = 0;
		snprintf(it->maker, sizeof it->maker, "%.39s", all + last + 1);
		if (!it->card)
			all[first] = 0;
	}
	if (all[0])
		snprintf(it->first_name, sizeof it->first_name, "%.63s", all);
	// um acento cortado ao meio no fim vira sujeira na tela
	size_t end = strlen(it->first_name);
	while (end && ((uint8_t)it->first_name[end - 1] & 0xC0) == 0x80 && end > 60)
		it->first_name[--end] = 0;
	if (end && (uint8_t)it->first_name[end - 1] >= 0xC0)
		it->first_name[end - 1] = 0;
}

static bool ends_with(const char *s, const char *end)
{
	const size_t n = strlen(s), m = strlen(end);
	return n >= m && !strcasecmp(s + n - m, end);
}

static bool is_rom(const char *name) { return ends_with(name, ".nds") || ends_with(name, ".dsi") || ends_with(name, ".srl"); }

static bool read_rom(Item *it, const char *path, bool in_games)
{
	uint8_t head[0x200];
	FILE *f = fopen(full_path(path), "rb");
	if (!f)
		return false;
	memset(it, 0, sizeof *it);
	bool ok = fread(head, 1, sizeof head, f) == sizeof head;
	// um programa de DS sempre carrega o ARM9 na memória principal
	const uint32_t ram = head[0x28] | (uint32_t)head[0x29] << 8 | (uint32_t)head[0x2A] << 16 | (uint32_t)head[0x2B] << 24;
	ok = ok && ram >> 24 == 2;
	if (!ok) {
		fclose(f);
		return false;
	}
	snprintf(it->path, sizeof it->path, "%s", path);
	const char *file = strrchr(path, '/') + 1;
	snprintf(it->first_name, sizeof it->first_name, "%.*s", (int)(strlen(file) - 4), file);
	const char *code = (const char *)head + 12;
	it->card = memcmp(code, "####", 4) && memcmp(code, "\0\0\0\0", 4) && isalnum((uint8_t)code[0]) && isalnum((uint8_t)code[1]) &&
		isalnum((uint8_t)code[2]) && isalnum((uint8_t)code[3]) && (head[0x10] || head[0x11]);
	if (it->card)
		snprintf(it->key, sizeof it->key, "%.4s", code);
	else
		snprintf(it->key, sizeof it->key, "%08X", (unsigned)hash_of(path));
	it->first_game = it->card || in_games;
	uint8_t banner[0x440];
	const uint32_t at = head[0x68] | (uint32_t)head[0x69] << 8 | (uint32_t)head[0x6A] << 16 | (uint32_t)head[0x6B] << 24;
	if (at && !fseek(f, (long)at, SEEK_SET) && fread(banner, 1, sizeof banner, f) == sizeof banner) {
		memcpy(it->icon, banner + 0x20, sizeof it->icon);
		it->has_icon = true;
		read_title(it, banner + 0x340); // inglês: os jogos de DS não têm título em português
	}
	fclose(f);
	return true;
}

static void loading_frame(int found); // mostra que está procurando

static bool make_room(int n)
{
	if (n <= item_room)
		return true;
	const int want = n + 31 > MAX_ITEMS ? MAX_ITEMS : n + 31;
	Item *more = n <= MAX_ITEMS ? realloc(items, (size_t)want * sizeof *items) : NULL;
	if (!more)
		return false;
	items = more;
	item_room = want;
	return true;
}

static uint8_t seen[MAX_ITEMS]; // o arquivo ainda está no cartão
static uint32_t hashes[MAX_ITEMS]; // dos caminhos, só durante a procura
static bool list_changed;

static void scan(const char *folder, int depth, bool in_games)
{
	DIR *d = opendir(full_path(folder[0] ? folder : "/"));
	if (!d)
		return;
	struct dirent *e;
	while ((e = readdir(d))) {
		char path[MAX_PATH];
		if (e->d_name[0] == '.' || e->d_name[0] == '_' || snprintf(path, sizeof path, "%s/%s", folder, e->d_name) >= (int)sizeof path)
			continue;
		if (e->d_type == DT_DIR) {
			if (depth > 0 && strcasecmp(e->d_name, "NossaDash") && strcasecmp(e->d_name, "saves"))
				scan(path, depth - 1, in_games);
			continue;
		}
		if (!is_rom(e->d_name) || !strcasecmp(path, "/BOOT.NDS") || !strcasecmp(e->d_name, "nossa-dash.nds") || !strncasecmp(e->d_name, "nds-bootstrap", 13))
			continue;
		const uint32_t hash = hash_of(path);
		bool known = find(hidden, hidden_count, hash) >= 0;
		for (int i = 0; i < count && !known; i++)
			if (hashes[i] == hash && !strcmp(items[i].path, path))
				known = (seen[i] = 1);
		if (!known && make_room(count + 1) && read_rom(&items[count], path, in_games)) {
			hashes[count] = hash;
			seen[count] = 1;
			list_changed = true;
			if (count++ % 8 == 0)
				loading_frame(count);
		}
	}
	closedir(d);
}

enum { LIST_MAGIC = 0x334C444E };

static void save_list(void)
{
	FILE *f = save_begin();
	if (!f)
		return;
	const int32_t head[3] = { LIST_MAGIC, sizeof(Item), count };
	fwrite(head, 4, 3, f);
	fwrite(items, sizeof(Item), (size_t)count, f);
	save_end(f, "biblioteca.bin");
}

// A lista da última vez: a dash abre com ela na hora.
static bool load_list(void)
{
	FILE *f = open_data("biblioteca.bin", "rb");
	int32_t head[3];
	if (!f)
		return false;
	const bool ok = fread(head, 4, 3, f) == 3 && head[0] == LIST_MAGIC && head[1] == (int32_t)sizeof(Item) && head[2] > 0 && make_room(head[2]) &&
		fread(items, sizeof(Item), (size_t)head[2], f) == (size_t)head[2];
	count = ok ? head[2] : 0;
	fclose(f);
	return ok;
}

static void sort_items(void)
{
	apply_edits();
	qsort(items, (size_t)count, sizeof items[0], by_name);
}

// fresh: lê todos os arquivos de novo; senão, só os que ainda não estão na lista
static void scan_all(bool fresh)
{
	static const char *const usual[] = { "/Jogos", "/Games", "/roms/nds", "/nds", "/DS" };
	if (fresh)
		count = 0;
	list_changed = fresh;
	memset(seen, 0, sizeof seen);
	for (int i = 0; i < count; i++)
		hashes[i] = item_hash(i);
	for (int i = 0; i < 5; i++)
		scan(usual[i], 2, true);
	for (int i = 0; i < folder_count; i++)
		scan(folders[i], 2, true);
	scan("/Programas", 2, false);
	scan("/Apps", 2, false);
	scan("", 0, false);
	int kept = 0;
	for (int i = 0; i < count; i++)
		if (seen[i]) {
			if (kept != i)
				items[kept] = items[i];
			kept++;
		}
	list_changed = list_changed || kept != count;
	count = kept;
	sort_items();
	if (list_changed)
		save_list();
}

// ---- listas ----

// ALL_GAMES são todos os jogos; RANKED, os mais abertos.
enum { ALL_GAMES, RECENTS, FAVORITES, RANKED, PROGRAMS, HOME_GAMES, HOME_PROGRAMS };

static int rank_items(int to[MAX_TOP])
{
	int n = 0, times[MAX_TOP], age[MAX_TOP];
	for (int i = 0; i < count; i++) {
		if (!items[i].game)
			continue;
		const uint32_t h = item_hash(i);
		const int t = times_opened(h), r = find(recents, recent_count, h), a = r < 0 ? MAX_RECENT : r;
		int at = n;
		while (at > 0 && (t > times[at - 1] || (t == times[at - 1] && a < age[at - 1])))
			at--;
		if (!t || at == MAX_TOP)
			continue;
		for (int k = n < MAX_TOP ? n++ : MAX_TOP - 1; k > at; k--) {
			to[k] = to[k - 1];
			times[k] = times[k - 1];
			age[k] = age[k - 1];
		}
		to[at] = i;
		times[at] = t;
		age[at] = a;
	}
	return n;
}

static int fill_list(int list, int *to)
{
	int n = 0;
	if (list == RANKED)
		return rank_items(to);
	const bool home = list == HOME_GAMES || list == HOME_PROGRAMS, games = list != HOME_PROGRAMS && list != PROGRAMS;
	// os abertos por último na frente
	if (list == RECENTS || home)
		for (int r = 0; r < recent_count; r++)
			for (int i = 0; i < count; i++)
				if (items[i].game == games && item_hash(i) == recents[r])
					to[n++] = i;
	for (int i = 0; i < count && list != RECENTS; i++)
		if (items[i].game == games && (list != FAVORITES || is_fav(i)) && !(home && find(recents, recent_count, item_hash(i)) >= 0))
			to[n++] = i;
	return n;
}

static int sizes[HOME_GAMES]; // quantos em cada lista
static int tops[MAX_TOP], top_count;

static void count_lists(void)
{
	static int unused[MAX_ITEMS];
	for (int l = 0; l < HOME_GAMES; l++)
		sizes[l] = fill_list(l, unused);
	top_count = rank_items(tops);
}
