// Estilo Painéis: a arte dos jogos em painéis altos; o escolhido abre e os outros ficam estreitos. Incluído por main.c.

// as listas do início, trocadas para cima e para baixo; a de recentes segue com os outros jogos
static const struct {
	const char *name;
	int list;
} panel_lists[] = { { "Recentes", HOME_GAMES }, { "Favoritos", 2 }, { "Mais abertos", RANKED } };
enum { PANEL_LISTS = sizeof panel_lists / sizeof panel_lists[0] };
static int panel_list;

enum { PANEL_X = 32, PANEL_Y = 90, PANEL_W = 1216, PANEL_H = 556, PANEL_GAP = 12 };
#define PANEL_INK 0xFF0C0D10

static int home_panel_list(void) { return panel_lists[panel_list].list; }

static bool panel_list_shown(int k)
{
	return !k || (panel_lists[k].list == RANKED ? top_count : tab_count(panel_lists[k].list));
}

// Uma lista que ficou vazia (o último favorito tirado) volta para a primeira.
static void fix_panel_list(void)
{
	if (!panel_list_shown(panel_list))
		panel_list = 0;
}

// ---- peças ----

static void panels_floor(int n)
{
	ui_rect(0, 0, 1280, 720, n < 0 ? BG : mood_now(n));
	ui_gradient(0, 0, 1280, 360, 0x80080A0C, 0x20080A0C);
	ui_gradient(0, 360, 1280, 360, 0x20080A0C, 0x80080A0C);
}

// on: 0 Início, 1 Biblioteca, 2 Programas
static void panels_top(int on)
{
	static const char *const names[] = { "Início", "Biblioteca", "Programas" };
	avatar(32, 23, 44, 22);
	ui_text(88, 34, UI_BOLD, WHITE, 230, player_name());
	float w = 8;
	for (int i = 0; i < 3; i++)
		w += ui_width(UI_BOLD, names[i]) + 40;
	float x = 640 - w / 2;
	ui_round(x, 20, w, 50, 25, 0x1FFFFFFF, 0x1FFFFFFF);
	// os botões que trocam de lugar, dos dois lados
	for (int side = 0; side < 2; side++)
		centered(side ? x + w + 26 : x - 26, 36, UI_SMALLB, 0x90FFFFFF, 0, side ? "RB" : "LB");
	x += 4;
	for (int i = 0; i < 3; i++) {
		const float tw = ui_width(UI_BOLD, names[i]) + 40;
		if (i == on)
			ui_round(x, 24, tw, 42, 21, WHITE, WHITE);
		ui_text(x + 20, 34, UI_BOLD, i == on ? PANEL_INK : WHITE, 0, names[i]);
		x += tw;
	}
	const float cw = ui_width(UI_NAME, clock_text());
	ui_text(1248 - cw, 32, UI_NAME, WHITE, 0, clock_text());
	ui_icon(ICON_WIFI, 1248 - cw - 38, 33, 24, online(NULL) ? WHITE : 0x60FFFFFF);
}

static void panels_hints(const Hint *list, int n)
{
	float x = 1248;
	for (int i = n - 1; i >= 0; i--) {
		float w = ui_width(UI_SMALLB, list[i].button) + 16;
		w = w < 30 ? 30 : w;
		x -= ui_width(UI_BODY, list[i].text);
		ui_text(x, 670, UI_BODY, WHITE, 0, list[i].text);
		x -= w + 9;
		ui_round(x, 666, w, 30, 15, 0x29FFFFFF, 0x29FFFFFF);
		centered(x + w / 2, 672, UI_SMALLB, WHITE, 0, list[i].button);
		x -= 22;
	}
}

// nomes das listas embaixo à esquerda, a de agora mais forte; devolve onde termina
static float panels_word(float x, const char *name, bool on)
{
	return x + ui_text(x, 670, on ? UI_BOLD : UI_BODY, on ? WHITE : 0xBFFFFFFF, 0, name) + 22;
}

// Arte do jogo enchendo o painel. Sem o fundo deitado, a capa desfocada, com a capa inteira quando há espaço.
// foot: onde começa o texto; a capa termina antes dele
static void panel_art(int n, float x, float y, float w, float h, float radius, float foot)
{
	const Cover *b = banner_get(items[n].path), *c = b ? NULL : cover_get(items[n].path);
	if (b) {
		fill_image(&b->texture, (float)b->width / b->height, false, x, y, w, h, radius, WHITE);
	} else if (c && c->has_blur) {
		fill_image(&c->blur, (float)c->width / c->height, false, x, y, w, h, radius, 0xFFC0C0C0);
		if (w > h * 0.9f) {
			const float cy = y + h * 0.08f, most = foot - 20 - cy, ch = most < h * 0.62f ? most : h * 0.62f;
			const float cw = ch * c->width / c->height, cx = x + w - cw - h * 0.1f;
			ui_shadow(cx, cy + 8, cw, ch, 10, 30, 0xA0000000);
			ui_image(&c->texture, cx, cy, cw, ch, 0, 0, 1, 1, 10, WHITE);
		}
	} else {
		ui_round(x, y, w, h, radius, art_top[n % 6], art_low[n % 6]);
		if (w > h * 0.9f)
			ui_icon(item_icon(n), x + (w - 144) / 2, y + h * 0.36f - 72, 144, 0xB0FFFFFF);
	}
}

static float play_pill(float x, float y, const char *name, float alpha)
{
	const float w = 90 + ui_width(UI_HEAD, name);
	ui_round(x, y, w, 60, 30, fade(WHITE, alpha), fade(WHITE, alpha));
	ui_icon(ICON_PLAY, x + 24, y + 17, 26, fade(PANEL_INK, alpha));
	ui_text(x + 60, y + 16, UI_HEAD, fade(PANEL_INK, alpha), 0, name);
	return w;
}

// Larguras em acordeão: at é a posição (com fração, no meio da troca) e o painel dela fica aberto.
typedef struct {
	float at, scroll;
	int list, count;
} Folds;

typedef struct {
	float x, w, open; // open: 0 fechado, 1 aberto
} Fold;

static int fold_list(const Folds *f, int n, float shut, float wide_one, Fold *out, int max, int *first)
{
	const float step = shut + PANEL_GAP;
	// poucos jogos: o aberto fica com a sobra
	const float free = PANEL_W - (n - 1) * step, open = free > wide_one ? free : wide_one;
	int k = 0;
	float x = PANEL_X - f->scroll * step;
	*first = 0;
	for (int i = 0; i < n && x < 1280 && k < max; i++) {
		const float d = f->at > i ? f->at - i : i - f->at, o = d < 1 ? 1 - d : 0, w = shut + (open - shut) * o;
		if (x + w > 0) {
			if (!k)
				*first = i;
			out[k++] = (Fold){ x, w, o };
		}
		x += w + PANEL_GAP;
	}
	return k;
}

// seen: quantos cabem com um aberto
static void move_folds(Folds *f, int seen)
{
	if (f->list != listed || f->count != shown_count) {
		f->list = listed;
		f->count = shown_count;
		f->at = selected;
		f->scroll = selected < seen ? 0 : selected - seen + 1;
	}
	f->at += (selected - f->at) * 0.24f;
	if (f->at - selected < 0.002f && selected - f->at < 0.002f)
		f->at = selected;
	// sempre um à esquerda e um à direita do escolhido, se houver
	float want = f->scroll;
	want = selected + 2 - want > seen ? selected + 2 - seen : want;
	want = selected - 1 < want ? selected - 1 : want;
	want = want > shown_count - seen ? shown_count - seen : want;
	want = want < 0 ? 0 : want;
	f->scroll += (want - f->scroll) * 0.24f;
	if (f->scroll - want < 0.002f && want - f->scroll < 0.002f)
		f->scroll = want;
}

// ---- início ----

static void home_panels(void)
{
	enum { OPEN_W = 636 };
	static Folds folds = { .list = -1 };
	fix_panel_list();
	const int n = selected < shown_count ? shown[selected] : -1;
	panels_floor(n);
	panels_top(0);
	if (n < 0) {
		nothing_here(640, 300);
		panels_hints((const Hint[]){ { "Y", "Procurar de novo" }, { "START", "Menu" } }, 2);
		return;
	}
	move_folds(&folds, 6);
	Fold f[12];
	int first;
	const int seen = fold_list(&folds, shown_count, 104, OPEN_W, f, 12, &first);
	for (int k = 0; k < seen; k++) {
		const int i = shown[first + k];
		const float x = f[k].x, w = f[k].w, open = f[k].open;
		// medido com o painel já aberto, para a capa não mudar de tamanho no meio da troca
		const int lines = ui_width(UI_BIG, items[i].name) * 0.94f > OPEN_W - 64 ? 2 : 1;
		const float mid = 556 - lines * 31 - 20, line_y = mid - lines * 31 - 32;
		panel_art(i, x, PANEL_Y, w, PANEL_H, 28, line_y);
		if (open < 1) {
			ui_round(x, PANEL_Y, w, PANEL_H, 28, fade(0x1F08090B, 1 - open), fade(0xA008090B, 1 - open));
			if (open < 0.5f) {
				ui_shadow(x + 20, 568 + 6, 64, 78, 12, 16, fade(0x80000000, 1 - open * 2));
				clean_tile(i, x + 20, 548, 64, 78, 12, false);
			}
		}
		if (open < 0.4f)
			continue;
		const float in = (open - 0.4f) / 0.6f;
		ui_round(x, PANEL_Y + PANEL_H - 340, w, 340, 28, 0x0008090B, fade(0xE608090B, in));
		// o texto não passa do painel enquanto ele abre
		ui_clip(x, PANEL_Y, w, PANEL_H);
		char line[96];
		snprintf(line, sizeof line, "%s, %s", played(i), where_from(i));
		const float room = w - 64;
		ui_text(x + 32, line_y, UI_BODY, fade(WHITE, in), room, line);
		short_lines(x + 32, mid - 6, UI_BIG, 0.94f, fade(WHITE, in), room, 62, 2, items[i].name);
		const float pw = play_pill(x + 32, 556, items[i].game ? "Jogar" : "Abrir", in);
		const bool star = find(favs, fav_count, items[i].path) >= 0;
		for (int b = 0; b < 2; b++) {
			const float cx = x + 32 + pw + 42 + b * 72;
			ui_circle(cx, 586, 60, fade(0xB814161A, in));
			ui_icon(b ? ICON_DOTS : star ? ICON_STAR_FULL : ICON_STAR, cx - 13, 573, 26, fade(WHITE, in));
		}
		ui_noclip();
	}
	float x = PANEL_X;
	for (int k = 0; k < PANEL_LISTS; k++)
		if (panel_list_shown(k))
			x = panels_word(x, k || recent_count ? panel_lists[k].name : "Jogos", k == panel_list);
	panels_hints((const Hint[]){ { "A", items[n].game ? "Jogar" : "Abrir" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "START", "Menu" } }, 4);
}

// ---- programas: painéis coloridos, com o nome deitado nos fechados ----

static void programs_panels(void)
{
	static const uint32_t top[] = { 0xFF2F7DF0, 0xFF8A5CF0, 0xFFE88A12, 0xFFE0455A, 0xFF12A096 };
	static const uint32_t low[] = { 0xFF0F3F9C, 0xFF472098, 0xFF9A4D00, 0xFF8A1430, 0xFF05544F };
	static Folds folds = { .list = -1 };
	move_folds(&folds, 5);
	Fold f[12];
	int first;
	const int seen = fold_list(&folds, shown_count, 150, 568, f, 12, &first);
	for (int k = 0; k < seen; k++) {
		const int i = shown[first + k], c = (first + k) % 5;
		const float x = f[k].x, w = f[k].w, open = f[k].open;
		const bool art = banner_get(items[i].path) != NULL;
		if (art)
			panel_art(i, x, PANEL_Y, w, PANEL_H, 28, PANEL_Y + PANEL_H);
		else
			ui_round(x, PANEL_Y, w, PANEL_H, 28, top[c], low[c]);
		ui_clip(x, PANEL_Y, w, PANEL_H);
		if (art)
			ui_round(x, PANEL_Y, w, PANEL_H, 28, 0x3008090B, 0xC008090B);
		if (open < 0.5f) {
			const uint32_t ink = fade(WHITE, 1 - open * 2);
			ui_text_down(x + (w - 34) / 2, PANEL_Y + 34, UI_TITLE, 0.9f, ink, 360, items[i].name);
			ui_icon(item_icon(i), x + (w - 56) / 2, PANEL_Y + PANEL_H - 90, 56, ink);
		}
		if (open > 0.4f) {
			const float in = (open - 0.4f) / 0.6f;
			if (!art)
				ui_icon(item_icon(i), x + w - 390, PANEL_Y - 36, 440, fade(0x33FFFFFF, in));
			char line[96];
			const float room = w - 72;
			const bool two = ui_width(UI_BIG, items[i].name) * 1.2f > room;
			snprintf(line, sizeof line, "%s, %s", played(i), where_from(i));
			ui_text(x + 36, two ? 360 : 410, UI_BODY, fade(WHITE, in), room, line);
			short_lines(x + 36, two ? 460 : 484, UI_BIG, two ? 0.94f : 1.2f, fade(WHITE, in), room, two ? 62 : 80, 2, items[i].name);
			play_pill(x + 36, 552, "Abrir", in);
		}
		ui_noclip();
	}
}

// ---- biblioteca: o escolhido abre e vira a cena dele ----

static void covers_panels(void)
{
	enum { COLUMNS = 8, H = 176, STEP = 190 };
	static float scroll, open;
	static int was = -1;
	const int row = selected / COLUMNS, rows = (shown_count + COLUMNS - 1) / COLUMNS;
	if (was != selected)
		open = was >= 0 && was / COLUMNS == row ? 0.35f : 0;
	was = selected;
	open += (1 - open) * 0.25f;
	float want = scroll;
	want = (row + 1) * STEP - want > 3 * STEP ? (row - 2) * STEP : want;
	want = row * STEP < want ? row * STEP : want;
	want = want > (rows - 3) * STEP ? (rows - 3) * STEP : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	const float normal = (PANEL_W - 70) / 8.0f, wide_one = normal + (348 - normal) * open, thin = (PANEL_W - 70 - wide_one) / 7;
	ui_clip(0, 80, 1280, 576);
	float x = PANEL_X;
	for (int i = 0; i < shown_count; i++) {
		if (i % COLUMNS == 0)
			x = PANEL_X;
		const bool lit = i == selected;
		const float w = i / COLUMNS != row ? normal : lit ? wide_one : thin, y = PANEL_Y + i / COLUMNS * STEP - scroll;
		if (y + H > 70 && y < 660) {
			if (lit) {
				const int n = shown[i];
				if (has_art(n))
					card_art(n, x, y, w, H, 18);
				else
					plain_wide(n, x, y, w, H, 18);
				ui_round(x, y + H - 130, w, 130, 18, 0x0008090B, 0xE808090B);
				if (open > 0.5f) {
					char line[96];
					const float in = open * 2 - 1;
					snprintf(line, sizeof line, "%s, %s", played(n), where_from(n));
					ui_text(x + 20, y + H - 66, UI_HEAD, fade(WHITE, in), w - 40, items[n].name);
					ui_text(x + 20, y + H - 34, UI_SMALL, fade(WHITE, in), w - 40, line);
				}
				if (find(favs, fav_count, items[n].path) >= 0)
					ui_icon(ICON_STAR_FULL, x + w - 36, y + 16, 20, WHITE);
				ui_ring(x, y, w, H, 18, 0, 4, WHITE);
			} else {
				clean_tile(shown[i], x, y, w, H, 18, true);
			}
		}
		x += w + 10;
	}
	ui_noclip();
}

static void library_panels(void)
{
	static const char *const names[] = { "Todos", "Recentes", "Favoritos", "Programas", "HD do Xbox", "Pendrive" };
	const int n = selected < shown_count ? shown[selected] : -1;
	const bool programs = tab == 1;
	still++;
	if (n >= 0)
		scene_change(n);
	ui_rect(0, 0, 1280, 720, BG);
	panels_top(programs ? 2 : 1);
	char line[48];
	if (programs) {
		snprintf(line, sizeof line, "%d programa%s", shown_count, shown_count == 1 ? "" : "s");
		panels_word(PANEL_X, line, true);
	} else {
		float x = PANEL_X;
		for (int k = 0; k < CATALOG_TABS; k++) {
			const int t = catalog_tabs[k].tab;
			if (t == 1 || !catalog_tab_shown(k))
				continue;
			snprintf(line, sizeof line, "%s %d", names[k], tab_count(t));
			x = panels_word(x, line, t == tab);
		}
	}
	if (n < 0) {
		nothing_here(640, 300);
		panels_hints((const Hint[]){ { "Y", "Procurar de novo" }, { "B", "Voltar" } }, 2);
		return;
	}
	if (programs)
		programs_panels();
	else
		covers_panels();
	panels_hints((const Hint[]){ { "A", items[n].game ? "Jogar" : "Abrir" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "B", "Voltar" } }, 4);
}

// ---- detalhes ----

static void details_panels(int n, bool from_library)
{
	enum { W = 752, SIDE = 796 };
	scene_change(n);
	panels_floor(n);
	panels_top(!from_library ? 0 : tab == 1 ? 2 : 1);
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	const bool two = ui_width(UI_BIG, items[n].name) * 1.3f > W - 72;
	panel_art(n, PANEL_X, PANEL_Y, W, PANEL_H, 28, two ? 370 : 436);
	ui_round(PANEL_X, PANEL_Y + PANEL_H - 360, W, 360, 28, 0x0008090B, 0xE608090B);
	short_lines(68, two ? 444 : 476, UI_BIG, two ? 1.1f : 1.3f, WHITE, W - 72, two ? 72 : 84, 2, items[n].name);
	const float w = play_pill(68, 552, items[n].game ? "Jogar" : "Abrir", 1);
	if (detail_sel == DETAIL_PLAY)
		ui_ring(68, 552, w, 60, 30, 4, 3, WHITE);
	float x = 68 + w + 26;
	const float a = ui_width(UI_BODY, played(n)), b = ui_width(UI_BODY, where_from(n));
	ui_text(x, 559, UI_BODY, WHITE, 0, played(n));
	ui_text(x, 583, UI_BODY, WHITE, 0, where_from(n));
	x += (a > b ? a : b) + 26;
	const int rank = rank_of(n);
	if (rank) {
		char line[32];
		snprintf(line, sizeof line, "Nº %d entre os", rank);
		ui_text(x, 559, UI_BODY, WHITE, 0, line);
		ui_text(x, 583, UI_BODY, WHITE, 0, "mais abertos");
	}
	int at = 0;
	for (int i = 0; i < SHOTS && at < 4 && still >= 8; i++) {
		const Cover *c = shot_get(items[n].path, i);
		if (!c)
			continue;
		fill_image(&c->texture, (float)c->width / c->height, false, SIDE + at % 2 * 232, PANEL_Y + at / 2 * 138, 220, 126, 20,
			fade(WHITE, (still - 8) / 14.0f));
		at++;
	}
	const char *const names[] = { star ? "Tirar dos favoritos" : "Favoritar", "Mudar o nome", "Trocar a capa", "Trocar o fundo", "Mais opções" };
	const UiIcon icons[] = { star ? ICON_STAR_FULL : ICON_STAR, ICON_PENCIL, ICON_PHOTO, ICON_DESKTOP, ICON_DOTS };
	ui_round(SIDE, 366, 452, 280, 24, 0x1AFFFFFF, 0x1AFFFFFF);
	for (int i = 0; i < 5; i++) {
		const bool lit = detail_sel == DETAIL_STAR + i;
		const float y = 376 + i * 52;
		if (lit)
			ui_round(SIDE + 10, y, 432, 52, 16, WHITE, WHITE);
		ui_icon(icons[i], SIDE + 30, y + 14, 24, lit ? PANEL_INK : WHITE);
		ui_text(SIDE + 68, y + 15, UI_BOLD, lit ? PANEL_INK : WHITE, 350, names[i]);
	}
	panels_hints((const Hint[]){ { "A", "Escolher" }, { "X", "Favorito" }, { "B", "Voltar" } }, 3);
}
