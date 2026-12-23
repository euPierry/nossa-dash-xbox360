// O que a pessoa mudou em cada jogo: nome e categoria. Guardado em game:\editados.txt; as imagens ficam com covers.c.

typedef struct {
	char path[256], name[64]; // nome vazio: o original
	char kind;                // 'J' jogo, 'P' programa, '-' o que a dash achou
} Edit;

static Edit edits[MAX_ITEMS];
static int edit_count;

static Edit *edit_of(const char *path)
{
	for (int i = 0; i < edit_count; i++)
		if (same_path(edits[i].path, path))
			return &edits[i];
	return NULL;
}

static void save_edits(void)
{
	FILE *f = fopen("game:\\editados.txt", "wb");
	if (!f)
		return;
	for (int i = 0; i < edit_count; i++)
		if (edits[i].name[0] || edits[i].kind != '-')
			fprintf(f, "%c %s|%s\n", edits[i].kind, edits[i].name, edits[i].path);
	fclose(f);
}

static void load_edits(void)
{
	FILE *f = fopen("game:\\editados.txt", "rb");
	if (!f)
		return;
	char line[400];
	while (edit_count < MAX_ITEMS && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *bar = strchr(line, '|');
		if (!bar || bar < line + 2 || !bar[1])
			continue;
		*bar = 0;
		Edit *e = &edits[edit_count++];
		e->kind = line[0] == 'J' || line[0] == 'P' ? line[0] : '-';
		snprintf(e->name, sizeof e->name, "%.63s", line + 2);
		snprintf(e->path, sizeof e->path, "%.255s", bar + 1);
	}
	fclose(f);
}

static int by_name(const void *a, const void *b)
{
	const int r = strcasecmp(((const Item *)a)->name, ((const Item *)b)->name);
	return reverse_order ? -r : r;
}

// Põe nome e categoria de cada item por cima dos originais e arruma a ordem; o disco no leitor fica sempre na frente.
static void apply_edits(Item *list, int n)
{
	for (int i = 0; i < n; i++) {
		const Edit *e = edit_of(list[i].path);
		snprintf(list[i].name, sizeof list[i].name, "%s", e && e->name[0] ? e->name : list[i].first_name);
		list[i].game = e && e->kind != '-' ? e->kind == 'J' : list[i].first_game;
	}
	const int disc = n && !strncmp(list[0].path, "dvd:", 4);
	qsort(list + disc, (size_t)(n - disc), sizeof list[0], by_name);
}

// name ou kind NULL: não mexe nesse campo.
static void set_edit(const char *path, const char *name, const char *kind)
{
	Edit *e = edit_of(path);
	if (!e && edit_count < MAX_ITEMS) {
		e = &edits[edit_count++];
		*e = (Edit){ .kind = '-' };
		snprintf(e->path, sizeof e->path, "%s", path);
	}
	if (!e)
		return;
	if (name)
		snprintf(e->name, sizeof e->name, "%s", name);
	if (kind)
		e->kind = *kind;
	save_edits();
	apply_edits(items, count);
}

// ---- teclado na tela ----

enum { KEY_ROWS = 5, KEY_COLUMNS = 11 };
static const char *const key_caps[KEY_ROWS][KEY_COLUMNS] = {
	{ "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-" },
	{ "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", ":" },
	{ "a", "s", "d", "f", "g", "h", "j", "k", "l", "ç", "'" },
	{ "z", "x", "c", "v", "b", "n", "m", ",", ".", "!", "&" },
	{ "á", "â", "ã", "é", "ê", "í", "ó", "ô", "õ", "ú", "?" },
};
static char typed[256];
static size_t typed_max = 63; // nome de jogo: 63; mensagem do chat: mais
static int key_x, key_y;
static bool key_upper;

static const char *key_text(int row, int column)
{
	static char out[4];
	const char *k = key_caps[row][column];
	snprintf(out, sizeof out, "%s", k);
	if (key_upper && k[0] >= 'a' && k[0] <= 'z')
		out[0] = (char)(k[0] - 32);
	else if (key_upper && (uint8_t)k[0] == 0xC3)
		out[1] = (char)(k[1] - 32); // maiúscula acentuada em UTF-8
	return out;
}

static void key_open(const char *text)
{
	typed_max = 63;
	snprintf(typed, typed_max + 1, "%s", text);
	key_x = key_y = 0;
	key_upper = !typed[0];
}

static void key_add(const char *s)
{
	const size_t n = strlen(typed);
	if (n + strlen(s) <= typed_max)
		snprintf(typed + n, sizeof typed - n, "%s", s);
	key_upper = s[0] == ' ';
}

static void key_erase(void)
{
	size_t n = strlen(typed);
	while (n && ((uint8_t)typed[--n] & 0xC0) == 0x80) {
	}
	typed[n] = 0;
	key_upper = !n || typed[n - 1] == ' ';
}
