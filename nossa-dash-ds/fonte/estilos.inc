// Os nove estilos, os temas do cartão e o que está em uso. Incluído por dash.c.

enum { STYLE_TAHOE, STYLE_STEAM, STYLE_PS5, STYLE_XBOX, STYLE_SWITCH, STYLE_CATALOG, STYLE_BLOCKS, STYLE_PANELS, STYLE_SHELF, THEMES };

typedef struct {
	const char *name;
	uint32_t bg, text, dim, card, line, accent, panel;
} Theme;

// as mesmas cores da Nossa Dash do Xbox 360
static const Theme themes[THEMES] = {
	{ "Tahoe", 0xFF4FA9E8, 0xFF10243A, 0xFF2F4A66, 0x66FFFFFF, 0x1A102438, 0xFF0A78FF, 0xFFE4F2FC },
	{ "SteamOS", 0xFF0E141B, 0xFFFFFFFF, 0xFFB8BCBF, 0xFF23262E, 0x14FFFFFF, 0xFF1A9FFF, 0xFF171D25 },
	{ "PS5", 0xFF070A12, 0xFFFFFFFF, 0xB0FFFFFF, 0x24FFFFFF, 0x26FFFFFF, 0xFF2F7BFF, 0xFF141A28 },
	{ "Xbox Series", 0xFF101010, 0xFFFFFFFF, 0xB0FFFFFF, 0xFF2B2B2B, 0x1FFFFFFF, 0xFF107C10, 0xFF1A1A1A },
	{ "Switch 2", 0xFFECECEE, 0xFF2D2D30, 0xFF6D7075, 0xFFFFFFFF, 0x402D2D30, 0xFF00A5C8, 0xFFF7F7F8 },
	{ "Catálogo", 0xFF0E141B, 0xFFFFFFFF, 0xFFB8BCBF, 0xFF23262E, 0x14FFFFFF, 0xFF1A9FFF, 0xFF171D25 },
	{ "Xbox 360", 0xFF1C2124, 0xFFFFFFFF, 0xFFC3C9CC, 0xFF30383C, 0x1AFFFFFF, 0xFF1FA32A, 0xFF242A2E },
	{ "Painéis", 0xFF101216, 0xFFFFFFFF, 0xFFC2C5CB, 0xFF22252B, 0x1AFFFFFF, 0xFF3D8BFF, 0xFF181B20 },
	{ "Estante", 0xFF23292E, 0xFFFFFFFF, 0xFFC9CED2, 0xFF3A4248, 0x1FFFFFFF, 0xFFC3126F, 0xFF2D343A },
};

// os nomes usados nos arquivos tema.txt, os mesmos do Xbox 360
static const char *const style_keys[THEMES] = { "tahoe", "steamos", "ps5", "xbox-series", "switch-2", "catalogo", "xbox-360", "paineis", "estante" };

// Um tema do cartão: NossaDash/temas/<id>/tema.txt, com nome, autor, descricao, base e cores, e um papel.jpg se quiser.
enum { MAX_LOOKS = 24 };
typedef struct {
	char id[32], name[32], author[32], about[96];
	int base;
	uint32_t colours[7];
	bool paper;
} Look;
static Look looks[MAX_LOOKS];
static int look_count;

static int theme = STYLE_STEAM;
static char skin[32]; // o tema do cartão em uso, ou ""
static Theme wearing = { "SteamOS", 0xFF0E141B, 0xFFFFFFFF, 0xFFB8BCBF, 0xFF23262E, 0x14FFFFFF, 0xFF1A9FFF, 0xFF171D25 };
static bool own_paper;

static const Look *look_find(const char *id)
{
	for (int i = 0; i < look_count; i++)
		if (!strcmp(looks[i].id, id))
			return &looks[i];
	return NULL;
}

static void scene_reset(void);
static void paper_free(void);

static void wear(int style, const Look *l)
{
	theme = style;
	wearing = themes[style];
	snprintf(skin, sizeof skin, "%s", l ? l->id : "");
	own_paper = l && l->paper;
	if (l) {
		const uint32_t *c = l->colours;
		wearing = (Theme){ themes[style].name, c[0], c[1], c[2], c[3], c[4], c[5], c[6] };
	}
	scene_reset();
	if (style != STYLE_TAHOE)
		paper_free();
}

static int by_look(const void *a, const void *b) { return strcasecmp(((const Look *)a)->name, ((const Look *)b)->name); }

static void load_looks(void)
{
	char path[300];
	look_count = 0;
	snprintf(path, sizeof path, "%s/NossaDash/temas", sys_root);
	DIR *d = opendir(path);
	struct dirent *e;
	while (d && look_count < MAX_LOOKS && (e = readdir(d))) {
		if (e->d_name[0] == '.' || strlen(e->d_name) > 31)
			continue;
		snprintf(path, sizeof path, "%s/NossaDash/temas/%.31s/tema.txt", sys_root, e->d_name);
		FILE *f = fopen(path, "rb");
		if (!f)
			continue;
		Look l = { .base = -1 };
		char line[160];
		bool coloured = false;
		snprintf(l.id, sizeof l.id, "%.31s", e->d_name);
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\r\n")] = 0;
			char *v = strchr(line, ' ');
			if (!v)
				continue;
			*v++ = 0;
			if (!strcmp(line, "nome"))
				snprintf(l.name, sizeof l.name, "%.31s", v);
			else if (!strcmp(line, "autor"))
				snprintf(l.author, sizeof l.author, "%.31s", v);
			else if (!strcmp(line, "descricao"))
				snprintf(l.about, sizeof l.about, "%.95s", v);
			else if (!strcmp(line, "cores")) {
				int n = 0;
				for (char *p = v; n < 7; n++) {
					char *end;
					l.colours[n] = (uint32_t)strtoul(p, &end, 16);
					if (end == p)
						break;
					p = end;
				}
				coloured = n == 7;
			} else if (!strcmp(line, "base"))
				for (int i = 0; i < THEMES; i++)
					if (!strcmp(v, style_keys[i]))
						l.base = i;
		}
		fclose(f);
		snprintf(path, sizeof path, "%s/NossaDash/temas/%s/papel.jpg", sys_root, l.id);
		f = fopen(path, "rb");
		l.paper = f != NULL;
		if (f)
			fclose(f);
		if (l.base >= 0 && coloured && l.name[0])
			looks[look_count++] = l;
	}
	if (d)
		closedir(d);
	qsort(looks, (size_t)look_count, sizeof looks[0], by_look);
}
