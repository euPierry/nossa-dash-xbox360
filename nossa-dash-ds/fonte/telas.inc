// As telas de dentro: biblioteca, detalhes, listas de opções, temas, perfis, arquivos, teclado e o resto. Incluído por dash.c.

typedef enum { P_HOME, P_GRID, P_DETAILS, P_MENU, P_OPTIONS, P_EDIT, P_POWER, P_SETTINGS, P_THEMES, P_WHO, P_PERSON, P_FILES, P_FOLDERS, P_KEYS, P_PADS, P_CART,
	P_NOTICE, P_ASK, P_SHOT, P_SETUP, PAGES } Page;

typedef struct {
	Page page;
	int sel, scroll;
	int arg;
} Place;
static Place places[10]; // a tela de agora e as que ficaram embaixo
static int depth;
#define NOW (places[depth])

// ---- fundo e cabeçalho ----

static bool dark_ink(void) { return STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH; }

static void low_back(void)
{
	g_target(low_px);
	const int n = shown_count ? shown[selected] : -1;
	const uint32_t tone = shelf_tone(n);
	switch (STYLE) {
	case STYLE_TAHOE: wallpaper(BOTTOM); break;
	case STYLE_PS5: ps5_blue(BOTTOM); break;
	case STYLE_XBOX: g_rect(0, 0, 256, 192, 0xFF0C0C0C); break;
	case STYLE_BLOCKS: blocks_back(BOTTOM); break;
	case STYLE_SHELF: g_gradient(0, 0, 256, 192, shade(tone, 150), shade(tone, 70)); break;
	default: g_rect(0, 0, 256, 192, BG);
	}
}

static void low_head(Icon icon, const char *title)
{
	low_back();
	const uint32_t ink = STYLE == STYLE_TAHOE ? WHITE : TEXT;
	if (STYLE == STYLE_TAHOE)
		glass(6, 22, 244, 150, 12);
	g_icon(icon, 10, 4, 14, STYLE == STYLE_SWITCH ? ACCENT : ink);
	g_text(29, 4, F_NAME, ink, 218, title);
	if (STYLE == STYLE_SWITCH)
		g_rect(8, 21, 240, 1, LINE);
}

// a tela de cima das páginas que não são de um jogo: um ícone (ICONS: nenhum), um nome e uma explicação
static void top_info(Icon icon, const char *title, const char *text)
{
	const int n = shown_count ? shown[selected] : -1;
	if (scene_begin(STEAMY && STYLE != STYLE_BLOCKS ? n : -1, 1)) {
		if (STYLE == STYLE_TAHOE) {
			wallpaper(TOP);
			g_target(scene);
			wallpaper(TOP);
			glass(18, 32, 220, 142, 18);
		} else if (STYLE == STYLE_PS5) {
			ps5_blue(TOP);
		} else if (STYLE == STYLE_BLOCKS) {
			blocks_back(TOP);
		} else if (STEAMY && n >= 0) {
			art_blurred(n, 80);
			g_gradient(0, 60, 256, 132, fade(BG, 0), BG);
		} else {
			g_gradient(0, 0, 256, 192, mix(BG, WHITE, STYLE == STYLE_SWITCH ? 0 : 18), BG);
		}
	}
	scene_show();
	if (STYLE == STYLE_TAHOE)
		menu_bar();
	else
		corner(TEXT);
	const int r = STYLE == STYLE_BLOCKS ? 0 : STYLE == STYLE_XBOX || STYLE == STYLE_STEAM || STYLE == STYLE_CATALOG ? 5 : 13;
	if (icon != ICONS) {
		g_round(104, 44, 48, 48, r, mix(ACCENT, WHITE, 40), shade(ACCENT, 190));
		g_icon(icon, 112, 52, 32, WHITE);
	}
	g_center(128, 99, F_TITLE, TEXT, 212, title);
	paragraph(25, 124, F_BODY, DIM, 206, 13, 4, text, true, true);
}

// uma linha que pode estar escolhida; devolve a cor das letras de cima dela
static uint32_t row_box(int x, int y, int w, int h, bool lit)
{
	if (!lit) {
		if (STYLE == STYLE_XBOX)
			g_round(x, y, w, h, 4, 0xFF1C1C1C, 0xFF1C1C1C);
		else if (STYLE == STYLE_BLOCKS)
			g_rect(x, y, w, h, 0x30000000);
		return TEXT;
	}
	switch (STYLE) {
	case STYLE_TAHOE: g_round(x, y, w, h, 8, 0xFF2F95FF, 0xFF0A6CF0); return WHITE;
	case STYLE_PS5:
		g_round(x, y, w, h, 8, 0x38FFFFFF, 0x20FFFFFF);
		g_border(x, y, w, h, 8, 0xD0FFFFFF);
		return WHITE;
	case STYLE_XBOX:
		g_round(x, y, w, h, 4, 0xFF333333, 0xFF333333);
		g_border(x, y, w, h, 4, WHITE);
		g_border(x + 1, y + 1, w - 2, h - 2, 3, WHITE);
		return WHITE;
	case STYLE_SWITCH:
		g_round(x, y, w, h, 4, WHITE, WHITE);
		g_border(x, y, w, h, 4, ACCENT);
		g_border(x + 1, y + 1, w - 2, h - 2, 3, ACCENT);
		return ACCENT;
	case STYLE_BLOCKS: g_gradient(x, y, w, h, mix(ACCENT, WHITE, 20), shade(ACCENT, 215)); return WHITE;
	default: g_round(x, y, w, h, STYLE == STYLE_PANELS ? 9 : 3, WHITE, WHITE); return 0xFF0E141B;
	}
}

// ---- listas: configurações, menus e tudo o que é uma linha embaixo da outra ----

enum { K_LINK, K_SWITCH, K_INFO, K_SLIDER };
typedef struct {
	int id, arg;
	uint8_t kind, icon;
	bool on;
	char title[64], value[40];
	const char *help;
} Row;
enum { MAX_ROWS = 24 };
static Row rows[MAX_ROWS];
static int row_count;

static Row *add(int kind, int id, Icon icon, const char *title, const char *value, const char *help)
{
	Row *r = &rows[row_count < MAX_ROWS ? row_count++ : MAX_ROWS - 1];
	*r = (Row){ .id = id, .kind = (uint8_t)kind, .icon = (uint8_t)icon, .help = help };
	snprintf(r->title, sizeof r->title, "%s", title);
	snprintf(r->value, sizeof r->value, "%s", value);
	return r;
}

static void add_switch(int id, Icon icon, const char *title, bool on, const char *help) { add(K_SWITCH, id, icon, title, on ? "Ligado" : "Desligado", help)->on = on; }

static void draw_switch(int right, int cy, bool on, bool lit)
{
	const uint32_t off = dark_ink() || (lit && STEAMY && STYLE != STYLE_BLOCKS) ? 0x40000000 : 0x40FFFFFF;
	const uint32_t c = on ? (STYLE == STYLE_TAHOE ? 0xFF34C759 : STYLE == STYLE_BLOCKS ? 0xFF1FA32A : ACCENT) : off;
	g_round(right - 24, cy - 7, 24, 14, 7, c, c);
	g_circle(right - (on ? 7 : 17), cy, 10, WHITE);
}

// mantém a escolhida à vista, com um movimento curto
static int follow(int *scroll, int want)
{
	const int d = want - *scroll;
	if (d > 2 || d < -2) {
		*scroll += d / 2;
		animating = true;
	} else {
		*scroll = want;
	}
	return *scroll;
}

static void draw_rows(int x, int y, int w, int h)
{
	const int step = 25, fit = h / step;
	NOW.sel = NOW.sel >= row_count ? row_count - 1 : NOW.sel < 0 ? 0 : NOW.sel;
	int first = NOW.sel - fit / 2;
	first = first > row_count - fit ? row_count - fit : first;
	first = first < 0 ? 0 : first;
	const int off = follow(&NOW.scroll, first * step);
	g_clip(x - 3, y - 2, w + 6, h + 4);
	for (int i = 0; i < row_count; i++) {
		const int ry = y + i * step - off;
		if (ry < y - step || ry > y + h)
			continue;
		const Row *r = &rows[i];
		const bool lit = i == NOW.sel;
		const uint32_t ink = row_box(x, ry, w, step - 2, lit);
		const int cy = ry + step / 2 - 1;
		g_icon(r->icon, x + 6, cy - 7, 14, lit ? ink : STYLE == STYLE_SWITCH ? ACCENT : ink);
		int right = x + w - 7;
		if (r->kind == K_SWITCH) {
			draw_switch(right, cy, r->on, lit);
			right -= 28;
		} else if (r->value[0]) {
			const int vw = g_width(F_SMALL, r->value);
			const int most = w * 5 / 9, use = vw > most ? most : vw;
			g_text(right - use, cy - 6, F_SMALL, lit ? fade(ink, 215) : DIM, most, r->value);
			right -= use + 5;
		} else if (r->kind == K_LINK) {
			g_icon(ICON_CHEVRON, right - 9, cy - 5, 10, fade(ink, 140));
			right -= 12;
		}
		g_text(x + 26, cy - 7, F_BOLD, ink, right - x - 28, r->title);
		hit(x, ry < y ? y : ry, w, step, HIT_ROW, i);
	}
	g_noclip();
	if (row_count > fit) {
		const int bar = h * fit / row_count, at = off * h / (row_count * step);
		g_round(x + w + 1, y + at, 2, bar, 1, fade(STYLE == STYLE_TAHOE ? INK : TEXT, 110), fade(STYLE == STYLE_TAHOE ? INK : TEXT, 110));
	}
}

static const Hint choose_hints[] = { { "B", "Voltar" }, { "A", "Escolher" } };

// ---- biblioteca ----

static const struct {
	uint8_t cols, w, h, gap, radius;
} grids[THEMES] = { { 4, 54, 54, 6, 10 }, { 5, 44, 60, 4, 3 }, { 4, 54, 54, 7, 9 }, { 4, 56, 56, 5, 5 }, { 4, 52, 52, 9, 10 }, { 4, 58, 60, 2, 2 }, { 4, 58, 56, 3, 0 },
	{ 6, 36, 64, 4, 8 }, { 4, 50, 45, 11, 2 } };

static void list_chips(int y)
{
	int x = 10;
	for (int i = 0; i < 4; i++) {
		const int w = g_width(F_SMALLB, list_names[i]) + 12;
		const bool lit = i == tab;
		uint32_t back = lit ? (STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH || STYLE == STYLE_XBOX || STYLE == STYLE_BLOCKS ? ACCENT : WHITE) : 0;
		uint32_t ink = lit ? (back == WHITE ? 0xFF0E141B : WHITE) : STYLE == STYLE_TAHOE ? WHITE : DIM;
		if (back)
			g_round(x, y, w, 15, STYLE == STYLE_BLOCKS || STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM ? 3 : 7, back, back);
		if (lit && on_lists)
			g_ring(x, y, w, 15, STYLE == STYLE_BLOCKS || STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM ? 3 : 7, 1, 1, dark_ink() ? INK : WHITE);
		g_text(x + 6, y + 1, F_SMALLB, ink, 0, list_names[i]);
		hit(x, y - 3, w, 20, HIT_LIST, i);
		x += w + 1;
	}
	char line[8];
	snprintf(line, sizeof line, "%d", shown_count);
	g_right(248, y + 2, F_TINY, STYLE == STYLE_TAHOE ? WHITE : DIM, line);
}

static int grid_scroll;

static void draw_grid(void)
{
	if (shown_count) {
		top_only = true;
		draw_home();
		top_only = false;
	} else {
		static const char *const empty[] = { "Nenhum jogo ainda", "Nada aberto ainda", "Nenhum favorito ainda", "Nada aberto ainda", "Nenhum programa ainda" };
		static const char *const how[] = { "Copie os seus jogos para a pasta Jogos do cartão e escolha Procurar jogos de novo, em Configurações.",
			"Abra um jogo e ele aparece aqui.", "Aperte X em cima de um jogo para guardar ele aqui.", "Os que você mais abre aparecem aqui, em ordem.",
			"Copie os programas feitos em casa para a pasta Programas do cartão." };
		top_info(tab == PROGRAMS ? ICON_APPS : tab == FAVORITES ? ICON_STAR : ICON_GRID, empty[tab], how[tab]);
	}
	low_back();
	if (STYLE == STYLE_PANELS) {
		pill_areas(3);
	} else {
		if (STYLE == STYLE_TAHOE)
			glass(6, 3, 244, 19, 9);
		areas_text(12, 5, F_NAME);
	}
	int y = 28;
	if (area == AREA_LIBRARY) {
		list_chips(26);
		y = 47;
	}
	const int cols = grids[theme].cols, w = grids[theme].w, h = grids[theme].h, gap = grids[theme].gap, r = grids[theme].radius;
	const int step = h + (STYLE == STYLE_SHELF ? 16 : gap), left = (256 - cols * w - (cols - 1) * gap) / 2, view = 174 - y;
	const int row = selected / cols, lines = (shown_count + cols - 1) / cols, all = lines * step;
	int want = row * step - (view - h) / 2;
	want = want > all - view ? all - view : want;
	want = want < 0 ? 0 : want;
	follow(&grid_scroll, want);
	g_clip(0, y - 3, 256, 177 - y);
	for (int line = 0; line < lines; line++) {
		const int py = y + line * step - grid_scroll;
		if (py < y - step || py > 176)
			continue;
		if (STYLE == STYLE_SHELF) {
			const uint32_t tone = shelf_tone(shown_count ? shown[selected] : -1);
			g_gradient(0, py + h + 1, 256, 5, mix(shade(tone, 200), WHITE, 60), shade(tone, 90));
			g_gradient(0, py + h + 6, 256, 5, 0x60000000, 0x00000000);
		}
		for (int c = 0; c < cols && line * cols + c < shown_count; c++) {
			const int i = line * cols + c, x = left + c * (w + gap);
			if (STYLE == STYLE_SHELF)
				game_box(shown[i], x, py, w);
			else
				tile(shown[i], x, py, w, h, r, true);
			hit(x, py < y ? y : py, w + gap, py < y ? step - (y - py) : step, HIT_GAME, i);
		}
	}
	if (shown_count && !on_lists) {
		const int x = left + selected % cols * (w + gap), py = y + row * step - grid_scroll;
		g_ring(x, py, w, h, r, r || STYLE == STYLE_CATALOG ? 1 : 0, 2, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
	}
	g_noclip();
	static const Hint of_lists[] = { { "L R", "Área" }, { "B", "Voltar" }, { "A", "Escolher" } };
	static const Hint of_items[] = { { "B", "Voltar" }, { "Y", "Detalhes" }, { "A", "Jogar" } }, of_apps[] = { { "B", "Voltar" }, { "Y", "Detalhes" }, { "A", "Abrir" } };
	hints(on_lists || !shown_count ? of_lists : area == AREA_PROGRAMS ? of_apps : of_items, 3, true);
}

// ---- detalhes ----

enum { D_PLAY, D_FAV, D_EDIT, D_HIDE, D_BUTTONS };

static void draw_details(void)
{
	const int n = shown[selected];
	top_only = true;
	draw_home();
	top_only = false;
	low_back();
	if (STYLE == STYLE_TAHOE)
		glass(5, 5, 246, 167, 13);
	const int r = grids[theme].radius;
	tile(n, 11, 11, 66, 66, r, false);
	const int lines = paragraph(85, 0, F_HEAD, TEXT, 160, 17, 2, items[n].name, false, false);
	paragraph(85, 9, F_HEAD, TEXT, 160, 17, 2, items[n].name, false, true);
	int y = 10 + lines * 17 + 2;
	char line[MAX_PATH + 16];
	if (items[n].maker[0]) {
		g_text(85, y, F_SMALLB, DIM, 160, items[n].maker);
		y += 13;
	}
	const int times = times_opened(item_hash(n));
	snprintf(line, sizeof line, times == 1 ? "Aberto 1 vez" : times ? "Aberto %d vezes" : "Nunca aberto por aqui", times);
	g_text(85, y, F_SMALL, DIM, 160, line);
	y += 12;
	if (items[n].card && y < 70) {
		snprintf(line, sizeof line, "Código %s", items[n].key);
		g_text(85, y, F_SMALL, DIM, 160, line);
	}
	const int got = shots(n, 11, 84, 66, 49, 6, r > 6 ? 6 : r);
	const int tx = got ? 11 + got * 72 + 2 : 11;
	g_icon(ICON_FILE, tx, 86, 10, DIM);
	g_text(tx + 13, 85, F_SMALLB, TEXT, 0, "Arquivo");
	paragraph(tx, 99, F_SMALL, DIM, 245 - tx, 11, 3, strrchr(items[n].path, '/') + 1, false, true);
	static const Icon icons[D_BUTTONS] = { ICON_PLAY, ICON_STAR, ICON_PENCIL, ICON_HIDE };
	int x = 10;
	for (int i = 0; i < D_BUTTONS; i++) {
		const bool lit = NOW.sel == i;
		const char *name = i == D_PLAY ? (items[n].game ? "Jogar" : "Abrir") : i == D_FAV ? (is_fav(n) ? "Tirar" : "Favorito") : i == D_EDIT ? "Editar" : "Ocultar";
		const int w = i == D_PLAY ? 60 : 56;
		if (!lit)
			g_round(x, 142, w, 24, r > 8 ? 8 : r, dark_ink() ? 0x1C000000 : 0x22FFFFFF, dark_ink() ? 0x1C000000 : 0x22FFFFFF);
		const uint32_t ink = row_box(x, 142, w, 24, lit);
		const int tw = g_width(F_SMALLB, name), bx = x + (w - tw - 12) / 2;
		g_icon(i == D_FAV && is_fav(n) ? ICON_STAR_FULL : icons[i], bx, 149, 10, i == D_FAV && is_fav(n) && !lit ? (dark_ink() ? 0xFFE09A00 : YELLOW) : ink);
		g_text(bx + 12, 147, F_SMALLB, ink, 0, name);
		hit(x, 139, w + 3, 32, HIT_BUTTON, i);
		x += w + 3;
	}
	static const Hint with[] = { { "Y", "Ver o print" }, { "B", "Voltar" }, { "A", "Escolher" } };
	hints(got ? with : with + 1, got ? 3 : 2, false);
}

// ---- temas ----

static int look_total(void) { return THEMES + look_count; }
static const char *look_name(int i) { return i < THEMES ? themes[i].name : looks[i - THEMES].name; }
static int look_now(void)
{
	for (int i = 0; skin[0] && i < look_count; i++)
		if (!strcmp(looks[i].id, skin))
			return THEMES + i;
	return theme;
}

static const Picture *look_picture(int i)
{
	char path[100];
	if (i < THEMES)
		snprintf(path, sizeof path, "/NossaDash/sistema/estilo-%s.png", style_keys[i]);
	else
		snprintf(path, sizeof path, "/NossaDash/temas/%s/previa-ds.png", looks[i - THEMES].id);
	return art_get(ART_FILE, "", path);
}

// sem imagem pronta: um desenho com as cores do tema
static void look_sample(int i, int x, int y, int w, int h, int radius)
{
	uint32_t c[7];
	const Theme *t = &themes[i < THEMES ? i : looks[i - THEMES].base];
	const uint32_t own[7] = { t->bg, t->text, t->dim, t->card, t->line, t->accent, t->panel };
	memcpy(c, i < THEMES ? own : looks[i - THEMES].colours, sizeof c);
	g_round(x, y, w, h, radius, 0xFF000000 | c[0], shade(c[0], 170));
	g_round(x + w / 10, y + h / 8, w * 8 / 10, h * 3 / 8, 3, 0xFF000000 | c[5], shade(c[5], 170));
	for (int k = 0; k < 3; k++)
		g_round(x + w / 10 + k * (w * 28 / 100), y + h * 5 / 8, w * 24 / 100, h / 4, 2, 0xFF000000 | c[6], 0xFF000000 | c[6]);
}

static void draw_themes(void)
{
	const int i = NOW.sel, worn = look_now();
	const Look *l = i >= THEMES ? &looks[i - THEMES] : NULL;
	if (scene_begin(-1, 2)) {
		if (STYLE == STYLE_TAHOE) {
			wallpaper(TOP);
			g_target(scene);
			wallpaper(TOP);
			glass(8, 18, 240, 170, 14);
		} else {
			g_gradient(0, 0, 256, 192, mix(BG, WHITE, STYLE == STYLE_SWITCH ? 0 : 18), BG);
		}
	}
	scene_show();
	if (STYLE == STYLE_TAHOE)
		menu_bar();
	const Picture *p = look_picture(i);
	const int py = STYLE == STYLE_TAHOE ? 28 : 20;
	g_shadow(16, py + 2, 104, 156, 4, 7, 0x70000000);
	if (p)
		g_stretch(&p->image, 16, py, 104, 156, 4, 256);
	else {
		look_sample(i, 16, py, 104, 77, 4);
		look_sample(i, 16, py + 79, 104, 77, 4);
	}
	paragraph(132, py + 2, F_TITLE, TEXT, 116, 21, 2, look_name(i), false, true);
	int y = py + 2 + 21 * paragraph(132, 0, F_TITLE, TEXT, 116, 21, 2, look_name(i), false, false) + 3;
	char line[80];
	if (l && l->author[0]) {
		snprintf(line, sizeof line, "de %s", l->author);
		g_text(132, y, F_SMALLB, ACCENT, 116, line);
		y += 15;
	}
	static const char *const about[THEMES] = { "Papel de parede, vidro e um dock com tudo o que a dash faz.", "O jogo grande em cima, com as capturas dele embaixo.",
		"A arte ocupa a tela inteira e os botões ficam no colo.", "Blocos escuros, com atalhos redondos e as capturas.", "Claro, com capas quadradas e botões coloridos.",
		"Nomes de pôster, os dez mais abertos e as coleções.", "Os blocos e abas da última dash do 360.", "Cada jogo é um painel que abre quando chega a vez.",
		"Caixas na prateleira e a cor da capa na parede." };
	paragraph(132, y, F_BODY, DIM, 114, 13, 6, l ? l->about : about[i], false, true);
	if (i == worn) {
		g_icon(ICON_CHECK_FULL, 132, py + 142, 14, ACCENT);
		g_text(150, py + 142, F_BOLD, TEXT, 0, "Em uso");
	}

	low_head(ICON_PALETTE, "Temas");
	enum { W = 74, H = 44, STEP = 62 };
	const int lines = (look_total() + 2) / 3, view = 148;
	int want = NOW.sel / 3 * STEP - (view - STEP) / 2;
	want = want > lines * STEP - view ? lines * STEP - view : want;
	follow(&NOW.scroll, want < 0 ? 0 : want);
	g_clip(0, 23, 256, 149);
	for (int k = 0; k < look_total(); k++) {
		const int x = 13 + k % 3 * (W + 4), ty = 27 + k / 3 * STEP - NOW.scroll;
		if (ty < 23 - STEP || ty > 172)
			continue;
		look_sample(k, x, ty, W, H, 5);
		if (k == NOW.sel)
			g_ring(x, ty, W, H, 5, 1, 2, STYLE == STYLE_TAHOE ? WHITE : STYLE == STYLE_SWITCH ? ACCENT : WHITE);
		if (k == worn) {
			g_circle(x + W - 8, ty + 8, 13, WHITE);
			g_icon(ICON_CHECK_FULL, x + W - 13, ty + 3, 10, 0xFF1FA85A);
		}
		g_center(x + W / 2, ty + H + 3, F_TINY, STYLE == STYLE_TAHOE ? INK : TEXT, W, look_name(k));
		hit(x, ty, W + 4, STEP, HIT_ROW, k);
	}
	g_noclip();
	hints((const Hint[]){ { "X", "Experimentar" }, { "B", "Voltar" }, { "A", "Usar" } }, 3, false);
}

// ---- perfis ----

static void draw_who(void)
{
	top_info(ICON_USERS, "Quem está jogando?", "Cada perfil tem o seu estilo, os seus favoritos e os seus recentes.");
	low_head(ICON_USERS, NOW.arg ? "Quem está jogando?" : "Perfis");
	const int total = profile_count < MAX_PROFILES ? profile_count + 1 : profile_count, cols = total <= 4 ? (total < 3 ? total : total == 4 ? 4 : 3) : 3;
	const int lines = (total + cols - 1) / cols, size = lines > 1 ? 44 : 52, step = cols == 4 ? 60 : 76;
	for (int i = 0; i < total; i++) {
		const int in_line = i / cols == lines - 1 ? total - (lines - 1) * cols : cols;
		const int x = 128 - in_line * step / 2 + i % cols * step + (step - size) / 2, y = (lines > 1 ? 30 : 56) + i / cols * 71;
		const bool lit = i == NOW.sel;
		if (i < profile_count) {
			avatar(x, y, size, size / 2, i);
		} else {
			g_circle(x + size / 2, y + size / 2, size, dark_ink() ? 0x24000000 : 0x28FFFFFF);
			g_icon(ICON_PLUS, x + size / 2 - 10, y + size / 2 - 10, 20, TEXT);
		}
		if (lit)
			g_ring(x, y, size, size, size / 2, 2, 2, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
		g_center(x + size / 2, y + size + 5, F_SMALLB, lit ? TEXT : DIM, step - 4, i < profile_count ? profiles[i].name : "Novo");
		hit(x - (step - size) / 2, y - 4, step, 72, HIT_ROW, i);
	}
	static const Hint all[] = { { "Y", "Editar" }, { "B", "Voltar" }, { "A", "Entrar" } }, first[] = { { "Y", "Editar" }, { "A", "Entrar" } };
	hints(NOW.arg ? first : all, NOW.arg ? 2 : 3, false);
}

// ---- arquivos ----

typedef struct {
	char name[96];
	uint32_t kb;
	bool folder;
} Entry;
enum { MAX_ENTRIES = 400, TILES_ACROSS = 5 };
static Entry *entries; // só existe com a página aberta
static int entry_count;
static char here[MAX_PATH]; // "" é a raiz
enum { PICK_NOTHING, PICK_COVER, PICK_BACK, PICK_FOLDER, PICK_READY }; // PICK_READY: entre as capas prontas
static uint16_t *found; // as capas prontas que a busca achou, em vez de entries
static char looking[64]; // o que foi procurado

static int by_entry(const void *a, const void *b)
{
	const Entry *x = a, *y = b;
	return x->folder != y->folder ? y->folder - x->folder : strcasecmp(x->name, y->name);
}

static bool is_image(const char *name) { return ends_with(name, ".jpg") || ends_with(name, ".png") || ends_with(name, ".jpeg"); }

static void read_folder(void)
{
	entry_count = 0;
	if (!entries && !(entries = malloc(sizeof(Entry) * MAX_ENTRIES)))
		return;
	DIR *d = opendir(full_path(here[0] ? here : "/"));
	struct dirent *e;
	while (d && entry_count < MAX_ENTRIES && (e = readdir(d))) {
		if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof entries->name)
			continue;
		const bool folder = e->d_type == DT_DIR;
		if (!folder && (NOW.arg == PICK_FOLDER || ((NOW.arg == PICK_COVER || NOW.arg == PICK_BACK) && !is_image(e->d_name))))
			continue;
		Entry *to = &entries[entry_count++];
		snprintf(to->name, sizeof to->name, "%s", e->d_name);
		to->folder = folder;
		to->kb = 0;
	}
	if (d)
		closedir(d);
	qsort(entries, (size_t)entry_count, sizeof *entries, by_entry);
}

static const char *entry_path(int i)
{
	static char path[MAX_PATH + 100];
	if (NOW.arg == PICK_READY)
		snprintf(path, sizeof path, "@%d", found[i]);
	else
		snprintf(path, sizeof path, "%s/%s", here, entries[i].name);
	return path;
}

static bool is_games_folder(const char *path)
{
	for (int i = 0; i < folder_count; i++)
		if (!strcasecmp(folders[i], path))
			return true;
	return false;
}

// as imagens da pasta lado a lado, para escolher uma
static void draw_tiles(void)
{
	enum { W = 44, H = 42, STEP_X = 48, STEP_Y = 47 };
	char line[80];
	const bool ready = NOW.arg == PICK_READY;
	if (ready && looking[0])
		snprintf(line, sizeof line, entry_count == 1 ? "%d capa: %s" : "%d capas: %s", entry_count, looking);
	else if (ready)
		snprintf(line, sizeof line, "Todas as %d capas", entry_count);
	else
		snprintf(line, sizeof line, NOW.arg == PICK_COVER ? "Capa de %s" : "Fundo de %s", shown_count ? items[shown[selected]].name : "");
	low_head(ICON_PHOTO, line);
	const int lines = (entry_count + TILES_ACROSS - 1) / TILES_ACROSS, most = lines * STEP_Y - 144;
	int want = NOW.sel / TILES_ACROSS * STEP_Y - 48;
	want = want > most ? most : want;
	const int off = follow(&NOW.scroll, want < 0 ? 0 : want);
	g_clip(0, 25, 256, 147);
	for (int i = off / STEP_Y * TILES_ACROSS; i < entry_count; i++) {
		const int x = 10 + i % TILES_ACROSS * STEP_X, y = 29 + i / TILES_ACROSS * STEP_Y - off;
		if (y >= 172)
			break;
		const bool folder = !ready && entries[i].folder;
		char path[MAX_PATH + 100];
		snprintf(path, sizeof path, ready ? "%sp" : "%s", entry_path(i));
		const Picture *p = folder ? NULL : art_get(ART_TILE, "", path);
		if (p) {
			g_image(&p->image, x, y, W, H, 4, false, 256);
		} else {
			g_round(x, y, W, H, 4, dark_ink() ? 0x20000000 : 0x24FFFFFF, dark_ink() ? 0x20000000 : 0x24FFFFFF);
			g_icon(folder ? ICON_FOLDER : ICON_PHOTO, x + 12, y + (folder ? 5 : 11), 20, folder ? ACCENT : DIM);
			if (folder)
				g_center(x + W / 2, y + 28, F_TINY, TEXT, W - 4, entries[i].name);
		}
		if (i == NOW.sel)
			g_ring(x, y, W, H, 4, 1, 2, STYLE == STYLE_SWITCH ? ACCENT : WHITE);
		hit(x, y, STEP_X, STEP_Y, HIT_ROW, i);
	}
	g_noclip();
	if (!entry_count) {
		g_center(128, 76, F_BOLD, TEXT, 0, ready ? "Nenhuma capa com esse nome" : "Nenhuma imagem aqui");
		g_center(128, 93, F_SMALL, DIM, 230, ready ? "Aperte X e procure com menos palavras." : "Copie capas em JPG ou PNG para a pasta Capas do cartão.");
	}
	if (ready)
		hints((const Hint[]){ { "X", "Procurar" }, { "Y", "Todas" }, { "B", "Voltar" }, { "A", "Usar" } }, 4, false);
	else
		hints((const Hint[]){ { "L R", "Página" }, { "B", "Voltar" }, { "A", entry_count && entries[NOW.sel].folder ? "Entrar" : "Usar" } }, 3, false);
}

static void top_picture(const Picture *p, const char *name)
{
	top_info(ICONS, "", "");
	if (p) {
		int w = p->image.w, h = p->image.h;
		if (h > 130) {
			w = w * 130 / h;
			h = 130;
		}
		g_shadow(128 - w / 2, 92 - h / 2, w, h, 3, 8, 0x90000000);
		g_stretch(&p->image, 128 - w / 2, 92 - h / 2, w, h, 3, 256);
	}
	g_center(128, 166, F_BOLD, TEXT, 230, name);
}

static void draw_files(void)
{
	if (NOW.arg == PICK_READY) {
		const Picture *big = NOW.sel < entry_count ? art_get(ART_FILE, "", entry_path(NOW.sel)) : NULL;
		top_picture(big, NOW.sel < entry_count ? ready_name(found[NOW.sel]) : "Capas prontas");
		draw_tiles();
		return;
	}
	const Entry *e = NOW.sel < entry_count ? &entries[NOW.sel] : NULL;
	const char *const path = e ? entry_path(NOW.sel) : "";
	const Picture *p = e && !e->folder && is_image(e->name) ? art_get(ART_FILE, "", path) : NULL;
	char line[MAX_PATH + 60];
	if (p) {
		top_picture(p, e->name);
	} else if (!e) {
		top_info(ICON_FOLDER, "Pasta vazia", here[0] ? here : "Cartão SD");
	} else {
		struct stat st;
		static char of[MAX_PATH + 100], text[80];
		if (strcmp(of, path)) {
			snprintf(of, sizeof of, "%s", path);
			if (e->folder)
				snprintf(text, sizeof text, is_games_folder(path) ? "Pasta de jogos: a dash procura aqui." : "Pasta");
			else if (stat(full_path(path), &st))
				snprintf(text, sizeof text, "Não deu para ler");
			else
				snprintf(text, sizeof text, st.st_size >= 1 << 20 ? "%d,%d MB" : "%d KB", (int)(st.st_size >= 1 << 20 ? st.st_size >> 20 : (st.st_size + 1023) >> 10),
					(int)((st.st_size >> 10) % 1024 * 10 / 1024));
		}
		top_info(e->folder ? ICON_FOLDER : is_rom(e->name) ? ICON_CARTRIDGE : is_image(e->name) ? ICON_PHOTO : ICON_FILE, e->name, text);
	}
	if (NOW.arg == PICK_COVER || NOW.arg == PICK_BACK) {
		draw_tiles();
		return;
	}
	snprintf(line, sizeof line, "%s", NOW.arg == PICK_FOLDER ? "Escolha a pasta de jogos" : here[0] ? here : "Cartão SD");
	low_head(ICON_FOLDER, line);
	enum { STEP = 18, FIT = 8 };
	int first = NOW.sel - FIT / 2;
	first = first > entry_count - FIT ? entry_count - FIT : first;
	const int off = follow(&NOW.scroll, (first < 0 ? 0 : first) * STEP);
	g_clip(0, 25, 256, 146);
	for (int i = off / STEP; i < entry_count && i <= off / STEP + FIT; i++) {
		const int y = 26 + i * STEP - off;
		const uint32_t ink = row_box(11, y, 234, STEP - 1, i == NOW.sel);
		const char *name = entries[i].name;
		g_icon(entries[i].folder ? ICON_FOLDER : is_rom(name) ? ICON_CARTRIDGE : is_image(name) ? ICON_PHOTO : ICON_FILE, 16, y + 1, 14, entries[i].folder && i != NOW.sel ? ACCENT : ink);
		g_text(35, y + 1, F_BOLD, ink, 204, name);
		hit(11, y, 234, STEP, HIT_ROW, i);
	}
	g_noclip();
	if (!entry_count)
		g_center(128, 90, F_BODY, DIM, 0, "Nada aqui");
	static const Hint browse[] = { { "X", "Pasta de jogos" }, { "B", "Voltar" }, { "A", "Abrir" } },
		folder[] = { { "X", "Usar esta" }, { "B", "Voltar" }, { "A", "Entrar" } };
	hints(NOW.arg == PICK_FOLDER ? folder : browse, 3, false);
}

// ---- teclado ----

static char typing[64];
enum { T_ITEM, T_PERSON, T_NEW, T_FIND };
static int typing_max, typing_for; // o que fazer com o texto no fim
static int letters_page;          // minúsculas, maiúsculas, acentos
enum { KEY_COLS = 10, KEY_ROWS = 4 };
static const char *const key_sets[3][KEY_ROWS] = { { "1234567890", "qwertyuiop", "asdfghjklç", "zxcvbnm.-'" }, { "1234567890", "QWERTYUIOP", "ASDFGHJKLÇ", "ZXCVBNM:!?" },
	{ "áàâãéêíóôõ", "úüñÁÀÂÃÉÊÍ", "ÓÔÕÚÜÑ&+()", "@#$%*/=_,;" } };
enum { KEY_CASE = 40, KEY_ACCENT, KEY_SPACE, KEY_ERASE, KEY_DONE, KEYS };

static const char *key_text(int k)
{
	static char one[5];
	const char *s = key_sets[letters_page][k / KEY_COLS];
	for (int i = k % KEY_COLS; i > 0; i--)
		do
			s++;
		while (((uint8_t)*s & 0xC0) == 0x80);
	int n = 1;
	while (((uint8_t)s[n] & 0xC0) == 0x80)
		n++;
	snprintf(one, sizeof one, "%.*s", n, s);
	return one;
}

static void draw_keyboard(void)
{
	if (typing_for == T_FIND)
		top_info(ICON_PHOTO, "Procurar capa", "Escreva uma parte do nome do jogo, em inglês. Vazio mostra todas.");
	else
		top_info(ICON_PENCIL, typing_for ? "Nome do perfil" : "Nome", typing_for ? "Até 20 letras." : "Só muda aqui na dash. O arquivo continua com o nome dele.");
	low_back();
	if (STYLE == STYLE_TAHOE)
		glass(3, 34, 250, 138, 10);
	g_round(8, 7, 240, 22, 5, dark_ink() ? WHITE : 0x30FFFFFF, dark_ink() ? WHITE : 0x30FFFFFF);
	const uint32_t ink = dark_ink() ? INK : WHITE;
	const int w = g_width(F_NAME, typing), skip = w > 222 ? w - 222 : 0;
	g_clip(12, 7, 232, 22);
	g_text(14 - skip, 10, F_NAME, ink, 0, typing);
	g_rect(15 + w - skip, 11, 1, 14, ACCENT);
	g_noclip();
	const uint32_t back = dark_ink() ? 0xD0FFFFFF : 0x26FFFFFF;
	for (int k = 0; k < KEYS; k++) {
		static const struct {
			int x, w;
			const char *name;
		} last[] = { { 7, 40, "ABC" }, { 49, 36, "áçé" }, { 87, 72, "espaço" }, { 161, 42, "apagar" }, { 205, 44, "Pronto" } };
		const bool wide_key = k >= KEY_CASE, lit = k == NOW.sel;
		const int x = wide_key ? last[k - KEY_CASE].x : 7 + k % KEY_COLS * 24 + (k % KEY_COLS > 0) + k % KEY_COLS / 4;
		const int kw = wide_key ? last[k - KEY_CASE].w : 23, y = 38 + (wide_key ? 4 : k / KEY_COLS) * 27, h = 25;
		const bool on = lit || (k == KEY_CASE && letters_page == 1) || (k == KEY_ACCENT && letters_page == 2);
		const uint32_t c = k == KEY_DONE && !lit ? ACCENT : on ? (lit ? (STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH ? ACCENT : WHITE) : fade(ACCENT, 180)) : back;
		g_round(x, y, kw, h, 4, c, c);
		const uint32_t letter = c == WHITE ? 0xFF0E141B : on || k == KEY_DONE ? WHITE : ink;
		if (wide_key)
			g_center(x + kw / 2, y + 6, F_SMALLB, letter, 0, last[k - KEY_CASE].name);
		else
			g_center(x + kw / 2, y + 4, F_NAME, letter, 0, key_text(k));
		hit(x - 1, y - 1, kw + 2, h + 2, HIT_LETTER, k);
	}
	hints((const Hint[]){ { "START", "Pronto" }, { "Y", "Apagar" }, { "B", "Cancelar" } }, 3, false);
}

// ---- testar os botões ----

static uint32_t pads_seen;
static int trail[24][2], trail_count, pads_hold;

static void draw_pads(const Input *in)
{
	top_info(ICON_PAD, "Testar botões", "Aperte cada um e risque a tela de baixo. Segure B para sair.");
	low_back();
	static const struct {
		int x, y, w, h, bit;
		const char *name;
	} at[] = { { 8, 8, 50, 18, B_L, "L" }, { 198, 8, 50, 18, B_R, "R" }, { 40, 50, 22, 22, B_UP, "" }, { 40, 98, 22, 22, B_DOWN, "" }, { 16, 74, 22, 22, B_LEFT, "" },
		{ 64, 74, 22, 22, B_RIGHT, "" }, { 194, 50, 22, 22, B_X, "X" }, { 194, 98, 22, 22, B_B, "B" }, { 170, 74, 22, 22, B_Y, "Y" }, { 218, 74, 22, 22, B_A, "A" },
		{ 170, 138, 38, 16, B_START, "START" }, { 210, 138, 40, 16, B_SELECT, "SELECT" } };
	for (int i = 0; i < 12; i++) {
		const bool down = in->held & (uint32_t)at[i].bit, was = pads_seen & (uint32_t)at[i].bit;
		const uint32_t c = down ? ACCENT : was ? fade(ACCENT, 110) : dark_ink() ? 0x28000000 : 0x28FFFFFF;
		g_round(at[i].x, at[i].y, at[i].w, at[i].h, at[i].name[0] && at[i].w == 22 ? 11 : 5, c, c);
		if (at[i].name[0])
			g_center(at[i].x + at[i].w / 2, at[i].y + at[i].h / 2 - 6, F_SMALLB, down ? WHITE : TEXT, 0, at[i].name);
	}
	for (int i = 0; i < trail_count; i++)
		g_circle(trail[i][0], trail[i][1], 5 + i * 7 / 24, fade(ACCENT, 60 + i * 8));
	if (pads_hold)
		g_round(8, 178, 240 * pads_hold / 45, 5, 2, ACCENT, ACCENT);
}

// ---- cartucho de GBA ----

static struct {
	bool found, done, failed;
	char name[16];
	uint32_t bytes, at;
	FILE *file;
} gba;

static void draw_cart(void)
{
	char line[120];
	const bool busy = gba.file;
	if (gba.found)
		snprintf(line, sizeof line, "%s, %d MB. A cópia vai para a pasta GBA do cartão SD.", gba.name[0] ? gba.name : "Sem nome", (int)(gba.bytes >> 20));
	else
		snprintf(line, sizeof line, "%s", sys_dsi ? "Este console não tem a entrada de baixo, a dos cartuchos de GBA." : "Encaixe um cartucho de Game Boy Advance na entrada de baixo do DS e aperte A.");
	top_info(ICON_CARTRIDGE, busy ? "Copiando o cartucho" : gba.done ? "Cópia pronta" : gba.failed ? "A cópia parou" : "Cartucho de GBA", line);
	low_head(ICON_CARTRIDGE, "Copiar cartucho");
	const uint32_t back = dark_ink() ? 0x28000000 : 0x28FFFFFF;
	const int part = gba.bytes ? (int)((uint64_t)gba.at * 208 / gba.bytes) : 0;
	g_icon(gba.done ? ICON_CHECK_FULL : ICON_CARTRIDGE, 112, 46, 32, gba.done ? GREEN : TEXT);
	g_round(24, 98, 208, 10, 5, back, back);
	if (part > 10)
		g_round(24, 98, part, 10, 5, ACCENT, ACCENT);
	if (gba.done)
		snprintf(line, sizeof line, "O jogo está em GBA/%s.gba", gba.name[0] ? gba.name : "cartucho");
	else if (gba.failed)
		snprintf(line, sizeof line, "O cartão SD não aceitou mais dados. Tem espaço livre?");
	else if (busy)
		snprintf(line, sizeof line, "%d,%d de %d MB", (int)(gba.at >> 20), (int)((gba.at >> 10) % 1024 * 10 / 1024), (int)(gba.bytes >> 20));
	else
		snprintf(line, sizeof line, "%s", gba.found ? "Pronto para copiar" : "Nenhum cartucho encontrado");
	paragraph(24, 118, F_BODY, TEXT, 208, 14, 2, line, true, true);
	hints(busy ? (const Hint[]){ { "B", "Parar" } } : (const Hint[]){ { "B", "Voltar" }, { "A", gba.found ? "Copiar" : "Procurar" } }, busy ? 1 : 2, false);
}

// ---- avisos e perguntas ----

static char note_title[40], note_text[240];
static int ask_for;

static void draw_notice(void)
{
	const bool ask = NOW.page == P_ASK;
	top_info(ICON_INFO, note_title, "");
	low_back();
	if (STYLE == STYLE_TAHOE)
		glass(10, 14, 236, 150, 14);
	paragraph(24, 26, F_BODY, TEXT, 208, 14, 7, note_text, false, true);
	for (int i = 0; i < (ask ? 2 : 1); i++) {
		const int w = ask ? 98 : 104, x = ask ? 26 + i * 106 : 76;
		const bool lit = !ask || NOW.sel == i;
		if (!lit)
			g_round(x, 134, w, 25, 8, dark_ink() ? 0x1C000000 : 0x22FFFFFF, dark_ink() ? 0x1C000000 : 0x22FFFFFF);
		const uint32_t ink = row_box(x, 134, w, 25, lit);
		g_center(x + w / 2, 139, F_BOLD, ink, 0, ask ? (i ? "Sim" : "Não") : "Entendi");
		hit(x, 130, w, 33, HIT_BUTTON, i);
	}
	hints(ask ? choose_hints : choose_hints + 1, ask ? 2 : 1, false);
}

// ---- primeira vez ----

enum { S_WELCOME, S_STYLE, S_COVERS, S_LIGHT, S_READY, STEPS };

static void draw_setup(void)
{
	static const char *const titles[STEPS] = { "Bem-vindo à Nossa Dash", "Escolha o seu estilo", "Usar capas e prints?", "Ajuste o brilho", "Tudo pronto" };
	static const char *const texts[STEPS] = { "Todos os seus jogos de DS num lugar só, do seu jeito. São poucos passos.",
		"Para os lados você vê cada um. Dá para trocar quando quiser, em Temas.",
		"As capas já vêm prontas no cartão e aparecem sozinhas. Para trocar uma, escolha o jogo, aperte START e entre em Editar.",
		"O mais fraco economiza bateria.", "Os jogos ficam na pasta Jogos e os programas na pasta Programas do cartão." };
	const int step = NOW.arg;
	if (step == S_STYLE) {
		top_only = true;
		draw_home();
		top_only = false;
	} else {
		top_info(step == S_LIGHT ? ICON_SUN : step == S_COVERS ? ICON_PHOTO : step == S_READY ? ICON_CHECK_FULL : ICON_DS, titles[step], texts[step]);
	}
	low_back();
	if (STYLE == STYLE_TAHOE)
		glass(8, 8, 240, 160, 14);
	const uint32_t back = dark_ink() ? 0x1C000000 : 0x22FFFFFF;
	if (step == S_STYLE) {
		g_center(128, 14, F_HEAD, TEXT, 0, titles[step]);
		paragraph(24, 34, F_SMALL, DIM, 208, 12, 2, texts[step], true, true);
		for (int i = 0; i < THEMES; i++) {
			const int x = 20 + i % 3 * 74, y = 62 + i / 3 * 24;
			if (theme != i)
				g_round(x, y, 68, 21, 6, back, back);
			const uint32_t ink = row_box(x, y, 68, 21, theme == i);
			g_center(x + 34, y + 4, F_SMALLB, ink, 64, themes[i].name);
			hit(x, y, 72, 24, HIT_SECTION, i);
		}
	} else if (step == S_COVERS) {
		for (int i = 0; i < 2; i++) {
			const bool lit = use_covers == !i;
			if (!lit)
				g_round(30 + i * 100, 50, 96, 40, 10, back, back);
			g_center(78 + i * 100, 62, F_HEAD, row_box(30 + i * 100, 50, 96, 40, lit), 0, i ? "Não" : "Sim");
			hit(30 + i * 100, 46, 96, 48, HIT_SECTION, i);
		}
	} else if (step == S_LIGHT) {
		const int light = sys_light(-1);
		if (light < 0)
			g_center(128, 62, F_BODY, TEXT, 0, "Este DS tem um brilho só.");
		for (int i = 0; i < 4 && light >= 0; i++) {
			if (i > light)
				g_round(40 + i * 45, 50, 40, 40, 10, back, back);
			else
				g_round(40 + i * 45, 50, 40, 40, 10, mix(ACCENT, WHITE, 40), ACCENT);
			g_icon(ICON_SUN, 50 + i * 45, 60, 20, i > light ? DIM : WHITE);
			hit(38 + i * 45, 46, 45, 48, HIT_SECTION, i);
		}
	} else {
		char line[80];
		const int games = sizes[ALL_GAMES], apps = sizes[PROGRAMS];
		snprintf(line, sizeof line, "%d %s e %d %s no cartão", games, games == 1 ? "jogo" : "jogos", apps, apps == 1 ? "programa" : "programas");
		g_icon(step == S_READY ? ICON_CHECK_FULL : ICON_DS, 112, 34, 32, STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? ACCENT : WHITE);
		g_center(128, 78, F_BOLD, TEXT, 220, line);
	}
	const uint32_t ink = row_box(68, 136, 120, 27, true);
	g_center(128, 141, F_NAME, ink, 0, step == S_WELCOME ? "Vamos lá" : step == S_READY ? "Começar" : "Continuar");
	hit(68, 132, 120, 35, HIT_PLAY, 0);
	for (int i = 0; i < STEPS; i++)
		g_circle(112 + i * 8, 180, i == step ? 6 : 4, i == step ? (STYLE == STYLE_SWITCH ? ACCENT : WHITE) : fade(STYLE == STYLE_TAHOE ? WHITE : TEXT, 110));
	if (step)
		hints((const Hint[]){ { "B", "Anterior" } }, 1, false);
}
