// Loja de temas: os estilos da Nossa Dash e os temas da comunidade, na cara do estilo em uso. Incluído por main.c.
// À esquerda o que já está instalado; à direita o destaque e a fila de capas.

typedef struct {
	int style;        // o estilo, ou o de base de um tema da comunidade
	const Look *look; // NULL para os estilos da dash
	bool have;        // instalado
	bool newer;       // instalado, mas a loja tem outra versão
} StoreItem;

static const struct {
	int style;
	const char *about;
} store_styles[] = {
	{ STYLE_CATALOG, "Um jogo em destaque e fileiras com os seus mais abertos." },
	{ STYLE_BLOCKS, "Os blocos e as abas da última dash oficial, redesenhados." },
	{ STYLE_PANELS, "Cada jogo é um painel alto que abre quando você passa por ele." },
	{ STYLE_SHELF, "Seus jogos viram caixas numa prateleira, e o disco sai da caixa." },
	{ STYLE_STEAM, "O último jogo em destaque e os prints dele logo abaixo." },
	{ STYLE_TAHOE, "Vidro, papel de parede azul e uma doca de atalhos embaixo." },
	{ STYLE_PS5, "A arte do jogo ocupa a tela, com os outros numa fila em cima." },
	{ STYLE_XBOX, "Capas em fila, atalhos redondos em cima e os prints embaixo." },
	{ STYLE_SWITCH, "Claro e simples, com capas grandes e cantos redondos." },
};
enum { STORE_STYLES = sizeof store_styles / sizeof store_styles[0], STORE_MAX = STORE_STYLES + 2 * LOOKS_MAX };
_Static_assert((int)STORE_STYLES == (int)THEMES, "todo estilo precisa aparecer na loja");

enum { ST_ALL, ST_OURS, ST_PEOPLE, STORE_TABS };
static const char *const store_tabs[STORE_TABS] = { "Tudo", "Nossa Dash", "Comunidade" };

static StoreItem store[STORE_MAX];
static int store_count, store_tab, store_sel;
static bool store_open;     // a página de detalhes do escolhido
static bool store_asking;   // confirmando antes de remover
static bool store_then_use; // usar assim que terminar de instalar
static char store_wanted[32]; // o tema da comunidade que está sendo instalado

// Experimentando: a tela inicial com o tema, sem guardar nada. before_*: o que estava em uso.
static bool trying;
static StoreItem trial;
static Look trial_look; // cópia: a lista pode mudar enquanto a pessoa olha
static int before_style;
static char before_skin[32];

// ---- o que há ----

static bool same_look(const Look *a, const Look *b)
{
	return a->base == b->base && !strcmp(a->paper.hash, b->paper.hash) && !memcmp(a->colours, b->colours, sizeof a->colours);
}

static int store_list(int which, StoreItem *out)
{
	int n = 0;
	for (int i = 0; i < STORE_STYLES && which != ST_PEOPLE; i++)
		out[n++] = (StoreItem){ .style = store_styles[i].style, .have = owns(store_styles[i].style) };
	const Look *there, *mine;
	const int listed_now = looks_listed(&there), have = looks_installed(&mine);
	for (int i = 0; i < listed_now && which != ST_OURS; i++) {
		const Look *own = looks_find(there[i].id);
		out[n++] = (StoreItem){ .style = there[i].base, .look = &there[i], .have = own, .newer = own && !same_look(own, &there[i]) };
	}
	// os instalados que saíram da lista continuam aqui, para poder remover
	for (int i = 0; i < have && which != ST_OURS; i++) {
		bool twice = false;
		for (int k = 0; k < listed_now; k++)
			twice |= !strcmp(there[k].id, mine[i].id);
		if (!twice)
			out[n++] = (StoreItem){ .style = mine[i].base, .look = &mine[i], .have = true };
	}
	return n;
}

static void store_fill(void)
{
	store_count = store_list(store_tab, store);
	if (store_sel >= store_count)
		store_sel = store_count ? store_count - 1 : 0;
}

static const char *store_name(const StoreItem *s) { return s->look ? s->look->name : themes[s->style].name; }

static bool store_same(const StoreItem *a, const StoreItem *b)
{
	return a->look && b->look ? !strcmp(a->look->id, b->look->id) : !a->look && !b->look && a->style == b->style;
}

static bool store_in_use(const StoreItem *s)
{
	return s->look ? !strcmp(s->look->id, skin) : !skin[0] && s->style == theme;
}

static bool store_loading(const StoreItem *s) { return s->look && !strcmp(s->look->id, looks_installing()); }
static bool store_fixed(const StoreItem *s) { return !s->look && BUILT_IN >> s->style & 1; }

static const char *store_about(const StoreItem *s)
{
	if (s->look)
		return s->look->about;
	for (int i = 0; i < STORE_STYLES; i++)
		if (store_styles[i].style == s->style)
			return store_styles[i].about;
	return "";
}

// A arte do tema: a prévia dele, senão o papel de parede, senão a do estilo de base. tall: para uma capa em pé.
static const Cover *store_art(const StoreItem *s, bool tall)
{
	const Cover *c = NULL;
	if (s->look && looks_preview(s->look)[0])
		c = banner_get(looks_preview(s->look));
	if (!c && s->look && s->have && looks_paper(s->look)[0])
		c = banner_get(looks_paper(s->look));
	return c ? c : look_get(s->style, tall);
}

static const char *store_verb(const StoreItem *s)
{
	return store_loading(s) ? "Baixando" : s->newer ? "Atualizar" : store_in_use(s) ? "Em uso" : s->have ? "Usar" : s->look ? "Baixar" : "Instalar";
}

static UiIcon store_icon(const StoreItem *s)
{
	return store_loading(s) || !s->have ? ICON_DOWNLOAD : s->newer ? ICON_REFRESH : ICON_CHECK;
}

static unsigned store_kb(const Look *l)
{
	return (unsigned)((l->paper.size + l->preview.size + 1023) / 1024);
}

static void store_status(const StoreItem *s, char *out, size_t size)
{
	if (store_in_use(s))
		snprintf(out, size, "É o que você está vendo agora");
	else if (s->newer)
		snprintf(out, size, "Tem uma versão nova");
	else if (s->have)
		snprintf(out, size, "Pronto para usar");
	else if (!s->look)
		snprintf(out, size, "Já vem na dash, instala na hora");
	else if (store_kb(s->look))
		snprintf(out, size, "%u KB, feito por %s", store_kb(s->look), s->look->author);
	else
		snprintf(out, size, "Feito por %s", s->look->author);
}

// ---- medidas de cada família de estilos ----

typedef struct {
	float x, w, side, gap, y, hero, row, cover_w, cover_h, cover_gap;
	float r_hero, r_panel, r_cover, r_thumb, button, r_button, pad;
} StoreShape;

enum { SHAPE_CATALOG, SHAPE_PANELS, SHAPE_BLOCKS };
static const StoreShape store_shapes[] = {
	{ 48, 1184, 232, 20, 88, 322, 460, 144, 192, 12, 5, 5, 4, 3, 48, 4, 28 },
	{ 32, 1216, 244, 12, 90, 334, 436, 159, 212, 12, 28, 28, 20, 12, 56, 28, 30 },
	{ 120, 1040, 204, 8, 146, 290, 444, 131, 184, 8, 8, 8, 8, 5, 48, 6, 28 },
};

static int store_family(void)
{
	return STYLE == STYLE_BLOCKS ? SHAPE_BLOCKS : STYLE == STYLE_PANELS || STYLE == STYLE_PS5 || STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH ? SHAPE_PANELS
																																			  : SHAPE_CATALOG;
}

// a loja do SteamOS e do Catálogo usa letras de pôster
static bool store_poster(void) { return STYLE == STYLE_STEAM || STYLE == STYLE_CATALOG; }
static bool store_light(void) { return STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH; }

// ---- peças ----

// a cor de fundo, indo aos poucos para a da arte escolhida; wall: a cor viva, para a parede da Estante
static uint32_t store_colour(const Cover *art, bool wall)
{
	static float now[2][3] = { { 0x0E, 0x14, 0x1B }, { 0x59, 0x63, 0x6C } };
	const uint32_t want = !art ? BG : wall ? shade(art->vivid ? art->vivid : BG, 0.55f) : art->mood ? art->mood : BG;
	uint32_t c = 0xFF;
	for (int i = 0; i < 3; i++) {
		now[wall][i] += ((float)(want >> (16 - i * 8) & 255) - now[wall][i]) * 0.14f;
		c = c << 8 | (uint32_t)(now[wall][i] + 0.5f);
	}
	return c;
}

static void store_floor(uint32_t mood, uint32_t wall)
{
	if (STYLE == STYLE_TAHOE) {
		wallpaper();
	} else if (STYLE == STYLE_PS5) {
		ps5_blue();
	} else if (STYLE == STYLE_BLOCKS) {
		blocks_floor(255);
		ui_glow(640, 620, 900, 420, 0x30DCFFE0);
	} else if (STYLE == STYLE_SHELF) {
		ui_rect(0, 0, 1280, 720, wall);
		ui_glow(780, 240, 900, 420, 0x26FFFFFF);
	} else if (STYLE == STYLE_XBOX || STYLE == STYLE_SWITCH) {
		ui_rect(0, 0, 1280, 720, BG);
	} else {
		ui_rect(0, 0, 1280, 720, mood);
		ui_gradient(0, 0, 1280, 360, 0x0CFFFFFF, 0x00FFFFFF);
		ui_gradient(0, 360, 1280, 360, 0x00000000, 0x50000000);
	}
}

static void store_panel(float x, float y, float w, float h, float radius)
{
	if (STYLE == STYLE_TAHOE)
		ui_glass(x, y, w, h, radius);
	else if (STYLE == STYLE_BLOCKS)
		ui_round(x, y, w, h, radius, LEAF);
	else if (STYLE == STYLE_XBOX || STYLE == STYLE_SWITCH)
		ui_round(x, y, w, h, radius, CARD, CARD);
	else if (STYLE == STYLE_SHELF)
		ui_round(x, y, w, h, radius, 0x40000000, 0x40000000);
	else
		ui_round(x, y, w, h, radius, 0x1AFFFFFF, 0x1AFFFFFF);
}

static float store_key(float x, float y, const char *name)
{
	const float w = ui_width(UI_SMALLB, name) + 16;
	ui_round(x, y, w, 24, 12, 0x29FFFFFF, 0x29FFFFFF);
	centered(x + w / 2, y + 3, UI_SMALLB, WHITE, 0, name);
	return w;
}

static void store_top(void)
{
	if (STYLE == STYLE_BLOCKS) {
		static const char *const names[STORE_TABS] = { "tudo", "nossa dash", "comunidade" };
		ui_text(120, 35, UI_BOLD, WHITE, 0, "Loja de temas");
		blocks_corner();
		float x = 120;
		for (int i = 0; i < STORE_TABS; i++) {
			const bool on = i == store_tab;
			x += ui_text(x, on ? 81 : 80, on ? UI_TITLE : UI_LIGHT, on ? WHITE : 0x99FFFFFF, 0, names[i]) + 32;
		}
		return;
	}
	if (store_family() == SHAPE_CATALOG) {
		float x = 48;
		if (store_poster()) {
			poster(x, 24, UI_POSTER_SMALL, 0.9f, 400, "Loja de temas");
			x += ui_width(UI_POSTER_SMALL, "LOJA DE TEMAS") * 0.9f + 34;
		} else {
			x += ui_text(x, 25, UI_HEAD, WHITE, 0, "Loja de temas") + 34;
		}
		x += store_key(x, 30, "LB") + 24;
		for (int i = 0; i < STORE_TABS; i++) {
			const bool on = i == store_tab;
			char line[32];
			const float w = store_poster() ? ui_text(x, 34, UI_TINY, on ? WHITE : DIM, 0, upper(line, sizeof line, store_tabs[i]))
										   : ui_text(x, 31, on ? UI_BOLD : UI_BODY, on ? WHITE : DIM, 0, store_tabs[i]);
			if (on)
				ui_rect(x - 2, 60, w + 4, 3, STYLE == STYLE_SHELF ? WHITE : ACCENT);
			x += w + 26;
		}
		store_key(x, 30, "RB");
		steam_corner();
		return;
	}
	// abas numa pílula no meio, como no estilo Painéis
	const uint32_t ink = STYLE == STYLE_SWITCH ? TEXT : WHITE;
	avatar(32, 23, 44, 22);
	soft_text(88, 34, UI_BOLD, ink, "Loja de temas");
	float w = 8;
	for (int i = 0; i < STORE_TABS; i++)
		w += ui_width(UI_BOLD, store_tabs[i]) + 40;
	float x = 640 - w / 2;
	const uint32_t back = STYLE == STYLE_SWITCH ? 0xFFDCDDE0 : STYLE == STYLE_TAHOE ? 0x4DFFFFFF : 0x24FFFFFF;
	ui_round(x, 20, w, 50, 25, back, back);
	for (int side = 0; side < 2; side++)
		centered(side ? x + w + 26 : x - 26, 36, UI_SMALLB, fade(ink, 0.65f), 0, side ? "RB" : "LB");
	x += 4;
	for (int i = 0; i < STORE_TABS; i++) {
		const float tw = ui_width(UI_BOLD, store_tabs[i]) + 40;
		if (i == store_tab)
			ui_round(x, 24, tw, 42, 21, WHITE, WHITE);
		ui_text(x + 20, 34, UI_BOLD, i == store_tab ? PANEL_INK : ink, 0, store_tabs[i]);
		x += tw;
	}
	const float cw = ui_width(UI_NAME, clock_text());
	soft_text(1248 - cw, 32, UI_NAME, ink, clock_text());
	ui_icon(ICON_WIFI, 1248 - cw - 38, 33, 24, online(NULL) ? ink : fade(ink, 0.4f));
}

// Botões embaixo à direita e um texto à esquerda, no rodapé de cada estilo.
static void store_foot(const Hint *list, int n, const char *note)
{
	Hint out[4];
	char big[4][40], line[64];
	for (int i = 0; i < n; i++) {
		out[i] = list[i];
		if (STEAMY && STYLE != STYLE_BLOCKS && STYLE != STYLE_PANELS && STYLE != STYLE_SHELF)
			out[i].text = upper(big[i], sizeof big[i], list[i].text);
	}
	if (STYLE == STYLE_BLOCKS) {
		blocks_hints(out, n);
		right_text(1160, 663, UI_BODY, WHITE, note);
	} else if (STYLE == STYLE_PANELS || (STYLE == STYLE_SWITCH && store_open)) {
		// a página de detalhes é escura em qualquer estilo
		panels_hints(out, n);
		ui_text(32, 670, UI_BODY, WHITE, 0, note);
	} else if (STYLE == STYLE_SHELF) {
		shelf_hints(680, out, n);
		ui_text(48, 683, UI_BODY, WHITE, 0, note);
	} else {
		hints(out, n, NULL);
		if (store_poster())
			ui_text(48, 687, UI_TINY, DIM, 0, upper(line, sizeof line, note));
		else if (STYLE == STYLE_SWITCH)
			ui_text(102, 678, UI_BODY, TEXT, 0, note);
		else if (STYLE == STYLE_TAHOE)
			centered(640, 657, UI_BODY, WHITE, 0, note);
		else
			ui_text(STYLE == STYLE_PS5 ? 32 : 48, 672, UI_SMALL, DIM, 0, note);
	}
}

// Arte à direita que some na cor de fundo para a esquerda. part: quanto da largura ela ocupa.
static void store_scene(const Cover *c, float x, float y, float w, float h, float radius, uint32_t colour, float part)
{
	const float aw = w * part, ax = x + w - aw;
	ui_round(x, y, w, h, radius, colour, colour);
	if (c)
		fill_image(&c->texture, (float)c->width / c->height, false, ax, y, aw, h, radius, WHITE);
	// a arte tem os quatro cantos redondos; os da esquerda ficam embaixo da cor cheia
	ui_rect(ax - 1, y, radius + 2, h, colour);
	ui_hgradient(ax + radius + 1, y, aw * 0.55f, h, colour, colour & 0xFFFFFF);
}

static float store_badge(const StoreItem *s, float x, float y)
{
	const char *text = store_in_use(s) ? "Em uso" : s->newer ? "Versão nova" : s->have ? "Instalado" : s->look ? "Da comunidade" : "Estilo completo";
	const bool round = store_family() == SHAPE_PANELS;
	const uint32_t back = round ? 0x40FFFFFF : STYLE == STYLE_SHELF ? WHITE : ACCENT;
	const uint32_t ink = STYLE == STYLE_SHELF ? SHELF_INK : store_poster() && !skin[0] ? 0xFF06121D : WHITE;
	const float w = ui_width(UI_SMALLB, text) + (round ? 22 : 16);
	ui_round(x, y, w, 25, round ? 12.5f : 4, back, back);
	ui_text(x + (round ? 11 : 8), y + 4, UI_SMALLB, ink, 0, text);
	return w;
}

// O nome grande, nas letras do estilo. y é o topo da linha de 74 (106 com big) pixels.
static void store_title(const char *name, float x, float y, float max, bool big)
{
	const float k = big ? 1.42f : 1;
	if (store_poster())
		poster(x, y + 6 * k, UI_POSTER, 0.86f * k, max, name);
	else if (STYLE == STYLE_SHELF)
		wide_title(x, y + 37 * k, 0.62f * k, max, WHITE, false, name);
	else {
		const float size = (STYLE == STYLE_BLOCKS ? 0.78f : 0.9f) * k, w = ui_width(UI_BIG, name) * size, fit = w > max ? (max / w < 0.6f ? 0.6f : max / w) : 1;
		ui_text_sized(x, y + 37 * k - 40 * size * fit, UI_BIG, size * fit, WHITE, max + 2, name);
	}
}

static void store_note(const StoreItem *s, float x, float y, float max)
{
	char line[96], big[96];
	store_status(s, line, sizeof line);
	const UiIcon icon = s->have && !s->newer ? ICON_CHECK : s->look && !s->newer ? ICON_USER : ICON_DOWNLOAD;
	ui_icon(icon, x, y + 1, 20, s->have && !s->newer ? 0xFF6FD152 : 0xFFFFC83D);
	if (store_poster())
		ui_text(x + 29, y + 3, UI_TINY, 0xFFE3E5E7, max - 29, upper(big, sizeof big, line));
	else
		ui_text(x + 29, y, UI_BODY, 0xFFECECED, max - 29, line);
}

static float store_button(float x, float y, UiIcon icon, const char *text, bool main, const StoreShape *p)
{
	const uint32_t back = main ? WHITE : 0x9E4A4C50, ink = main ? 0xFF101114 : WHITE;
	const float pad = p->button > 50 ? 26 : 22, w = pad * 2 + 32 + ui_width(UI_BOLD, text);
	ui_round(x, y, w, p->button, p->r_button, back, back);
	ui_icon(icon, x + pad, y + p->button / 2 - 11, 22, ink);
	ui_text(x + pad + 32, y + p->button / 2 - 11, UI_BOLD, ink, 0, text);
	return w;
}

// "Baixando" não tem porcentagem: os arquivos são pequenos. Uma faixa corre no botão.
static void store_busy_line(float x, float y, float w)
{
	static int step;
	step = (step + 3) % 200;
	const float at = (step < 100 ? step : 200 - step) / 100.0f;
	ui_round(x, y, w, 4, 2, 0x40FFFFFF, 0x40FFFFFF);
	ui_round(x + (w - 40) * at, y, 40, 4, 2, WHITE, WHITE);
}

// Capa em pé. A prévia de um tema da comunidade é deitada: aparece o pedaço à direita do meio, onde fica a tela dele.
static void store_cover(const StoreItem *s, float x, float y, float w, float h, float radius, bool named)
{
	const Cover *c = store_art(s, true);
	if (c) {
		const float part = w / h * c->height / c->width, u = part >= 0.7f ? 0 : 0.62f - part / 2;
		if (part >= 0.7f)
			fill_image(&c->texture, (float)c->width / c->height, false, x, y, w, h, radius, WHITE);
		else
			ui_image(&c->texture, x, y, w, h, u, 0, u + part, 1, radius, WHITE);
	} else {
		const uint32_t back = s->look ? s->look->colours[0] : themes[s->style].bg;
		ui_round(x, y, w, h, radius, back, back);
	}
	if (!named)
		return;
	ui_round(x, y + h - 84, w, 84, radius, 0x00000000, 0xF0000000);
	centered(x + w / 2, y + h - 32, UI_BOLD, WHITE, w - 16, store_name(s));
	if (s->have) {
		ui_circle(x + w - 20, y + 20, 26, 0xB0000000);
		ui_icon(ICON_CHECK, x + w - 28, y + 12, 16, WHITE);
	}
}

// ---- a tela ----

static void store_side(const StoreShape *p, const StoreItem *now)
{
	enum { STEP = 74, DISK = 86 };
	static float scroll;
	static StoreItem all[STORE_MAX];
	const uint32_t ink = store_light() ? TEXT : WHITE, dim = store_light() ? DIM : STYLE == STYLE_BLOCKS ? WHITE : 0xFFD3D7DB;
	const float low = p->row + p->cover_h, gap = p->gap > 12 ? 8 : p->gap, h = low - p->y - DISK - gap, top = p->y + 52;
	store_panel(p->x, p->y, p->side, h, p->r_panel);
	ui_text(p->x + 18, p->y + 18, UI_BOLD, ink, p->side - 30, "Já no seu Xbox");
	const int n = store_list(ST_ALL, all);
	int have = 0, at = 0;
	for (int i = 0; i < n; i++)
		if (all[i].have) {
			if (now && store_same(&all[i], now))
				at = have;
			all[have++] = all[i];
		}
	// o escolhido fica à vista quando há mais do que cabe
	const float seen = h - 60, most = have * STEP - seen;
	float want = scroll;
	want = (at + 1) * STEP - want > seen ? (at + 1) * STEP - seen : want;
	want = at * STEP < want ? at * STEP : want;
	want = want > most ? most : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	ui_clip(p->x, top - 4, p->side, seen + 4);
	for (int i = 0; i < have; i++) {
		const float y = top + i * STEP - scroll;
		if (y > low || y + STEP < p->y)
			continue;
		if (now && store_same(&all[i], now)) {
			const uint32_t back = STYLE == STYLE_SWITCH ? 0x202D2D30 : 0x33FFFFFF;
			ui_round(p->x + 10, y, p->side - 20, STEP - 2, p->r_thumb + 5, back, back);
		}
		store_cover(&all[i], p->x + 18, y + 7, 48, 58, p->r_thumb, false);
		ui_text(p->x + 78, y + 15, UI_BOLD, ink, p->side - 92, store_name(&all[i]));
		ui_text(p->x + 78, y + 37, UI_SMALL, dim, p->side - 92, store_loading(&all[i]) ? "Baixando" : store_in_use(&all[i]) ? "Em uso" : "Instalado");
	}
	ui_noclip();

	const float y = low - DISK;
	const SystemStats *s = stats_now();
	char line[32];
	store_panel(p->x, y, p->side, DISK, p->r_panel);
	ui_text(p->x + 18, y + 17, UI_SMALLB, ink, 0, STYLE == STYLE_BLOCKS ? "HD" : "HD do Xbox");
	if (s->disk_free_gb >= 0)
		snprintf(line, sizeof line, "%.0f GB livres", s->disk_free_gb);
	else
		snprintf(line, sizeof line, "Sem leitura");
	right_text(p->x + p->side - 18, y + 17, UI_SMALL, ink, line);
	const float bar = p->side - 36, used = s->disk_free_gb >= 0 && s->disk_total_gb > 0 ? 1 - s->disk_free_gb / s->disk_total_gb : 0;
	ui_round(p->x + 18, y + 53, bar, 8, 4, fade(ink, 0.28f), fade(ink, 0.28f));
	ui_round(p->x + 18, y + 53, 8 + (bar - 8) * used, 8, 4, store_light() ? ACCENT : WHITE, store_light() ? ACCENT : WHITE);
}

static void store_hero(const StoreShape *p, const StoreItem *s, const Cover *art, uint32_t mood)
{
	const float hx = p->x + p->side + p->gap, hw = p->x + p->w - hx, x = hx + p->pad, by = p->y + p->hero - p->button - (p->button > 50 ? 34 : 25);
	if (store_light() || STYLE == STYLE_SHELF)
		ui_shadow(hx, p->y + 8, hw, p->hero, p->r_hero, 30, 0x50000000);
	store_scene(art, hx, p->y, hw, p->hero, p->r_hero, mood, 0.74f);
	const float top = p->y + (p->hero < 300 ? 18 : 25);
	store_badge(s, x, top);
	store_title(store_name(s), x, top + (p->hero < 300 ? 27 : 32), 390, false);
	short_lines(x, by - 73, UI_BODY, 1, WHITE, STYLE == STYLE_BLOCKS ? 330 : 380, 26, 2, store_about(s));
	store_note(s, x, by - 38, 420);
	const float w = store_button(x, by, store_icon(s), store_verb(s), !store_in_use(s) || s->newer, p);
	if (store_loading(s))
		store_busy_line(x, by + p->button + 8, w);
	if (p->button > 50) {
		ui_circle(x + w + 12 + p->button / 2, by + p->button / 2, p->button, 0xB814161A);
		ui_icon(ICON_INFO, x + w + 12 + p->button / 2 - 13, by + p->button / 2 - 13, 26, WHITE);
	} else {
		store_button(x + w + 12, by, ICON_INFO, "Detalhes", false, p);
	}
}

static void store_row(const StoreShape *p)
{
	static float scroll, grow;
	static int lit = -1;
	const float hx = p->x + p->side + p->gap, step = p->cover_w + p->cover_gap;
	const float right = store_family() == SHAPE_BLOCKS ? p->x + p->w : 1280;
	const int seen = (int)((p->x + p->w - hx + p->cover_gap) / step);
	int first = store_sel - 3;
	first = first > store_count - seen ? store_count - seen : first;
	first = first < 0 ? 0 : first;
	scroll += (first * step - scroll) * 0.25f;
	if (scroll - first * step < 0.5f && first * step - scroll < 0.5f)
		scroll = first * step;
	grow = lit == store_sel ? grow + (1 - grow) * 0.35f : 0;
	lit = store_sel;
	if (p->row - p->y - p->hero > 40)
		ui_text(hx, p->y + p->hero + 14, UI_BOLD, WHITE, 0, store_tab == ST_PEOPLE ? "Temas da comunidade" : store_tab == ST_OURS ? "Estilos da Nossa Dash" : "Todos os temas");
	if (STYLE == STYLE_SHELF)
		board(p->row + p->cover_h, 18, shade(0xFFFFFFFF, 0.42f));
	ui_clip(hx - 7, p->row - 7, right - hx + 14, p->cover_h + 14);
	for (int i = 0; i < store_count; i++) {
		const float x = hx + i * step - scroll;
		if (x > 1280 || x + p->cover_w < hx - 8)
			continue;
		store_cover(&store[i], x, p->row, p->cover_w, p->cover_h, p->r_cover, true);
		if (i == store_sel)
			ui_ring(x, p->row, p->cover_w, p->cover_h, p->r_cover, STYLE == STYLE_SWITCH ? 1 : 0, 2 + 2 * grow, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
	}
	ui_noclip();
}

// a aba da comunidade sem nada para mostrar
static void store_nothing(const StoreShape *p)
{
	const float hx = p->x + p->side + p->gap, hw = p->x + p->w - hx, low = p->row + p->cover_h, mid = hx + hw / 2;
	const uint32_t ink = store_light() ? TEXT : WHITE, dim = store_light() ? DIM : 0xFFD3D7DB;
	store_panel(hx, p->y, hw, low - p->y, p->r_hero);
	const bool busy = looks_busy();
	ui_icon(busy ? ICON_DOWNLOAD : ICON_USERS, mid - 32, p->y + 130, 64, ink);
	centered(mid, p->y + 216, UI_HEAD, ink, 0, busy ? "Procurando temas" : looks_failed() ? "Sem conexão com o GitHub" : "Nenhum tema por enquanto");
	paragraph(mid - 260, p->y + 256, UI_BODY, dim, 520, 26, busy ? "Isso leva alguns segundos."
		: looks_failed() ? "Os temas da comunidade vêm da internet. Confira a rede e aperte A para tentar de novo."
						 : "Os temas que as pessoas enviarem aparecem aqui.", true);
}

static void store_details(const StoreItem *s, const Cover *art, uint32_t mood)
{
	const StoreShape *p = &store_shapes[store_family()];
	const float x = p->x + (store_family() == SHAPE_PANELS ? 16 : 0);
	ui_rect(0, 0, 1280, 720, mood);
	store_scene(art, 0, 0, 1280, 580, 0, mood, 0.8f);
	ui_gradient(0, 260, 1280, 320, mood & 0xFFFFFF, mood);
	ui_icon(ICON_BACK, x, 35, 22, WHITE);
	if (store_poster())
		ui_text(x + 32, 38, UI_TINY, WHITE, 0, "LOJA DE TEMAS");
	else
		ui_text(x + 32, 35, UI_BOLD, WHITE, 0, "Loja de temas");
	store_badge(s, x, 122);
	store_title(store_name(s), x, 156, 700, true);
	short_lines(x, 300, UI_NAME, 1, WHITE, 470, 30, 2, store_about(s));
	store_note(s, x, 346, 560);
	const float w = store_button(x, 392, store_icon(s), store_verb(s), !store_in_use(s) || s->newer, p);
	if (store_loading(s))
		store_busy_line(x, 392 + p->button + 8, w);
	else if (!s->have)
		store_button(x + w + 12, 392, ICON_EYE, "Experimentar", false, p);
	else if (!store_fixed(s))
		store_button(x + w + 12, 392, ICON_CLOSE, "Remover", false, p);

	const uint32_t *c = s->look ? s->look->colours : (const uint32_t[]){ themes[s->style].bg, 0, 0, themes[s->style].card, 0, themes[s->style].accent, themes[s->style].panel };
	char size[32];
	snprintf(size, sizeof size, s->look && store_kb(s->look) ? "%u KB" : s->look ? "Menos de 1 KB" : "Já está na dash", s->look ? store_kb(s->look) : 0);
	const char *const facts[][2] = {
		{ "Feito por", s->look ? s->look->author[0] ? s->look->author : "Sem nome" : "Nossa Dash" },
		{ "O que muda", !s->look ? "A tela inteira" : s->look->paper.hash[0] ? "Cores e papel de parede" : "Cores" },
		{ "Feito sobre", s->look ? themes[s->style].name : "Estilo próprio" },
		{ "Tamanho", size },
	};
	const float step = (1280 - 2 * x) / 5;
	for (int i = 0; i < 4; i++) {
		ui_text(x + i * step, 540, UI_SMALL, 0xFFCED2D6, 0, facts[i][0]);
		ui_text(x + i * step, 565, UI_BOLD, WHITE, step - 16, facts[i][1]);
	}
	ui_text(x + 4 * step, 540, UI_SMALL, 0xFFCED2D6, 0, "Cores");
	static const uint8_t shown_colours[] = { 0, 6, 3, 5 }; // fundo, painel, cartão e destaque
	for (int i = 0; i < 4; i++) {
		ui_circle(x + 4 * step + 14 + i * 36, 580, 30, 0x60FFFFFF);
		ui_circle(x + 4 * step + 14 + i * 36, 580, 27, 0xFF000000 | c[shown_colours[i]]);
	}
}

static void store_question(const StoreItem *s)
{
	const float w = 560, h = 236, x = 640 - w / 2, y = 242, r = store_family() == SHAPE_PANELS ? 28 : 8;
	char line[96];
	ui_rect(0, 0, 1280, 720, 0xB0000000);
	ui_shadow(x, y + 12, w, h, r, 60, 0xC0000000);
	ui_round(x, y, w, h, r, PANEL, PANEL);
	snprintf(line, sizeof line, "Remover %s?", store_name(s));
	ui_text(x + 32, y + 30, UI_HEAD, TEXT, w - 64, line);
	paragraph(x + 32, y + 72, UI_BODY, DIM, w - 64, 26, store_in_use(s) ? "É o tema de agora: a dash volta para o SteamOS. Dá para instalar de novo quando quiser."
		: "Ele sai da lista de temas. Dá para instalar de novo quando quiser.", false);
	const float bw = (w - 76) / 2, br = r > 20 ? 25 : 5;
	for (int i = 0; i < 2; i++) {
		const float bx = x + 32 + i * (bw + 12), by = y + h - 80, tw = ui_width(UI_BOLD, i ? "Cancelar" : "Remover") + 36;
		const uint32_t back = i ? fade(TEXT, 0.14f) : 0xFFD13B32, ink = i ? TEXT : WHITE;
		ui_round(bx, by, bw, 50, br, back, back);
		ui_circle(bx + (bw - tw) / 2 + 13, by + 25, 26, fade(ink, 0.22f));
		centered(bx + (bw - tw) / 2 + 13, by + 16, UI_SMALLB, ink, 0, i ? "B" : "A");
		ui_text(bx + (bw - tw) / 2 + 36, by + 14, UI_BOLD, ink, 0, i ? "Cancelar" : "Remover");
	}
}

static void draw_store(void)
{
	store_fill();
	const StoreShape *p = &store_shapes[store_family()];
	const StoreItem *s = store_count ? &store[store_sel] : NULL;
	const Cover *art = s ? store_art(s, false) : NULL;
	// as artes dos lados já vão sendo preparadas
	for (int by = -1; by <= 1; by += 2)
		if (store_sel + by >= 0 && store_sel + by < store_count)
			store_art(&store[store_sel + by], false);
	const uint32_t mood = store_colour(art, false), wall = store_colour(art, true);
	char note[48] = "";
	Hint list[4];
	int n = 0;
	if (s && (s->newer || !store_in_use(s)) && !store_loading(s))
		list[n++] = (Hint){ "A", store_verb(s) };
	if (s && !store_open)
		list[n++] = (Hint){ "Y", "Detalhes" };
	if (s && !s->have)
		list[n++] = (Hint){ "X", "Experimentar" };
	else if (s && !store_fixed(s))
		list[n++] = (Hint){ "X", "Remover" };
	if (!s && !looks_busy())
		list[n++] = (Hint){ "A", "Tentar de novo" };
	if (n < 4)
		list[n++] = (Hint){ "B", "Voltar" };
	if (s && store_open) {
		store_details(s, art, mood);
		snprintf(note, sizeof note, "%s", s->look ? "Só cores e imagem, nunca programa" : "");
	} else {
		store_floor(mood, wall);
		store_top();
		store_side(p, s);
		if (s) {
			store_hero(p, s, art, mood);
			store_row(p);
			snprintf(note, sizeof note, "%d de %d", store_sel + 1, store_count);
		} else {
			store_nothing(p);
		}
	}
	store_foot(list, n, note);
	if (s && store_asking)
		store_question(s);
}

// a faixa de quem está experimentando, por cima do rodapé da tela inicial
static void draw_trial_bar(void)
{
	char line[96];
	snprintf(line, sizeof line, "Experimentando %s", trial.look ? trial_look.name : themes[trial.style].name);
	ui_shadow(0, 656, 1280, 64, 0, 30, 0x80000000);
	ui_rect(0, 656, 1280, 64, WHITE);
	ui_icon(ICON_EYE, 48, 675, 26, 0xFF101114);
	ui_text(88, 677, UI_BOLD, 0xFF101114, 560, line);
	const char *const keys_[] = { "B", "A" }, *const texts[] = { "Voltar à loja", trial.look ? "Baixar e usar" : "Instalar e usar" };
	float x = 1232;
	for (int i = 0; i < 2; i++) {
		x -= ui_width(UI_BOLD, texts[i]);
		ui_text(x, 677, UI_BOLD, 0xFF101114, 0, texts[i]);
		x -= 38;
		ui_circle(x + 14, 688, 28, 0xFF101114);
		centered(x + 14, 679, UI_SMALLB, WHITE, 0, keys_[i]);
		x -= 28;
	}
}

// ---- o que os botões fazem ----

static void open_store(void)
{
	looks_refresh();
	store_sel = 0;
	store_open = store_asking = false;
	view = STORE;
}

static void store_use(const StoreItem *s)
{
	// da comunidade, vale a cópia instalada: é dela o papel de parede que está no HD
	const Look *own = s->look ? looks_find(s->look->id) : NULL;
	if (s->look && !own)
		return;
	set_look(own ? own->base : s->style, own);
	save_data();
	char line[64];
	snprintf(line, sizeof line, "Agora o tema é %s", store_name(s));
	toast(line);
}

static void store_get(const StoreItem *s, bool then_use)
{
	if (s->look) {
		if (looks_installing()[0]) {
			toast("Espere o outro tema terminar");
			return;
		}
		store_then_use = then_use;
		snprintf(store_wanted, sizeof store_wanted, "%s", s->look->id);
		looks_install(s->look);
		return;
	}
	owned |= BIT(s->style);
	if (then_use) {
		store_use(s);
		return;
	}
	save_data();
	char line[64];
	snprintf(line, sizeof line, "%s instalado", store_name(s));
	toast(line);
}

static void store_drop(const StoreItem *s)
{
	char line[64];
	snprintf(line, sizeof line, "%s removido", store_name(s));
	const bool used = store_in_use(s);
	if (s->look)
		looks_remove(s->look->id);
	else
		owned &= ~BIT(s->style);
	if (used)
		set_theme(STYLE_STEAM);
	save_data();
	toast(line);
}

static void start_trial(const StoreItem *s)
{
	trial = *s;
	if (s->look) {
		trial_look = *s->look;
		trial.look = &trial_look;
	}
	before_style = theme;
	snprintf(before_skin, sizeof before_skin, "%s", skin);
	trying = true;
	set_look(s->style, trial.look);
	view = under = HOME;
}

// Volta ao tema de antes e à loja.
static void end_trial(void)
{
	trying = false;
	const Look *look = looks_find(before_skin);
	set_look(look ? look->base : before_style, look);
	view = STORE;
}

static void input_trial(uint16_t pressed, int dx, int dy)
{
	if (pressed & INPUT_GAMEPAD_B) {
		end_trial();
	} else if (pressed & INPUT_GAMEPAD_A) {
		end_trial();
		store_get(&trial, true);
	} else if (dx || dy) {
		// só passeia pela tela inicial: nada abre nem é guardado
		input_home(0, dx, dy);
	}
}

static void input_store(uint16_t pressed, int dx)
{
	store_fill();
	const StoreItem *s = store_count ? &store[store_sel] : NULL;
	if (store_asking) {
		if ((pressed & INPUT_GAMEPAD_A) && s) {
			store_asking = false;
			store_drop(s);
		} else if (pressed & INPUT_GAMEPAD_B) {
			store_asking = false;
		}
		return;
	}
	if (pressed & INPUT_GAMEPAD_B) {
		if (store_open)
			store_open = false;
		else
			view = under;
		return;
	}
	const int side = (pressed & INPUT_GAMEPAD_RIGHT_SHOULDER ? 1 : 0) - (pressed & INPUT_GAMEPAD_LEFT_SHOULDER ? 1 : 0);
	if (side && !store_open) {
		store_tab = (store_tab + side + STORE_TABS) % STORE_TABS;
		store_sel = 0;
		return;
	}
	if (dx && store_sel + dx >= 0 && store_sel + dx < store_count) {
		store_sel += dx;
		return;
	}
	if (!s) {
		if (pressed & INPUT_GAMEPAD_A)
			looks_refresh();
		return;
	}
	if (pressed & INPUT_GAMEPAD_Y) {
		store_open = !store_open;
	} else if (pressed & INPUT_GAMEPAD_X) {
		if (!s->have)
			start_trial(s);
		else if (!store_fixed(s) && !store_loading(s))
			store_asking = true;
	} else if ((pressed & INPUT_GAMEPAD_A) && !store_loading(s)) {
		if (!s->have || s->newer)
			store_get(s, false);
		else if (!store_in_use(s))
			store_use(s);
	}
}

// Uma vez por quadro: uma instalação que terminou.
static void store_frame(void)
{
	const int result = looks_frame();
	if (result == LOOK_FAILED)
		toast(looks_error());
	if (result != LOOK_INSTALLED)
		return;
	const Look *l = looks_find(store_wanted);
	if (!l)
		return;
	const StoreItem got = { .style = l->base, .look = l, .have = true };
	if (store_then_use && !trying) {
		store_use(&got);
		return;
	}
	if (!strcmp(skin, l->id) && !trying)
		set_look(l->base, l); // a versão nova do tema em uso
	char line[64];
	snprintf(line, sizeof line, "%s instalado", l->name);
	toast(line);
}
