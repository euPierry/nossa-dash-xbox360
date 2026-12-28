// Aparência: cores dos estilos, peças comuns, tela inicial e biblioteca. Incluído por main.c.

#define STYLE theme
// do Catálogo em diante valem as mesmas configurações, menus e rodapé do SteamOS
#define STEAMY (STYLE == STYLE_STEAM || STYLE >= STYLE_CATALOG)
// nestes a Loja, a Comunidade e o Sistema são páginas inteiras do início
#define PAGED (STYLE == STYLE_PANELS || STYLE == STYLE_SHELF)
#define BG (wearing.bg)
#define TEXT (wearing.text)
#define DIM (wearing.dim)
#define CARD (wearing.card)
#define LINE (wearing.line)
#define ACCENT (wearing.accent)
#define PANEL (wearing.panel)
#define WHITE 0xFFFFFFFF
#define INK 0xFF10243A
#define YELLOW 0xFFF5C542
#define GREEN 0xFF1FA85A
#define RED 0xFFE0453A

static uint32_t fade(uint32_t argb, float alpha)
{
	const float a = (float)(argb >> 24) * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha);
	return (uint32_t)a << 24 | (argb & 0xFFFFFF);
}

// a mesma cor mais escura
static uint32_t shade(uint32_t c, float by)
{
	return 0xFF000000 | (uint32_t)((c >> 16 & 255) * by) << 16 | (uint32_t)((c >> 8 & 255) * by) << 8 | (uint32_t)((c & 255) * by);
}

static void centered(float cx, float y, UiFont font, uint32_t argb, float max, const char *s)
{
	const float w = ui_width(font, s);
	ui_text(cx - (max > 0 && w > max ? max : w) / 2, y, font, argb, max, s);
}

static void right_text(float x, float y, UiFont font, uint32_t argb, const char *s)
{
	ui_text(x - ui_width(font, s), y, font, argb, 0, s);
}

// branco sobre o papel de parede: uma sombra leve segura a leitura
static float soft_text(float x, float y, UiFont font, uint32_t argb, const char *s)
{
	if (STYLE == STYLE_TAHOE)
		ui_text(x, y + 1, font, 0x660A3A6A, 0, s);
	return ui_text(x, y, font, argb, 0, s);
}

static const struct tm *clock_tm(void)
{
	static struct tm t;
	const time_t now = time(NULL);
	const struct tm *l = localtime(&now);
	if (l)
		t = *l;
	return &t;
}

static const char *clock_text(void)
{
	static char s[8];
	strftime(s, sizeof s, "%H:%M", clock_tm());
	return s;
}

// a rede é consultada uma vez por segundo
static bool online(char ip[32])
{
	static struct in_addr address;
	static bool has;
	static int frames;
	if (frames-- <= 0) {
		frames = 60;
		has = xsdk_net_address(&address) == 0;
	}
	if (ip && (!has || !inet_ntop(AF_INET, &address, ip, 32)))
		snprintf(ip, 32, "-");
	return has;
}

static const SystemStats *stats_now(void)
{
	static SystemStats stats;
	static time_t since;
	const time_t now = time(NULL);
	if (!since || now - since >= 10) {
		since = now;
		system_stats(&stats);
	}
	return &stats;
}

static void switch_button(float x, float y, bool on)
{
	const uint32_t colour = !on ? (STYLE == STYLE_TAHOE ? 0x40102438 : STYLE == STYLE_SWITCH ? 0xFFC4C6CA : 0x30FFFFFF)
		: STYLE == STYLE_SWITCH ? 0xFFE60012 : ACCENT;
	ui_round(x, y, 52, 28, 14, colour, colour);
	if (STYLE == STYLE_TAHOE)
		ui_round(on ? x + 21 : x + 3, y + 3, 28, 22, 11, WHITE, WHITE);
	else
		ui_circle(on ? x + 38 : x + 14, y + 14, 22, WHITE);
}

static void plain_avatar(float x, float y, float size, float radius)
{
	ui_round(x, y, size, size, radius, 0xFF8A5CF6, 0xFF4C1D95);
	ui_icon(ICON_USER, x + size * 0.2f, y + size * 0.2f, size * 0.6f, WHITE);
}

// a foto de quem entrou; sem perfil, o boneco
static void avatar(float x, float y, float size, float radius)
{
	const Profile *p = signed_profile();
	const Cover *c = p && p->face ? picture_get(p->key, p->face, p->face_size) : NULL;
	if (c)
		ui_image(&c->texture, x, y, size, size, 0, 0, 1, 1, radius, WHITE);
	else
		plain_avatar(x, y, size, radius);
}

// ---- botões do rodapé ----

typedef struct {
	const char *button, *text;
} Hint;

static float hint_width(const Hint *h)
{
	float b = ui_width(UI_SMALLB, h->button) + 16;
	b = b < 26 ? 26 : b;
	return b + 10 + ui_width(STEAMY ? UI_TINY : STYLE == STYLE_SWITCH ? UI_BODY : UI_SMALL, h->text);
}

static float hint(float x, float cy, const Hint *h)
{
	const bool dark = STYLE == STYLE_SWITCH;
	const UiFont font = STEAMY ? UI_TINY : dark ? UI_BODY : UI_SMALL;
	float b = ui_width(UI_SMALLB, h->button) + 16;
	b = b < 26 ? 26 : b;
	ui_round(x, cy - 13, b, 26, 13, dark ? 0xFF2D2D30 : WHITE, dark ? 0xFF2D2D30 : WHITE);
	centered(x + b / 2, cy - 9, UI_SMALLB, dark ? WHITE : 0xFF000000, 0, h->button);
	const uint32_t colour = dark ? TEXT : STEAMY ? WHITE : STYLE == STYLE_TAHOE ? WHITE : 0xC0FFFFFF;
	soft_text(x + b + 10, cy - (font == UI_TINY ? 8.5f : font == UI_SMALL ? 9 : 11), font, colour, h->text);
	return x + hint_width(h);
}

// da direita para a esquerda, terminando na margem do estilo; o Tahoe põe o último à direita e os outros à esquerda
static void hints(const Hint *list, int n, const char *menu)
{
	const float gap = 26;
	if (STYLE == STYLE_TAHOE) {
		float x = 32;
		for (int i = 0; i + 1 < n; i++)
			x = hint(x, 666, &list[i]) + gap;
		if (n)
			hint(1248 - hint_width(&list[n - 1]), 666, &list[n - 1]);
		return;
	}
	float cy = 681, right = 1224;
	if (STEAMY) {
		ui_rect(0, 670, 1280, 50, 0xFF000000);
		cy = 695;
		right = 1232;
	} else if (STYLE == STYLE_SWITCH) {
		ui_rect(40, 657, 1200, 1.5f, LINE);
		ui_icon(ICON_PAD, 54, 673, 31, TEXT);
		cy = 689;
		right = 1226;
	}
	float w = 0;
	for (int i = 0; i < n; i++)
		w += hint_width(&list[i]) + (i ? gap : 0);
	float x = right - w;
	for (int i = 0; i < n; i++)
		x = hint(x, cy, &list[i]) + gap;
	if (menu && STEAMY)
		hint(48, cy, &(Hint){ "START", menu });
	else if (menu && STYLE == STYLE_SWITCH)
		hint(110, cy, &(Hint){ "START", menu });
}

// ---- arte dos jogos ----

static const uint32_t art_top[] = { 0xFF3A5F8A, 0xFF5E4A8A, 0xFF3D7A52, 0xFF9A5A2C, 0xFF8A3F55, 0xFF2F7F8C };
static const uint32_t art_low[] = { 0xFF141D29, 0xFF1A1429, 0xFF12231A, 0xFF291A10, 0xFF290F18, 0xFF0E2429 };

static UiIcon item_icon(int n)
{
	const char *p = items[n].path;
	return !strncmp(p, "dvd:", 4) ? ICON_DISC : items[n].game ? ICON_PAD : strstr(p, "XeXMenu") ? ICON_FOLDER : strstr(p, "Nexus") ? ICON_DESKTOP
		: strstr(p, "Moon") ? ICON_PAD : ICON_APPS;
}

// preenche a área com a imagem, cortando a sobra; das caixas do Xbox 360 some primeiro a faixa de cima
static void fill_image(const XsdkTexture *t, float art, bool boxart, float x, float y, float w, float h, float radius, uint32_t tint)
{
	const float want = w / h;
	float u = 0, v = 0, pu = 1, pv = 1;
	if (want > art) {
		pv = art / want;
		v = boxart ? (1 - pv < 0.133f ? 1 - pv : 0.133f) : (1 - pv) / 2;
	} else {
		pu = want / art;
		u = (1 - pu) / 2;
	}
	ui_image(t, x, y, w, h, u, v, u + pu, v + pv, radius, tint);
}

static void tile(int n, float x, float y, float w, float h, float radius, bool star)
{
	const Cover *c = cover_get(items[n].path);
	if (c) {
		fill_image(&c->texture, (float)c->width / c->height, c->boxart, x, y, w, h, radius, WHITE);
	} else {
		const int k = n % 6;
		const float s = (w < h ? w : h) * 0.34f;
		const bool named = w >= 140;
		ui_round(x, y, w, h, radius, art_top[k], art_low[k]);
		ui_icon(item_icon(n), x + (w - s) / 2, y + (h - s) / 2 - (named ? 16 : 0), s, WHITE);
		if (named)
			centered(x + w / 2, y + (h + s) / 2 - 4, UI_BOLD, WHITE, w - 20, items[n].name);
	}
	if (star && find(favs, fav_count, items[n].path) >= 0) {
		ui_circle(x + w - 20, y + 20, 28, 0x90000000);
		ui_icon(ICON_STAR_FULL, x + w - 28, y + 12, 16, YELLOW);
	}
}

// imagem deitada do jogo: o fundo; sem ele, a capa desfocada com a capa inteira por cima
static void wide(int n, float x, float y, float w, float h, float radius)
{
	const Cover *b = banner_get(items[n].path);
	if (b) {
		fill_image(&b->texture, (float)b->width / b->height, false, x, y, w, h, radius, WHITE);
		return;
	}
	const Cover *c = cover_get(items[n].path);
	if (!c) {
		tile(n, x, y, w, h, radius, false);
		return;
	}
	if (c->has_blur)
		fill_image(&c->blur, (float)c->width / c->height, false, x, y, w, h, radius, 0xFFC0C0C0);
	const float ch = h * 0.86f, cw = ch * c->width / c->height;
	ui_shadow(x + (w - cw) / 2, y + (h - ch) / 2 + 6, cw, ch, 6, 30, 0xA0000000);
	ui_image(&c->texture, x + (w - cw) / 2, y + (h - ch) / 2, cw, ch, 0, 0, 1, 1, 6, WHITE);
}

// fundo de tela inteira com a arte do jogo
static void scenery(int n, float alpha, bool blurred)
{
	const uint32_t tint = fade(blurred ? 0xFF9E9E9E : WHITE, alpha);
	const Cover *b = n >= 0 ? banner_get(items[n].path) : NULL;
	if (b && !blurred) {
		fill_image(&b->texture, 1280 / 720.0f, false, 0, 0, 1280, 720, 0, tint);
		return;
	}
	const Cover *c = b ? b : n >= 0 ? cover_get(items[n].path) : NULL;
	if (c && c->has_blur) {
		const float shape = c == b ? 1 : (float)c->width / c->height / (1280 / 720.0f);
		ui_image(&c->blur, 0, 0, 1280, 720, 0.05f, 0.5f - 0.45f * shape, 0.95f, 0.5f + 0.45f * shape, 0,
			c == b ? tint : fade(0xFFB0B0B0, alpha));
		return;
	}
	const int k = n >= 0 ? n % 6 : 0;
	ui_gradient(0, 0, 1280, 720, fade(art_top[k], alpha), fade(art_low[k], alpha));
}

// quadros desde a última troca de jogo, e o jogo de antes: a arte nova entra por cima da velha
static int still, scene_now = -1, scene_before = -1;

// Quanto da arte nova já entrou, de 0 a 1.
static float scene_change(int n)
{
	if (n != scene_now) {
		scene_before = scene_now;
		scene_now = n;
		still = 0;
	}
	if (still >= 16 || scene_before >= count)
		scene_before = -1;
	return scene_before >= 0 ? still / 16.0f : 1;
}

static void scenery_blend(int n, bool blurred)
{
	const float in = scene_change(n);
	if (scene_before >= 0)
		scenery(scene_before, 1, blurred);
	scenery(n, in, blurred);
}

// Prints do jogo escolhido. Só pede ao parar num jogo, para não baixar tudo ao passar; sem print, não sobra nada na tela.
static void shots(int n, float x, float y, float w, float h, float gap, int max, float radius, const char *title, UiFont font)
{
	if (n < 0 || still < 14)
		return;
	const float alpha = (still - 14) / 14.0f;
	int at = 0;
	for (int i = 0; i < SHOTS && at < max; i++) {
		const Cover *c = shot_get(items[n].path, i);
		if (!c)
			continue;
		if (!at)
			ui_text(x, y, font, fade(font == UI_TINY ? DIM : TEXT, alpha), 0, title);
		const float px = x + at++ * (w + gap), py = y + (font == UI_TINY ? 27 : 32);
		ui_shadow(px, py + 6, w, h, radius, 18, fade(0x80000000, alpha));
		fill_image(&c->texture, (float)c->width / c->height, false, px, py, w, h, radius, fade(WHITE, alpha));
	}
}

static const char *played(int n)
{
	const int r = find(recents, recent_count, items[n].path);
	return r == 0 ? "Jogado por último" : r > 0 ? "Jogado há pouco tempo" : items[n].game ? "Pronto para jogar" : "Pronto para abrir";
}

static const char *place(int n)
{
	const int d = drive_of(items[n].path);
	return !strncmp(items[n].path, "dvd:", 4) ? "No leitor de disco" : d >= 0 ? drives[d].where : "No HD";
}

static int tab_count(int t)
{
	int n = 0;
	for (int i = 0; i < count; i++)
		n += in_tab(t, i);
	return n;
}

// ---- estado da tela inicial ----

// Z_KEYS são os atalhos de cada estilo; Z_PLAY, os botões embaixo do nome no PS5 e no Catálogo; Z_DOORS, a Loja e a
// Comunidade no PS5 e no Xbox Series; Z_TOP e Z_PILES, as fileiras de baixo do Catálogo
enum { Z_GAMES, Z_KEYS, Z_PLAY, Z_DOORS, Z_TOP, Z_PILES };
// as páginas do início nos estilos PAGED; nos outros é sempre a primeira
enum { AT_START, AT_SHOP, AT_COMMUNITY, AT_SYSTEM, HOME_PAGES };
enum { GO_HOME, GO_LIBRARY, GO_FAVORITES, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_SETTINGS, GO_POWER, GO_WHO, GO_COMMUNITY, GO_SHOP, GO_PROGRAMS, GOES };
static const char *const go_names[GOES] = { "Início", "Biblioteca", "Favoritos", "Copiar disco", "Arquivos", "Rede", "Controles",
	"Configurações", "Energia", "Perfil", "Comunidade", "Loja", "Programas" };
static const UiIcon go_icons[GOES] = { ICON_HOME, ICON_GRID, ICON_STAR, ICON_DISC, ICON_FOLDER, ICON_WIFI, ICON_PAD, ICON_GEAR,
	ICON_POWER, ICON_USER, ICON_USERS, ICON_BAG, ICON_APPS };
enum { MAX_KEYS = 12 };

// Os atalhos de cada estilo. Todos levam a tudo; o que falta aqui já está noutro lugar da mesma tela.
static const uint8_t *keys(int *n)
{
	static const uint8_t tahoe[] = { GO_HOME, GO_LIBRARY, GO_SHOP, GO_COMMUNITY, GO_PROGRAMS, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
	static const uint8_t ps5[] = { GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
	static const uint8_t series[] = { GO_LIBRARY, GO_PROGRAMS, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
	static const uint8_t two[] = { GO_SHOP, GO_COMMUNITY, GO_LIBRARY, GO_FAVORITES, GO_PROGRAMS, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
	static const uint8_t bar[] = { GO_SHOP, GO_COMMUNITY, GO_LIBRARY, GO_PROGRAMS, GO_DISC, GO_FILES, GO_NET, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER };
	switch (STYLE) {
	case STYLE_TAHOE:
		*n = sizeof tahoe;
		return tahoe;
	case STYLE_PS5:
		*n = sizeof ps5;
		return ps5;
	case STYLE_XBOX:
		*n = sizeof series;
		return series;
	case STYLE_SWITCH:
		*n = sizeof two;
		return two;
	default:
		*n = sizeof bar;
		return bar;
	}
}

static int tab = ALL_GAMES, selected, zone, card, home_page;
static float slide; // vai de -1 ou 1 a zero depois de cada troca de jogo
// há um jogo escolhido na tela inicial, e não um atalho
#define ON_GAME (!home_page && zone != Z_KEYS && zone != Z_DOORS && zone != Z_PILES)

// no PS5 a fileira termina com o quadro da biblioteca
static int home_count(void)
{
	return shown_count + (STYLE == STYLE_PS5 ? 1 : 0);
}

// ---- áreas da dash, trocadas com LB e RB ----

enum { AREA_HOME, AREA_SHOP, AREA_COMMUNITY, AREA_LIBRARY, AREA_PROGRAMS, AREA_SYSTEM, AREAS };
static const struct {
	const char *name;
	int page, tab; // a página do início, ou a lista da biblioteca
} areas[AREAS] = { { "Início", AT_START, 0 }, { "Loja", AT_SHOP, 0 }, { "Comunidade", AT_COMMUNITY, 0 }, { "Biblioteca", 0, ALL_GAMES },
	{ "Programas", 0, PROGRAMS }, { "Sistema", AT_SYSTEM, 0 } };

// Só os estilos PAGED têm páginas para a Loja, a Comunidade e o Sistema; nos outros elas são atalhos na tela.
static bool area_shown(int k) { return PAGED || !areas[k].page; }

static bool in_library(void);

static int area_now(void)
{
	if (in_library())
		return tab == PROGRAMS ? AREA_PROGRAMS : AREA_LIBRARY;
	for (int k = 0; k < AREAS; k++)
		if (!areas[k].tab && areas[k].page == home_page)
			return k;
	return AREA_HOME;
}

// ---- listas de jogos, dentro da biblioteca e escolhidas pelo direcional ----

static const struct {
	const char *name;
	int tab;
	UiIcon icon;
} lists[] = { { "Todos", ALL_GAMES, ICON_PAD }, { "Recentes", RECENTS, ICON_CLOCK }, { "Favoritos", FAVORITES, ICON_STAR }, { "Mais abertos", RANKED, ICON_ACTIVITY },
	{ "HD do Xbox", ON_DISK, ICON_DATABASE }, { "Pendrive", ON_STICK, ICON_FOLDER } };
enum { LISTS = sizeof lists / sizeof lists[0] };
static bool on_lists; // o foco está nelas, e não nos jogos
// no Tahoe e no Xbox Series elas ficam ao lado da grade; nos outros, em cima
#define LISTS_ASIDE (STYLE == STYLE_TAHOE || STYLE == STYLE_XBOX)
static int tops[MAX_TOP], top_count;

static int tab_size(int t) { return t == RANKED ? top_count : tab_count(t); }

static bool list_shown(int k) { return !k || lists[k].tab == tab || tab_size(lists[k].tab); }

static int list_now(void)
{
	int k = 0;
	while (k < LISTS - 1 && lists[k].tab != tab)
		k++;
	return lists[k].tab == tab ? k : 0;
}

static const char *upper(char *out, size_t size, const char *s);

typedef struct {
	float h, pad, gap, radius;
	UiFont font;
	uint32_t ink, quiet, fill, lit, lit_ink; // o texto da lista aberta, o das outras, o fundo da aberta e as cores com o foco
	bool capital;
} ListLook;

// Uma fileira com as listas que têm jogos. Com x negativo, termina em -x; devolve onde terminou.
static float list_row(const ListLook *l, float x, float y)
{
	char line[LISTS][48];
	float w[LISTS], total = -l->gap;
	for (int k = 0; k < LISTS; k++) {
		if (!list_shown(k))
			continue;
		char plain[48];
		snprintf(plain, sizeof plain, "%s %d", lists[k].name, tab_size(lists[k].tab));
		snprintf(line[k], sizeof line[k], "%s", plain);
		if (l->capital)
			upper(line[k], sizeof line[k], plain);
		w[k] = ui_width(l->font, line[k]) + 2 * l->pad;
		total += w[k] + l->gap;
	}
	x = x < 0 ? -x - total : x;
	const float tall = l->font == UI_TINY ? 16 : l->font == UI_SMALLB ? 18 : 22;
	for (int k = 0; k < LISTS; k++) {
		if (!list_shown(k))
			continue;
		const bool open = lists[k].tab == tab, lit = open && on_lists;
		const uint32_t fill = lit ? l->lit : l->fill;
		if (open)
			ui_round(x, y, w[k], l->h, l->radius, fill, fill);
		ui_text(x + l->pad, y + (l->h - tall) / 2, l->font, lit ? l->lit_ink : open ? l->ink : l->quiet, 0, line[k]);
		x += w[k] + l->gap;
	}
	return x;
}

static void nothing_here(float cx, float y)
{
	centered(cx, y, UI_HEAD, TEXT, 0, "Nada por aqui ainda");
	centered(cx, y + 40, UI_BODY, DIM, 0, "Copie os jogos para Hdd1\\Games, cada um na sua pasta, e aperte Y.");
}

// ---- Tahoe ----

static void wallpaper(void)
{
	const Cover *own = paper[0] ? banner_get(paper) : NULL;
	if (own) {
		ui_backdrop(own->has_blur ? &own->blur : NULL);
		fill_image(&own->texture, (float)own->width / own->height, false, 0, 0, 1280, 720, 0, WHITE);
		return;
	}
	const Cover *w = art_get(ART_WALLPAPER), *g = art_get(ART_GLASS);
	ui_backdrop(g ? &g->texture : NULL);
	if (w)
		ui_image(&w->texture, 0, 0, 1280, 720, 0, 0, 1, 1, 0, WHITE);
	else
		ui_gradient(0, 0, 1280, 720, 0xFF1C6FD0, 0xFFA8DCF4);
}

static void menu_bar(const char *app)
{
	static const char *const days[] = { "dom.", "seg.", "ter.", "qua.", "qui.", "sex.", "sáb." };
	static const char *const months[] = { "jan.", "fev.", "mar.", "abr.", "mai.", "jun.", "jul.", "ago.", "set.", "out.", "nov.", "dez." };
	ui_icon(ICON_PAD, 32, 12, 22, WHITE);
	float x = 65 + soft_text(65, 12, UI_BOLD, WHITE, app ? app : "Nossa Dash");
	if (!app) {
		x += 18;
		for (int side = 0; side < 2; side++) {
			ui_border(x, 13, 28, 20, 7, 1.5f, 0xB0FFFFFF);
			centered(x + 14, 14, UI_SMALLB, WHITE, 0, side ? "RB" : "LB");
			x += 36;
			for (int i = 0; !side && i < AREAS; i++) {
				if (!area_shown(i))
					continue;
				const float w = ui_width(UI_BODY, areas[i].name);
				if (i == area_now()) {
					ui_round(x, 7, w + 28, 32, 16, 0x42FFFFFF, 0x42FFFFFF);
					ui_border(x, 7, w + 28, 32, 16, 1, 0x55FFFFFF);
				}
				soft_text(x + 14, 12, UI_BODY, WHITE, areas[i].name);
				x += w + 36;
			}
		}
	}
	const struct tm *t = clock_tm();
	char line[48];
	snprintf(line, sizeof line, "%s %d de %s  %s", days[t->tm_wday % 7], t->tm_mday, months[t->tm_mon % 12], clock_text());
	const float w = ui_width(UI_BOLD, line);
	soft_text(1248 - w, 12, UI_BOLD, WHITE, line);
	ui_icon(ICON_WIFI, 1248 - w - 38, 12, 22, online(NULL) ? WHITE : 0x60FFFFFF);
}

// focus: ícone escolhido ou -1; open: destino da tela aberta, com um ponto embaixo
static void dock(int focus, int open)
{
	// na ordem de GO_
	static const uint32_t top[GOES] = { 0xFF4DB5FF, 0xFFB58BFF, 0xFFFFC84A, 0xFFFFB84A, 0xFF6FD9FF, 0xFF5FE08A, 0xFFFF7FA6, 0xFFAAB4C0, 0xFF4A5563,
		0xFFFF9F6B, 0xFF7C8CFF, 0xFFFF6F61, 0xFF4FD6C4 };
	static const uint32_t low[GOES] = { 0xFF0A6CF0, 0xFF6A3DF0, 0xFFE09A00, 0xFFF57C10, 0xFF1B9FE6, 0xFF17A94C, 0xFFEA2F63, 0xFF69747F, 0xFF1F2732,
		0xFFE0561C, 0xFF3A45D8, 0xFFD92B2B, 0xFF0E9A88 };
	static float grow[MAX_KEYS]; // cada ícone cresce e volta aos poucos
	int n;
	const uint8_t *k = keys(&n);
	float w = 32 + 10 * n + 1;
	for (int i = 0; i < n; i++) {
		grow[i] += ((i == focus ? 1 : 0) - grow[i]) * 0.3f;
		w += 50 + 24 * grow[i];
	}
	float x = (1280 - w) / 2;
	ui_glass(x, 624, w, 78, 26);
	x += 16;
	for (int i = 0; i < n; i++) {
		if (i == n - 1) {
			ui_rect(x, 641, 1, 44, 0x90FFFFFF);
			x += 11;
		}
		const float s = 50 + 24 * grow[i], y = 688 - s, r = s * 0.27f;
		ui_shadow(x, y + 5, s, s, r, 12, 0x40042548);
		ui_round(x, y, s, s, r, top[k[i]], low[k[i]]);
		ui_border(x, y, s, s, r, 1, 0x50FFFFFF);
		ui_icon(go_icons[k[i]], x + s * 0.21f, y + s * 0.21f, s * 0.58f, WHITE);
		if (k[i] == open)
			ui_circle(x + s / 2, 695, 6, INK);
		if (i == focus && grow[i] > 0.6f) {
			const float lw = ui_width(UI_SMALLB, go_names[k[i]]) + 28;
			ui_shadow(x + s / 2 - lw / 2, y - 40, lw, 30, 14, 16, 0x50042548);
			ui_round(x + s / 2 - lw / 2, y - 42, lw, 30, 14, 0xF0FFFFFF, 0xE0EAF6FF);
			centered(x + s / 2, y - 36, UI_SMALLB, INK, 0, go_names[k[i]]);
		}
		x += s + 10;
	}
}

static void home_tahoe(void)
{
	static const char *const days[] = { "DOMINGO", "SEGUNDA", "TERÇA", "QUARTA", "QUINTA", "SEXTA", "SÁBADO" };
	static const char *const months[] = { "janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro",
		"outubro", "novembro", "dezembro" };
	wallpaper();
	menu_bar(NULL);
	char line[64];
	const struct tm *t = clock_tm();
	ui_glass(828, 70, 396, 153, 28);
	ui_text(850, 88, UI_SMALLB, 0xFFD6283F, 0, days[t->tm_wday % 7]);
	snprintf(line, sizeof line, "%d", t->tm_mday);
	ui_text(850, 105, UI_CLOCK, INK, 0, line);
	ui_text(850, 183, UI_SMALL, DIM, 0, months[t->tm_mon % 12]);
	ui_text(1202 - ui_width(UI_CLOCK, clock_text()), 108, UI_CLOCK, INK, 0, clock_text());

	const SystemStats *s = stats_now();
	ui_glass(828, 247, 396, 153, 28);
	ui_round(850, 267, 46, 46, 13, 0xFF6FD9FF, 0xFF1B9FE6);
	ui_icon(ICON_DATABASE, 859, 276, 28, WHITE);
	ui_text(910, 268, UI_BOLD, INK, 0, "HD do Xbox");
	const float total = s->disk_total_gb > 0 ? s->disk_total_gb : 1, used = s->disk_free_gb >= 0 ? 1 - s->disk_free_gb / total : 0;
	if (s->disk_free_gb >= 0)
		snprintf(line, sizeof line, "%.0f GB livres de %.0f GB", s->disk_free_gb, total);
	else
		snprintf(line, sizeof line, "Sem leitura do HD");
	ui_text(910, 292, UI_SMALL, DIM, 0, line);
	ui_round(850, 348, 352, 14, 7, 0x2A102438, 0x2A102438);
	ui_round(850, 348, 14 + 338 * used, 14, 7, 0xFF2F95FF, 0xFF0A6CF0);

	if (!shown_count) {
		ui_glass(56, 70, 748, 330, 32);
		nothing_here(430, 200);
	} else {
		const int n = shown[selected];
		ui_shadow(56, 90, 748, 330, 32, 60, 0x90042548);
		wide(n, 56, 70, 748, 330, 32);
		ui_ring(56, 70, 748, 330, 32, 0, 4, zone == Z_GAMES ? WHITE : 0x60FFFFFF);
		// sombra só na metade de baixo; começa transparente, então os cantos de cima não aparecem
		ui_round(56, 230, 748, 170, 32, 0x00000000, 0xC0000000);
		ui_text(84, 318, UI_TITLE, WHITE, 530, items[n].name);
		ui_text(84, 360, UI_BODY, 0xE0FFFFFF, 0, played(n));
		ui_round(664, 324, 118, 48, 24, WHITE, WHITE);
		ui_icon(ICON_PLAY, 684, 338, 19, INK);
		ui_text(708, 337, UI_BOLD, INK, 0, items[n].game ? "Jogar" : "Abrir");
		if (find(favs, fav_count, items[n].path) >= 0)
			ui_icon(ICON_STAR_FULL, 762, 90, 22, YELLOW);
		// os próximos da lista, dando a volta
		for (int k = -1; k < 7; k++) {
			if (k + 1 >= shown_count || (k < 0 && slide >= 0))
				continue;
			const float x = 56 + (k + slide) * 199;
			const int m = shown[((selected + 1 + k) % shown_count + shown_count) % shown_count];
			const float alpha = x < 56 ? 1 - (56 - x) / 199 : 1;
			if (x > 1280 || alpha <= 0.02f)
				continue;
			ui_clip(40, 400, 1240, 200);
			ui_shadow(x, 434, 173, 150, 16, 24, fade(0x55042548, alpha));
			tile(m, x, 424, 173, 150, 16, true);
			ui_noclip();
		}
	}
	dock(zone == Z_KEYS ? card : -1, GO_HOME);
	if (ON_GAME)
		hints((const Hint[]){ { "A", "Abrir" }, { "Y", "Detalhes" }, { "X", "Favoritar" } }, 3, NULL);
	else
		hints((const Hint[]){ { "A", "Abrir" }, { "START", "Menu" } }, 2, NULL);
}

// ---- SteamOS ----

// relógio, rede e foto no canto de cima
static void steam_corner(void)
{
	avatar(1194, 22, 38, 4);
	const float w = ui_width(UI_NAME, clock_text());
	ui_text(1176 - w, 28, UI_NAME, WHITE, 0, clock_text());
	ui_icon(ICON_WIFI, 1176 - w - 43, 28, 25, online(NULL) ? WHITE : 0x60FFFFFF);
}

// O início, a biblioteca e os programas no lugar do título.
static void steam_areas(void)
{
	float x = 48;
	for (int k = 0; k < AREAS; k++)
		if (area_shown(k))
			x += ui_text(x, 26, UI_HEAD, k == area_now() ? WHITE : 0x73FFFFFF, 0, areas[k].name) + 28;
	steam_corner();
}

// Os atalhos em fila: os primeiros com nome, os outros só com o ícone até receberem o foco. quiet: o fundo dos sem foco.
static void door_bar(float x, float y, float h, uint32_t quiet, float alpha)
{
	enum { NAMED = 4 };
	int n;
	const uint8_t *k = keys(&n);
	for (int i = 0; i < n; i++) {
		const bool lit = zone == Z_KEYS && card == i, named = i < NAMED || lit;
		const float w = named ? 48 + ui_width(UI_BOLD, go_names[k[i]]) + 16 : h + 4;
		const uint32_t fill = fade(lit ? WHITE : quiet, alpha), ink = fade(lit ? 0xFF0E141B : WHITE, alpha);
		ui_round(x, y, w, h, 5, fill, fill);
		ui_icon(go_icons[k[i]], named ? x + 16 : x + (w - 22) / 2, y + (h - 22) / 2, 22, ink);
		if (named)
			ui_text(x + 48, y + h / 2 - 11, UI_BOLD, ink, 0, go_names[k[i]]);
		x += w + 8;
	}
}

static void home_steam(void)
{
	const int n = shown_count ? shown[selected] : -1;
	scenery_blend(n, true);
	ui_gradient(0, 0, 1280, 180, 0x550E141B, 0x220E141B);
	ui_gradient(0, 180, 1280, 340, 0x220E141B, 0xFF0E141B);
	ui_rect(0, 520, 1280, 200, 0xFF0E141B);
	steam_areas();
	if (n < 0) {
		nothing_here(640, 260);
	} else {
		const float move = slide * 224;
		if (selected > 0)
			tile(shown[selected - 1], 48 - 224 + move, 96, 202, 276, 5, false);
		for (int k = 1; selected + k < shown_count && k < 5; k++) {
			const float x = 668 + (k - 1) * 224 + move;
			ui_shadow(x, 106, 202, 276, 5, 24, 0x90000000);
			tile(shown[selected + k], x, 96, 202, 276, 5, true);
		}
		ui_shadow(48, 106, 596, 300, 5, 50, 0xC0000000);
		ui_round(45, 81, 602, 306, 8, 0xFF0E141B, 0xFF0E141B);
		wide(n, 48, 84, 596, 300, 5);
		ui_ring(48, 84, 596, 300, 5, 3, 3, zone == Z_GAMES ? WHITE : 0x60FFFFFF);
		ui_text(48, 402, UI_HEAD, WHITE, 900, items[n].name);
		if (find(favs, fav_count, items[n].path) >= 0)
			ui_icon(ICON_STAR_FULL, 60 + ui_width(UI_HEAD, items[n].name), 407, 20, YELLOW);
		ui_icon(ICON_PLAY, 48, 439, 15, 0xFF59BF40);
		const int r = find(recents, recent_count, items[n].path);
		ui_text(71, 437, UI_TINY, DIM, 0, r == 0 ? "JOGADO POR ÚLTIMO" : r > 0 ? "JOGADO HÁ POUCO TEMPO" : items[n].game ? "PRONTO PARA JOGAR" : "PRONTO PARA ABRIR");
		shots(n, 48, 467, 202, 114, 16, 5, 5, "CAPTURAS DE TELA", UI_TINY);
	}
	door_bar(48, 620, 40, 0x1FFFFFFF, 1);
	if (zone == Z_KEYS || n < 0)
		hints((const Hint[]){ { "LB RB", "TROCAR DE ÁREA" }, { "A", "ABRIR" } }, 2, "MENU");
	else
		hints((const Hint[]){ { "LB RB", "TROCAR DE ÁREA" }, { "X", "FAVORITO" }, { "Y", "DETALHES" }, { "A", items[n].game ? "JOGAR" : "ABRIR" } }, 4, "MENU");
}

// ---- PS5 ----

static void ps5_blue(void)
{
	ui_rect(0, 0, 1280, 720, BG);
	ui_glow(960, 0, 900, 600, skin[0] ? shade(ACCENT, 0.5f) : 0xFF1C3A72);
	ui_glow(128, 720, 700, 500, skin[0] ? shade(ACCENT, 0.32f) : 0xFF14264C);
}

static void ps5_areas(void)
{
	float x = 64;
	for (int k = 0; k < AREAS; k++)
		if (area_shown(k))
			x += ui_text(x, 34, UI_NAME, k == area_now() ? WHITE : 0x99FFFFFF, 0, areas[k].name) + 28;
	right_text(1216, 34, UI_NAME, WHITE, clock_text());
}

// a Loja e a Comunidade, que ficam paradas no começo da fileira
static void ps5_doors(void)
{
	static const uint32_t top[] = { 0xFF3D8BFF, 0xFF7C6BFF }, low[] = { 0xFF1247B8, 0xFF3A2AB0 };
	for (int i = 0; i < 2; i++) {
		const float x = 64 + i * 90;
		ui_round(x, 92, 78, 78, 15, top[i], low[i]);
		ui_icon(i ? ICON_USERS : ICON_BAG, x + 20, 112, 38, WHITE);
		if (zone == Z_DOORS && card == i)
			ui_ring(x, 92, 78, 78, 15, 3, 3, WHITE);
	}
}

static void home_ps5(void)
{
	enum { ROW = 262 }; // onde fica o jogo escolhido
	const bool door = zone == Z_DOORS, library = !door && selected >= shown_count;
	const int n = door || library ? -1 : shown[selected];
	if (n >= 0) {
		scenery_blend(n, false);
		ui_gradient(0, 0, 1280, 270, 0xB0000000, 0x00000000);
		ui_gradient(0, 360, 1280, 360, 0x00000000, 0xDD000000);
		ui_hgradient(0, 0, 768, 720, 0x99000000, 0x00000000);
	} else {
		ps5_blue();
	}
	ps5_areas();
	int total;
	const uint8_t *k = keys(&total);
	for (int i = 0; i < total; i++) {
		const float cx = 776 + i * 56;
		const bool lit = zone == Z_KEYS && card == i;
		if (lit) {
			ui_circle(cx, 48, 46, WHITE);
			centered(cx, 76, UI_SMALL, WHITE, 0, go_names[k[i]]);
		}
		ui_icon(go_icons[k[i]], cx - 13, 35, 26, lit ? 0xFF000000 : WHITE);
	}

	const float move = slide * 90;
	ps5_doors();
	ui_clip(ROW - 12, 80, 1280, 160);
	for (int i = selected - 1; i <= shown_count; i++) {
		if (i < 0 || i == selected)
			continue;
		const float x = (i < selected ? ROW - 90 : ROW + 134 + (i - selected - 1) * 90) + move;
		if (x > 1280)
			break;
		if (i == shown_count) {
			ui_round(x, 92, 78, 78, 15, 0x2EFFFFFF, 0x2EFFFFFF);
			ui_icon(ICON_GRID, x + 21, 113, 36, WHITE);
		} else {
			tile(shown[i], x, 92, 78, 78, 15, false);
		}
	}
	ui_noclip();
	ui_shadow(ROW, 104, 116, 116, 22, 34, 0xA0000000);
	if (selected >= shown_count) {
		ui_round(ROW + 5, 97, 106, 106, 17, 0x40FFFFFF, 0x40FFFFFF);
		ui_icon(ICON_GRID, ROW + 32, 124, 52, WHITE);
	} else {
		tile(shown[selected], ROW + 5, 97, 106, 106, 17, false);
	}
	if (!door)
		ui_ring(ROW, 92, 116, 116, 22, 0, 3, zone == Z_GAMES ? WHITE : 0x70FFFFFF);
	ui_text(door ? 64 : ROW + 136, 180, UI_NAME, WHITE, door ? 190 : 700, door ? card ? "Comunidade" : "Loja" : library ? "Biblioteca de jogos" : items[n].name);
	if (door) {
		ui_text(64, 466, UI_HUGE, WHITE, 0, card ? "Comunidade" : "Loja");
		ui_text(66, 547, UI_BODY, 0xC0FFFFFF, 0, card ? "Amigos, chat, salas e jogo online" : "Ports, emuladores e temas para baixar");
		ui_round(64, 596, 286, 62, 31, WHITE, WHITE);
		centered(207, 613, UI_NAME, 0xFF000000, 0, "Abrir");
	} else if (library) {
		ui_text(64, 478, UI_HUGE, WHITE, 0, "Biblioteca");
		char line[64];
		snprintf(line, sizeof line, "%d jogos e %d programas", tab_count(ALL_GAMES), tab_count(PROGRAMS));
		ui_text(66, 560, UI_BODY, 0xC0FFFFFF, 0, line);
	} else {
		ui_text(64, 466, UI_HUGE, WHITE, 1100, items[n].name);
		char line[96];
		snprintf(line, sizeof line, "%s  •  %s", played(n), place(n));
		ui_text(66, 547, UI_BODY, 0xC0FFFFFF, 0, line);
		const int at = zone == Z_PLAY ? card : -1;
		ui_round(64, 596, 286, 62, 31, WHITE, WHITE);
		centered(207, 613, UI_NAME, 0xFF000000, 0, items[n].game ? "Jogar" : "Abrir");
		if (at == 0)
			ui_ring(64, 596, 286, 62, 31, 3, 3, WHITE);
		const bool star = find(favs, fav_count, items[n].path) >= 0;
		for (int i = 1; i < 3; i++) {
			const float cx = 319 + i * 78;
			ui_circle(cx, 627, 62, at == i ? WHITE : 0x33FFFFFF);
			ui_icon(i == 1 ? ICON_DOTS : star ? ICON_STAR_FULL : ICON_STAR, cx - 14, 613, 28,
				i == 2 && star ? YELLOW : at == i ? 0xFF000000 : WHITE);
		}
	}
}

// ---- Xbox Series ----

static void home_xbox(void)
{
	const int n = shown_count ? shown[selected] : -1;
	scenery_blend(n, false);
	ui_hgradient(0, 0, 704, 720, 0xCC000000, 0x00000000);
	ui_gradient(0, 0, 1280, 145, 0x99000000, 0x00000000);
	ui_gradient(0, 145, 1280, 100, 0x00000000, 0x33000000);
	ui_gradient(0, 245, 1280, 230, 0x330C0C0C, 0xE80C0C0C);
	ui_gradient(0, 475, 1280, 120, 0xE80C0C0C, 0xFF0C0C0C);
	ui_rect(0, 595, 1280, 125, 0xFF0C0C0C);
	avatar(56, 30, 52, 26);
	ui_text(122, 34, UI_BOLD, WHITE, 220, signed_name[0] ? signed_name : "Jogador");
	ui_text(122, 58, UI_SMALL, 0xB0FFFFFF, 0, "Nossa Dash");
	const float cw = ui_width(UI_NAME, clock_text());
	ui_text(1224 - cw, 43, UI_NAME, WHITE, 0, clock_text());
	ui_icon(ICON_WIFI, 1224 - cw - 41, 43, 25, online(NULL) ? WHITE : 0x60FFFFFF);
	int total;
	const uint8_t *k = keys(&total);
	for (int i = 0; i < total; i++) {
		const float cx = 640 + (i - (total - 1) / 2.0f) * 60;
		const bool lit = zone == Z_KEYS && card == i;
		ui_circle(cx, 56, 50, lit ? WHITE : 0x8C000000);
		ui_icon(go_icons[k[i]], cx - 12.5f, 43.5f, 25, lit ? 0xFF101010 : WHITE);
		if (lit)
			centered(cx, 88, UI_SMALLB, WHITE, 0, go_names[k[i]]);
	}
	// a Loja e a Comunidade, dois cartões no fim da fileira de baixo
	static const uint32_t top[] = { 0xFF1A9A1A, 0xFF3D4DB8 }, low[] = { 0xFF0B5A0B, 0xFF1C2466 };
	for (int i = 0; i < 2; i++) {
		const float x = 784 + i * 226;
		ui_shadow(x, 580, 214, 124, 9, 20, 0x80000000);
		ui_round(x, 572, 214, 124, 9, skin[0] && !i ? ACCENT : top[i], skin[0] && !i ? shade(ACCENT, 0.5f) : low[i]);
		ui_icon(i ? ICON_USERS : ICON_BAG, x + 18, 588, 42, WHITE);
		ui_text(x + 18, 640, UI_BOLD, WHITE, 180, i ? "Comunidade" : "Loja");
		ui_text(x + 18, 664, UI_SMALL, 0xD0FFFFFF, 184, i ? "Amigos, chat e salas" : "Ports, temas e mais");
		if (zone == Z_DOORS && card == i)
			ui_ring(x, 572, 214, 124, 9, 3, 4, WHITE);
	}
	if (n < 0) {
		nothing_here(640, 340);
		return;
	}
	const bool lit = zone == Z_GAMES;
	ui_text(56, 232, UI_TITLE, WHITE, 900, items[n].name);
	ui_text(57, 275, UI_BODY, 0xC0FFFFFF, 0, played(n));
	const float move = slide * 184;
	if (selected > 0)
		tile(shown[selected - 1], 56 - 184 + move, 326, 168, 168, 9, false);
	for (int i = 1; selected + i < shown_count && i < 8; i++) {
		const float x = 272 + (i - 1) * 184 + move;
		ui_shadow(x, 334, 168, 168, 9, 20, 0x80000000);
		tile(shown[selected + i], x, 326, 168, 168, 9, true);
	}
	ui_shadow(56, 326, 200, 200, 9, 40, 0xE0000000);
	ui_round(53, 307, 206, 206, 12, 0xFF0C0C0C, 0xFF0C0C0C);
	tile(n, 56, 310, 200, 200, 9, true);
	ui_ring(56, 310, 200, 200, 9, 3, 4, lit ? WHITE : 0x60FFFFFF);
	shots(n, 56, 540, 220, 124, 17, 3, 9, "Capturas de tela", UI_BOLD);
}

// ---- Switch 2 ----

static void home_switch(void)
{
	static const uint32_t colours[GOES] = { [GO_SHOP] = 0xFFE60012, [GO_COMMUNITY] = 0xFF1E88E5, [GO_LIBRARY] = 0xFFD8480A, [GO_FAVORITES] = 0xFFF5A300,
		[GO_PROGRAMS] = 0xFF0E9A88, [GO_DISC] = 0xFF7A4FE0, [GO_FILES] = 0xFF1E88E5, [GO_NET] = 0xFF1FA85A, [GO_PADS] = 0xFF00A5C8, [GO_WHO] = 0xFFD6428A,
		[GO_SETTINGS] = 0xFF6D7075, [GO_POWER] = 0xFF6D7075 };
	ui_rect(0, 0, 1280, 720, BG);
	avatar(56, 32, 54, 27);
	ui_icon(ICON_WIFI, 1196, 45, 28, online(NULL) ? TEXT : 0x602D2D30);
	right_text(1178, 45, UI_NAME, TEXT, clock_text());
	if (!shown_count)
		nothing_here(640, 270);
	const bool games = zone == Z_GAMES;
	const float move = slide * 292;
	for (int i = selected - 1; i < shown_count; i++) {
		if (i < 0 || i == selected)
			continue;
		const float x = 76 + (i - selected) * 292 + move;
		if (x > 1280)
			break;
		ui_shadow(x, 184, 268, 268, 30, 16, 0x24000000);
		tile(shown[i], x, 178, 268, 268, 30, true);
	}
	if (shown_count) {
		const int n = shown[selected];
		if (games)
			ui_text(74, 128, UI_HEAD, ACCENT, 1000, items[n].name);
		if (games)
			ui_round(72, 174, 276, 276, 34, BG, BG);
		tile(n, 76, 178, 268, 268, 30, true);
		if (games)
			ui_ring(76, 178, 268, 268, 30, 4, 5, ACCENT);
	}
	int total;
	const uint8_t *k = keys(&total);
	const float w = 40 + total * 64 + (total - 1) * 18, x0 = (1280 - w) / 2;
	ui_shadow(x0, 516, w, 100, 50, 20, 0x24000000);
	ui_round(x0, 510, w, 100, 50, WHITE, WHITE);
	for (int i = 0; i < total; i++) {
		const float cx = x0 + 52 + i * 82;
		const bool lit = zone == Z_KEYS && card == i;
		ui_circle(cx, 560, 64, 0xFFF0F0F2);
		ui_icon(go_icons[k[i]], cx - 17.5f, 542.5f, 35, colours[k[i]]);
		if (lit) {
			ui_ring(cx - 32, 528, 64, 64, 32, 2, 4, ACCENT);
			centered(cx, 621, UI_BODY, ACCENT, 0, go_names[k[i]]);
		}
	}
	if (ON_GAME)
		hints((const Hint[]){ { "LB RB", "Trocar de área" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "A", "Iniciar" } }, 4, NULL);
	else
		hints((const Hint[]){ { "LB RB", "Trocar de área" }, { "START", "Menu" }, { "A", "Abrir" } }, 3, NULL);
}

// ---- grade da biblioteca de cada estilo ----

typedef struct {
	int columns;
	float x, y, dx, dy, w, h, radius;
	float top, bottom; // área visível
} Grid;

static const Grid grids[THEMES] = {
	{ 5, 355, 136, 171, 232, 148, 203, 16, 124, 590 },
	{ 6, 48, 142, 201, 266, 179, 246, 5, 128, 670 },
	{ 5, 64, 160, 236, 250, 204, 204, 18, 146, 654 },
	{ 4, 340, 96, 222, 286, 200, 200, 9, 84, 660 },
	{ 5, 76, 138, 232, 270, 200, 200, 24, 112, 656 },
	{ 7, 0, 88, 183, 222, 183, 222, 0, 88, 670 },
	{ .columns = 2 }, // corre para o lado, em duas fileiras
	{ .columns = 8 },
	{ .columns = 8 },
};

#include "catalog.inc"

// de blocks.inc, panels.inc e shelf.inc, que vêm depois da comunidade
static void details_plain(int n);
static void home_blocks(void);
static void library_blocks(void);
static void details_blocks(int n);
static void home_panels(void);
static void library_panels(void);
static void details_panels(int n);
static void home_shelf(void);
static void library_shelf(void);
static void details_shelf(int n, bool from_library);

static void draw_details(bool from_library)
{
	if (selected >= shown_count)
		return;
	still++;
	const int n = shown[selected];
	if (STYLE == STYLE_BLOCKS)
		details_blocks(n);
	else if (STYLE == STYLE_PANELS)
		details_panels(n);
	else if (STYLE == STYLE_SHELF)
		details_shelf(n, from_library);
	else if (STYLE == STYLE_STEAM || STYLE == STYLE_CATALOG)
		details_catalog(n, from_library);
	else
		details_plain(n);
}

static void draw_home(void)
{
	still++;
	if (STYLE != STYLE_BLOCKS && !PAGED)
		fix_zone();
	if (STYLE == STYLE_TAHOE)
		home_tahoe();
	else if (STYLE == STYLE_STEAM)
		home_steam();
	else if (STYLE == STYLE_PS5)
		home_ps5();
	else if (STYLE == STYLE_XBOX)
		home_xbox();
	else if (STYLE == STYLE_CATALOG)
		home_catalog();
	else if (STYLE == STYLE_BLOCKS)
		home_blocks();
	else if (STYLE == STYLE_PANELS)
		home_panels();
	else if (STYLE == STYLE_SHELF)
		home_shelf();
	else
		home_switch();
}

// ---- biblioteca ----

// janela de vidro com a lista do lado; devolve o y da primeira linha da lista
static float window(const char *app, int open)
{
	wallpaper();
	menu_bar(app);
	ui_glass(56, 62, 1168, 536, 30);
	ui_round(68, 74, 248, 512, 22, 0x66FFFFFF, 0x66FFFFFF);
	ui_border(68, 74, 248, 512, 22, 1, 0x90FFFFFF);
	ui_circle(98, 98, 13, 0xFFFF5F57);
	ui_circle(119, 98, 13, 0xFFFEBC2E);
	ui_circle(140, 98, 13, 0xFF28C840);
	dock(-1, open);
	return 121;
}

static void side_row(float y, UiIcon icon, const char *name, const char *number, bool on, bool active)
{
	if (on)
		ui_round(80, y, 224, 40, 12, active ? 0xFF0A78FF : 0x380A78FF, active ? 0xFF0A78FF : 0x380A78FF);
	const uint32_t colour = on && active ? WHITE : INK;
	ui_icon(icon, 92, y + 9, 22, on && active ? WHITE : 0xFF0A6CF0);
	ui_text(125, y + 9, UI_BODY, colour, 170, name);
	if (number)
		right_text(292, y + 11, UI_SMALL, fade(colour, 0.65f), number);
}

static void draw_library(void)
{
	if (STYLE == STYLE_CATALOG) {
		library_catalog();
		return;
	}
	if (STYLE == STYLE_BLOCKS) {
		library_blocks();
		return;
	}
	if (STYLE == STYLE_PANELS) {
		library_panels();
		return;
	}
	if (STYLE == STYLE_SHELF) {
		library_shelf();
		return;
	}
	static float scroll;
	const Grid *g = &grids[theme];
	const bool programs = tab == PROGRAMS;
	const char *const title = programs ? "Programas" : lists[list_now()].name;
	still++;

	if (STYLE == STYLE_TAHOE) {
		float y = window(NULL, programs ? GO_PROGRAMS : GO_LIBRARY);
		char number[8];
		if (programs) {
			snprintf(number, sizeof number, "%d", shown_count);
			side_row(y, ICON_APPS, "Todos", number, true, false);
		}
		for (int k = 0; k < LISTS && !programs; k++) {
			if (!list_shown(k))
				continue;
			snprintf(number, sizeof number, "%d", tab_size(lists[k].tab));
			side_row(y, lists[k].icon, lists[k].name, number, lists[k].tab == tab, on_lists);
			y += 42;
		}
		ui_text(342, 86, UI_HEAD, INK, 0, programs ? title : lists[list_now()].tab == ALL_GAMES ? "Todos os jogos" : title);
	} else if (STYLE == STYLE_STEAM) {
		ui_rect(0, 0, 1280, 720, BG);
		steam_areas();
		if (!programs)
			list_row(&(ListLook){ 40, 20, 4, 20, UI_BOLD, WHITE, DIM, 0x26FFFFFF, WHITE, 0xFF0E141B, false }, 48 - 20, 78);
	} else if (STYLE == STYLE_PS5) {
		ps5_blue();
		ps5_areas();
		if (!programs)
			list_row(&(ListLook){ 40, 20, 4, 20, UI_BODY, WHITE, 0x99FFFFFF, 0x2EFFFFFF, WHITE, 0xFF000000, false }, 64 - 20, 90);
	} else if (STYLE == STYLE_XBOX) {
		ui_rect(0, 0, 1280, 720, BG);
		ui_rect(0, 0, 300, 720, PANEL);
		ui_text(40, 34, UI_HEAD, WHITE, 0, programs ? "Programas" : "Biblioteca");
		float y = 87;
		for (int k = 0; k < LISTS; k++) {
			if (programs ? k : !list_shown(k))
				continue;
			char number[8];
			const bool open = programs || lists[k].tab == tab;
			const uint32_t colour = open ? WHITE : DIM;
			snprintf(number, sizeof number, "%d", programs ? shown_count : tab_size(lists[k].tab));
			if (open)
				ui_round(24, y, 252, 52, 8, 0x1FFFFFFF, 0x1FFFFFFF);
			if (open && on_lists)
				ui_ring(24, y, 252, 52, 8, 0, 3, WHITE);
			ui_icon(programs ? ICON_APPS : lists[k].icon, 40, y + 14, 24, colour);
			ui_text(78, y + 15, open ? UI_BOLD : UI_BODY, colour, 0, lists[k].name);
			right_text(260, y + 17, UI_SMALL, 0x80FFFFFF, number);
			y += 52;
		}
		const float w = ui_text(340, 34, UI_HEAD, WHITE, 0, title);
		ui_text(354 + w, 41, UI_BODY, 0x80FFFFFF, 0, tab == RECENTS ? "Mais novos primeiro" : tab == RANKED ? "Do mais aberto ao menos" : reverse_order ? "Z a A" : "A a Z");
		right_text(1224, 36, UI_NAME, WHITE, clock_text());
	} else {
		ui_rect(0, 0, 1280, 720, BG);
		ui_icon(programs ? ICON_APPS : ICON_GRID, 56, 30, 32, 0xFFE60012);
		ui_text(102, 31, UI_HEAD, TEXT, 0, programs ? "Programas" : "Biblioteca");
		ui_rect(56, 80, 1168, 1.5f, LINE);
		if (!programs)
			list_row(&(ListLook){ 38, 16, 4, 19, UI_SMALLB, TEXT, DIM, 0x1F2D2D30, ACCENT, WHITE, false }, -1224, 28);
	}

	if (!shown_count)
		nothing_here(STYLE == STYLE_TAHOE || STYLE == STYLE_XBOX ? 770 : 640, 300);
	const int row = selected / g->columns, rows = (shown_count + g->columns - 1) / g->columns;
	// a linha escolhida fica sempre inteira na tela
	const float seen = g->bottom - g->y - 20;
	float want = scroll;
	if (row * g->dy < want)
		want = row * g->dy;
	if ((row + 1) * g->dy - want > seen + (g->dy - g->h) * 0.5f)
		want = (row + 1) * g->dy - seen;
	const float most = rows * g->dy - seen;
	want = want > most ? most : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.35f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;

	ui_clip(0, g->top, 1280, g->bottom - g->top);
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < shown_count; i++) {
			const bool lit = i == selected && !on_lists;
			// o escolhido por último, por cima dos vizinhos
			if (lit != (pass == 1))
				continue;
			const float x = g->x + i % g->columns * g->dx, y = g->y + i / g->columns * g->dy - scroll;
			if (y + g->dy < g->top || y > g->bottom)
				continue;
			const char *name = items[shown[i]].name;
			const float mid = x + g->w / 2, under = y + g->h;
			if (STYLE == STYLE_TAHOE) {
				ui_shadow(x, y + 10, g->w, g->h, 16, 24, 0x55042548);
				tile(shown[i], x, y, g->w, g->h, g->radius, true);
				if (lit) {
					ui_ring(x, y, g->w, g->h, g->radius, 0, 4, 0xFF0A78FF);
					float w = ui_width(UI_SMALL, name);
					w = w > 152 ? 152 : w;
					ui_round(mid - w / 2 - 9, under + 7, w + 18, 22, 9, 0xFF0A78FF, 0xFF0A78FF);
				}
				centered(mid, under + 9, UI_SMALL, lit ? WHITE : INK, 152, name);
			} else if (STYLE == STYLE_STEAM) {
				if (lit) {
					ui_shadow(x, y + 12, g->w, g->h, 5, 40, 0xFF000000);
					ui_round(x - 6, y - 7, g->w + 12, g->h + 14, 8, BG, BG);
					tile(shown[i], x - 3, y - 4, g->w + 6, g->h + 8, 5, true);
					ui_ring(x - 3, y - 4, g->w + 6, g->h + 8, 5, 3, 3, WHITE);
				} else {
					tile(shown[i], x, y, g->w, g->h, 5, true);
				}
			} else if (STYLE == STYLE_PS5) {
				if (lit)
					ui_shadow(x, y + 14, g->w, g->h, 18, 40, 0xFF000000);
				tile(shown[i], x, y, g->w, g->h, g->radius, true);
				if (lit)
					ui_ring(x, y, g->w, g->h, g->radius, 4, 3, WHITE);
				ui_text(x, under + 14, UI_BODY, lit ? WHITE : DIM, g->w, name);
			} else if (STYLE == STYLE_XBOX) {
				tile(shown[i], x, y, g->w, g->h, g->radius, true);
				if (lit)
					ui_ring(x, y, g->w, g->h, g->radius, 3, 4, WHITE);
				ui_text(x, under + 14, lit ? UI_BOLD : UI_BODY, lit ? WHITE : DIM, g->w, name);
			} else {
				ui_shadow(x, y + 5, g->w, g->h, 24, 14, 0x20000000);
				tile(shown[i], x, y, g->w, g->h, g->radius, true);
				if (lit)
					ui_ring(x, y, g->w, g->h, g->radius, 4, 5, ACCENT);
				centered(mid, under + 14, lit ? UI_BOLD : UI_BODY, lit ? ACCENT : TEXT, g->w, name);
			}
		}
	ui_noclip();
	// barra de rolagem fina quando há mais linhas
	if (most > 1) {
		const float h = seen, bar = h * seen / (rows * g->dy), x = STYLE == STYLE_TAHOE ? 1212 : 1258;
		ui_round(x, g->y + (h - bar) * (scroll / most), 5, bar, 2.5f, fade(TEXT, 0.4f), fade(TEXT, 0.4f));
	}
	if (STYLE == STYLE_STEAM)
		hints((const Hint[]){ { "LB RB", "TROCAR DE ÁREA" }, { "X", "FAVORITO" }, { "Y", "DETALHES" }, { "B", "VOLTAR" }, { "A", "ABRIR" } }, 5, "OPÇÕES");
	else if (STYLE == STYLE_TAHOE)
		hints((const Hint[]){ { "A", "Abrir" }, { "Y", "Detalhes" }, { "B", "Voltar" } }, 3, NULL);
	else if (STYLE == STYLE_SWITCH)
		hints((const Hint[]){ { "LB RB", "Trocar de área" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "B", "Voltar" }, { "A", "Iniciar" } }, 5, NULL);
	else
		hints((const Hint[]){ { "LB RB", "Trocar de área" }, { "A", "Abrir" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "B", "Voltar" } }, 5, NULL);
}

// ---- detalhes no Tahoe, no PS5, no Xbox Series e no Switch 2 ----

typedef struct {
	float x, y, w, h, step, radius; // a lista do que fazer
	float shots_x, shots_y, shot_w, shot_h, shot_gap;
	int columns, shots;
	uint32_t ink, lit, lit_ink;
	bool ring;
} DetailLook;

static void details_plain(int n)
{
	static const DetailLook looks[] = {
		[STYLE_TAHOE] = { 776, 92, 424, 52, 60, 14, 84, 474, 150, 84, 14, 4, 4, INK, 0xFF0A78FF, WHITE, false },
		[STYLE_PS5] = { 64, 268, 380, 52, 58, 26, 572, 268, 316, 178, 16, 2, 4, WHITE, WHITE, 0xFF000000, false },
		[STYLE_XBOX] = { 56, 268, 380, 52, 58, 8, 572, 268, 318, 179, 16, 2, 4, WHITE, 0x1FFFFFFF, WHITE, true },
		[STYLE_SWITCH] = { 56, 214, 400, 60, 70, 12, 520, 540, 164, 92, 13, 4, 4, 0xFF2D2D30, WHITE, 0xFF2D2D30, true },
	};
	const DetailLook *l = &looks[STYLE];
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	char line[128];
	const int rank = rank_of(n);
	snprintf(line, sizeof line, rank ? "%s  •  %s  •  Nº %d entre os mais abertos" : "%s  •  %s", played(n), place(n), rank);
	if (STYLE == STYLE_TAHOE) {
		wallpaper();
		menu_bar(NULL);
		ui_glass(56, 62, 1168, 536, 30);
		ui_round(752, 74, 460, 512, 22, 0x66FFFFFF, 0x66FFFFFF);
		ui_border(752, 74, 460, 512, 22, 1, 0x90FFFFFF);
		wide(n, 72, 78, 664, 300, 20);
		ui_text(84, 392, UI_TITLE, INK, 640, items[n].name);
		ui_text(84, 434, UI_BODY, DIM, 640, line);
		dock(-1, -1);
	} else if (STYLE == STYLE_SWITCH) {
		ui_rect(0, 0, 1280, 720, BG);
		ui_text(56, 40, UI_TITLE, TEXT, 1168, items[n].name);
		ui_text(56, 86, UI_BODY, DIM, 1168, line);
		ui_rect(56, 124, 1168, 1.5f, LINE);
		ui_shadow(520, 156, 704, 364, 24, 18, 0x30000000);
		wide(n, 520, 148, 704, 364, 24);
	} else {
		scenery_blend(n, false);
		const uint32_t dark = STYLE == STYLE_PS5 ? 0x05070D : 0x0C0C0C;
		ui_hgradient(0, 0, 1280, 720, 0xE0000000 | dark, 0x60000000 | dark);
		ui_gradient(0, 260, 1280, 460, dark, 0xD0000000 | dark);
		ui_text(l->x, 104, UI_HUGE, WHITE, 1150, items[n].name);
		ui_text(l->x + 2, 190, UI_BODY, 0xD0FFFFFF, 1150, line);
		right_text(1216, 34, UI_NAME, WHITE, clock_text());
	}
	for (int i = 0; i < DETAIL_ITEMS; i++) {
		const float y = l->y + i * l->step;
		const bool lit = i == detail_sel;
		const uint32_t ink = lit ? l->lit_ink : l->ink;
		if (lit) {
			ui_round(l->x, y, l->w, l->h, l->radius, l->lit, l->lit);
			if (l->ring)
				ui_ring(l->x, y, l->w, l->h, l->radius, 0, 4, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
		}
		ui_icon(i == DETAIL_STAR && star ? ICON_STAR_FULL : detail_icons[i], l->x + 20, y + l->h / 2 - 12, 24, ink);
		ui_text(l->x + 60, y + l->h / 2 - 11, UI_BOLD, ink, l->w - 80, detail_name(n, i));
	}
	int at = 0;
	for (int i = 0; i < SHOTS && at < l->shots && still >= 8; i++) {
		const Cover *c = shot_get(items[n].path, i);
		if (!c)
			continue;
		const float alpha = (still - 8) / 14.0f, x = l->shots_x + at % l->columns * (l->shot_w + l->shot_gap), y = l->shots_y + at / l->columns * (l->shot_h + l->shot_gap);
		at++;
		ui_shadow(x, y + 6, l->shot_w, l->shot_h, 10, 18, fade(0x60000000, alpha));
		fill_image(&c->texture, (float)c->width / c->height, false, x, y, l->shot_w, l->shot_h, 10, fade(WHITE, alpha));
	}
	hints((const Hint[]){ { "A", "Escolher" }, { "X", "Favorito" }, { "B", "Voltar" } }, 3, NULL);
}
