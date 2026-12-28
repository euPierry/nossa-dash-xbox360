// Estilo Estante: os jogos são caixas numa prateleira, com a lombada à mostra, e a parede toma a cor do escolhido.
// As listas do início e a ordem de LB e RB são as mesmas do estilo Painéis. Incluído por main.c.

#define SHELF_INK 0xFF17130F
#define PROGRAM_WALL 0xFF59636C

// ---- cores ----

// a cor viva da caixa, da capa ou do fundo; antes de a imagem chegar, uma fixa
static uint32_t box_colour(int n)
{
	const Cover *c = cover_get(items[n].path);
	if (!c || !c->vivid)
		c = banner_get(items[n].path);
	return c && c->vivid ? c->vivid : art_top[n % 6];
}

// a cor da parede, indo aos poucos para a do escolhido
static uint32_t wall_now(uint32_t want)
{
	static float now[3] = { 0x59, 0x63, 0x6C };
	uint32_t c = 0xFF;
	for (int i = 0; i < 3; i++) {
		now[i] += ((float)(want >> (16 - i * 8) & 255) - now[i]) * 0.16f;
		c = c << 8 | (uint32_t)(now[i] + 0.5f);
	}
	return c;
}

// ---- peças ----

// Título largo que cabe em max; mid é o meio das letras. Com center, x é o centro.
static void wide_title(float x, float mid, float size, float max, uint32_t argb, bool center, const char *name)
{
	char s[128];
	upper(s, sizeof s, name);
	const float w = ui_width(UI_WIDE, s) * size, fit = w > max ? (max / w < 0.3f ? 0.3f : max / w) : 1;
	const float real = w * fit < max ? w * fit : max;
	// a folga evita o corte quando o título encolhido dá exatamente em max
	ui_text_sized(center ? x - real / 2 : x, mid - 33 * size * fit, UI_WIDE, size * fit, argb, max + 2, s);
}

// as áreas à esquerda e o relógio à direita; only_corner: só o canto direito
static void shelf_top(bool only_corner, float y)
{
	float x = 48;
	for (int i = 0; i < AREAS && !only_corner; i++) {
		const bool on = i == area_now();
		const float w = ui_text(x, y + 6, on ? UI_BOLD : UI_BODY, WHITE, 0, areas[i].name);
		if (on)
			ui_rect(x, y + 34, w, 4, WHITE);
		x += w + 26;
	}
	avatar(1200, y, 32, 16);
	const float w = ui_width(UI_NAME, clock_text());
	ui_text(1186 - w, y + 3, UI_NAME, WHITE, 0, clock_text());
	ui_icon(ICON_WIFI, 1186 - w - 38, y + 4, 24, online(NULL) ? WHITE : 0x60FFFFFF);
}

static void shelf_hints(float y, const Hint *list, int n)
{
	float x = 1232;
	for (int i = n - 1; i >= 0; i--) {
		float w = ui_width(UI_SMALLB, list[i].button) + 14;
		w = w < 28 ? 28 : w;
		x -= ui_width(UI_BODY, list[i].text);
		ui_text(x, y + 3, UI_BODY, WHITE, 0, list[i].text);
		x -= w + 9;
		ui_round(x, y, w, 28, 5, WHITE, WHITE);
		centered(x + w / 2, y + 5, UI_SMALLB, SHELF_INK, 0, list[i].button);
		x -= 24;
	}
}

// a frente da tábua: um fio de luz em cima e a sombra embaixo
static void board(float y, float h, uint32_t colour)
{
	ui_rect(0, y, 1280, h, colour);
	ui_gradient(0, y, 1280, 5, 0x57FFFFFF, 0x1FFFFFFF);
	ui_gradient(0, y + 5, 1280, h - 5, 0x6B000000, 0x94000000);
}

// o brilho da lateral de plástico, do lado esquerdo da caixa
static void box_edge(float x, float y, float w, float h, float radius)
{
	ui_round(x, y, w, h, radius, 0x50FFFFFF, 0x38FFFFFF);
	ui_hgradient(x + 1, y + radius, w * 0.5f, h - 2 * radius, 0x40FFFFFF, 0x00FFFFFF);
}

static void case_front(int n, float x, float y, float w, float h, uint32_t colour)
{
	const float s = w / 300;
	ui_shadow(x, y + 24 * s, w, h, 8 * s, 50 * s, 0x99000000);
	ui_ring(x, y, w, h, 8 * s, 0, 2, 0x4DFFFFFF);
	ui_round(x, y, w, h, 8 * s, shade(colour, 0.5f), shade(colour, 0.42f));
	clean_tile(n, x + 12 * s, y + 6 * s, 282 * s, h - 12 * s, 4 * s, false);
	box_edge(x, y, 12 * s, h, 6 * s);
}

// O disco com a arte do jogo impressa.
static void disc(int n, float x, float y, float size, uint32_t hole)
{
	const float in = size * 0.038f, art = size - 2 * in, cx = x + size / 2, cy = y + size / 2;
	ui_shadow(x, y + size * 0.05f, size, size, size / 2, size * 0.1f, 0x73000000);
	ui_round(x, y, size, size, size / 2, 0xFFFAFAFC, 0xFFB4BAC2);
	const Cover *b = banner_get(items[n].path), *c = b ? b : cover_get(items[n].path);
	if (c)
		fill_image(&c->texture, (float)c->width / c->height, c->boxart, x + in, y + in, art, art, art / 2, WHITE);
	else
		ui_round(x + in, y + in, art, art, art / 2, art_top[n % 6], art_low[n % 6]);
	ui_circle(cx, cy, size * 0.285f, 0x99FFFFFF);
	ui_circle(cx, cy, size * 0.265f, 0xFFD8DCE0);
	ui_circle(cx, cy, size * 0.14f, hole);
}

// A etiqueta branca com o botão e, ao lado, de onde veio e quando.
static void play_label(int n, float x, float y)
{
	const char *go = items[n].game ? "Jogar" : "Abrir";
	ui_shadow(x, y + 5, 364, 62, 5, 16, 0x66000000);
	ui_round(x, y, 364, 62, 5, WHITE, WHITE);
	ui_icon(ICON_PLAY, x + 16, y + 19, 24, SHELF_INK);
	const float at = x + 64 + ui_text(x + 48, y + 17, UI_HEAD, SHELF_INK, 0, go);
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	const float room = x + 364 - at - (star ? 46 : 14);
	ui_text(at, y + 11, UI_SMALLB, SHELF_INK, room, played(n));
	ui_text(at, y + 32, UI_SMALL, SHELF_INK, room, where_from(n));
	if (star)
		ui_icon(ICON_STAR_FULL, x + 326, y + 20, 22, SHELF_INK);
}

// ---- início ----

enum { SPINE = 48 };

// Com jogos para encher a prateleira dos dois lados, ela dá a volta.
static bool shelf_wraps(void) { return shown_count >= 17; }

static void spine(int n, float x)
{
	const uint32_t c = shade(box_colour(n), 0.72f);
	ui_round(x - 1, 301, 48, 308, 4, 0x4D000000, 0x4D000000);
	ui_round(x, 302, 46, 306, 3, c, c);
	clean_tile(n, x, 302, 46, 56, 3, false);
	ui_text_down(x + 13, 368, UI_BOLD, 1, WHITE, 228, items[n].name);
	ui_hgradient(x, 304, 5, 302, 0x60FFFFFF, 0x00FFFFFF);
	ui_hgradient(x + 38, 302, 8, 304, 0x00000000, 0x66000000);
}

// As caixas brancas de uma página: programas ou atalhos.
static void white_box(float x, float up, bool lit, int item, UiIcon icon, const char *name)
{
	const float y = 246 - up, h = 258 + up;
	ui_shadow(x, y + (lit ? 18 : 8), 212, h, 6, lit ? 40 : 16, lit ? 0x99000000 : 0x73000000);
	if (item >= 0 && has_art(item)) {
		clean_tile(item, x, y, 212, h, 6, false);
	} else {
		ui_round(x, y, 212, h, 6, lit ? WHITE : 0xFFF3F3F1, lit ? WHITE : 0xFFF3F3F1);
		ui_icon(icon, x + 54, y + (h - 112) / 2 - 14, 112, 0xFF23282D);
		ui_text(x + 24, y + h - 44, UI_HEAD, 0xFF23282D, 176, name);
	}
	ui_round(x, y, 9, h, 4, 0xFFA9B1B8, 0xFFA9B1B8);
	if (lit)
		ui_ring(x, y, 212, h, 6, 0, 4, WHITE);
}

static void doors_shelf(void)
{
	enum { STEP = 236 };
	static const uint32_t walls[HOME_PAGES] = { 0, 0xFF2F6BB0, 0xFF7A4B8F, PROGRAM_WALL };
	static float scroll, grow;
	static int was = -1, page = -1;
	int n;
	const Door *doors = page_doors(&n);
	const int at = door_sel[home_page];
	const uint32_t wall = wall_now(walls[home_page]);
	grow = was == at && page == home_page ? grow + (1 - grow) * 0.3f : 0;
	const float want = at > 4 ? at - 4 : 0;
	scroll = page == home_page ? scroll + (want - scroll) * 0.3f : want;
	was = at;
	page = home_page;
	ui_rect(0, 0, 1280, 720, wall);
	ui_glow(164 + (at - scroll) * STEP, 303, 760, 460, 0x42FFFFFF);
	shelf_top(false, 30);
	wide_title(48, 142, 1.16f, 1184, WHITE, false, areas[area_now()].name);
	for (int i = 0; i < n; i++) {
		const float x = 58 + (i - scroll) * STEP;
		if (x > -230 && x < 1290)
			white_box(x, i == at ? 32 * grow : 0, i == at, -1, doors[i].icon, doors[i].name);
	}
	board(504, 216, shade(wall, 0.72f));
	ui_text(58, 540, UI_HEAD, WHITE, 1160, doors[at].name);
	ui_text(58, 574, UI_BODY, WHITE, 1160, doors[at].sub);
	shelf_hints(652, (const Hint[]){ { "LB RB", "Trocar de área" }, { "B", "Voltar" }, { "A", "Abrir" } }, 3);
}

static void home_shelf(void)
{
	if (home_page) {
		doors_shelf();
		return;
	}
	static const char *const next_names[] = { "os recentes", "os favoritos", "os mais abertos" };
	fix_panel_list();
	const int n = selected < shown_count ? shown[selected] : -1;
	const uint32_t want = n < 0 ? PROGRAM_WALL : box_colour(n), wall = wall_now(want);
	ui_rect(0, 0, 1280, 720, wall);
	ui_gradient(0, 0, 1280, 242, 0x38000000, 0x00000000);
	ui_glow(640, 303, 760, 520, 0x50FFFFFF);
	shelf_top(false, 30);
	if (n >= 0) {
		wide_title(640, 173, 1.36f, 1184, WHITE, true, items[n].name);
		// as lombadas dos dois lados andam junto com a troca
		for (int side = -1; side <= 1; side += 2)
			for (int i = 1; i <= 10; i++) {
				const int at = selected + side * i;
				if (!shelf_wraps() && (at < 0 || at >= shown_count))
					break;
				const float x = (side < 0 ? 446 - i * SPINE : 946 + (i - 1) * SPINE) + slide * SPINE;
				if (x > -48 && x < 1280)
					spine(shown[((at % shown_count) + shown_count) % shown_count], x);
			}
	}
	ui_gradient(0, 584, 1280, 22, 0x00000000, 0x59000000);
	board(606, 114, shade(wall, 0.72f));
	if (n < 0) {
		nothing_here(640, 300);
		shelf_hints(652, (const Hint[]){ { "Y", "Procurar de novo" }, { "START", "Menu" } }, 2);
		return;
	}
	// a caixa sai da prateleira e o disco desliza de dentro dela
	const float in = 1 - (slide < 0 ? -slide : slide);
	disc(n, 472 + 168 * in, 300, 286, wall);
	case_front(n, 458, 254 + 22 * (1 - in), 300, 364, box_colour(n));

	char line[96];
	int lists = 0, at = 0, after = -1;
	for (int k = 0; k < PANEL_LISTS; k++) {
		if (!panel_list_shown(k))
			continue;
		lists++;
		if (k == panel_list)
			at = lists;
		else if (at && after < 0)
			after = k;
	}
	ui_text(48, 638, UI_HEAD, WHITE, 390, panel_list ? panel_lists[panel_list].name : recent_count ? "Voltar a jogar" : "Seus jogos");
	if (lists < 2)
		snprintf(line, sizeof line, "%d jogo%s na prateleira", shown_count, shown_count == 1 ? "" : "s");
	else if (after > 0)
		snprintf(line, sizeof line, "Prateleira %d de %d, desça para %s", at, lists, next_names[after]);
	else
		snprintf(line, sizeof line, "Prateleira %d de %d, suba para voltar", at, lists);
	ui_text(48, 671, UI_SMALL, WHITE, 390, line);
	play_label(n, 458, 634);
	shelf_hints(652, (const Hint[]){ { "Y", "Abrir caixa" }, { "X", "Favorito" }, { "A", items[n].game ? "Jogar" : "Abrir" } }, 3);
}

// ---- estante inteira ----

// a primeira letra do nome, em maiúscula
static const char *initial(char out[8], int n)
{
	char s[8];
	const char *name = items[n].name;
	snprintf(s, sizeof s, "%.*s", (uint8_t)name[0] >= 0xC0 ? 2 : 1, name);
	return upper(out, 8, s);
}

static void boxes_shelf(uint32_t wall)
{
	enum { COLUMNS = 8, STEP = 172, TOP = 302, W = 116, H = 141 };
	static float scroll, grow;
	static int was = -1;
	grow = was == selected ? grow + (1 - grow) * 0.3f : 0;
	was = selected;
	const int row = selected / COLUMNS, rows = (shown_count + COLUMNS - 1) / COLUMNS;
	float want = scroll;
	want = row * STEP > want + 2 * STEP ? (row - 2) * STEP : want;
	want = row * STEP < want ? row * STEP : want;
	want = want > (rows - 3) * STEP ? (rows - 3) * STEP : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	ui_clip(0, 112, 1280, 564);
	for (int r = 0; r < rows || r < 3; r++) {
		const float y = TOP + r * STEP - scroll;
		if (y < 90 || y > 860)
			continue;
		board(y, 26, shade(wall, 0.72f));
		const int first = r * COLUMNS, last = first + COLUMNS <= shown_count ? first + COLUMNS - 1 : shown_count - 1;
		// de que letra a que letra, menos nas listas que não estão em ordem
		if (first < shown_count && tab != RECENTS && tab != RANKED) {
			char a[8], b[8], line[24];
			snprintf(line, sizeof line, "%s a %s", initial(a, shown[first]), initial(b, shown[last]));
			ui_text(48, y + 5, UI_SMALLB, WHITE, 0, line);
		}
	}
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < shown_count; i++) {
			if ((i == selected) != (pass == 1))
				continue;
			const float s = pass ? 1 + 0.258f * grow : 1, w = W * s, h = H * s;
			const float x = 58 + i % COLUMNS * 148 - (w - W) / 2, y = TOP + i / COLUMNS * STEP - scroll - h + (pass ? 4 : 0);
			if (y > 720 || y + h < 60)
				continue;
			ui_shadow(x, y + (pass ? 16 : 6), w, h, 5, pass ? 40 : 12, pass ? 0xB0000000 : 0x73000000);
			clean_tile(shown[i], x, y, w, h, 5, !pass);
			ui_hgradient(x + 1, y + 4, 5, h - 8, 0x8CFFFFFF, 0x0DFFFFFF);
			if (pass && !on_lists)
				ui_ring(x, y, w, h, 5, 0, 4, WHITE);
		}
	ui_noclip();
	const int n = shown[selected];
	float x = 58 + selected % COLUMNS * 148 - 72, y = TOP + 8 + row * STEP - scroll;
	x = x < 48 ? 48 : x > 932 ? 932 : x;
	y = y > 620 ? 620 : y;
	ui_shadow(x, y + 7, 300, 54, 4, 20, 0x80000000);
	ui_round(x, y, 300, 54, 4, WHITE, WHITE);
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	char line[96];
	ui_text(x + 13, y + 7, UI_BOLD, SHELF_INK, star ? 248 : 274, items[n].name);
	if (star)
		ui_icon(ICON_STAR_FULL, x + 268, y + 8, 18, SHELF_INK);
	snprintf(line, sizeof line, "%s, %s", played(n), where_from(n));
	ui_text_sized(x + 13, y + 30, UI_SMALL, 0.92f, SHELF_INK, 274, line);
}

static void programs_shelf(void)
{
	enum { STEP = 238 };
	static float scroll, grow;
	static int was = -1;
	grow = was == selected ? grow + (1 - grow) * 0.3f : 0;
	was = selected;
	float want = scroll;
	want = selected > want + 4 ? selected - 4 : want;
	want = selected < want ? selected : want;
	want = want > shown_count - 5 ? shown_count - 5 : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	wide_title(48, 142, 1.16f, 1184, WHITE, false, "Programas");
	for (int i = 0; i < shown_count; i++) {
		const float x = 58 + (i - scroll) * STEP;
		if (x > -230 && x < 1290)
			white_box(x, i == selected ? 32 * grow : 0, i == selected, shown[i], item_icon(shown[i]), items[shown[i]].name);
	}
	board(504, 216, 0xFF3F474E);
	play_label(shown[selected], 58, 536);
	ui_text(446, 545, UI_BOLD, WHITE, 780, items[shown[selected]].name);
	char line[48];
	snprintf(line, sizeof line, "Programa %d de %d", selected + 1, shown_count);
	ui_text(446, 571, UI_BODY, WHITE, 780, line);
}

static void library_shelf(void)
{
	const int n = selected < shown_count ? shown[selected] : -1;
	const bool programs = tab == PROGRAMS;
	const uint32_t wall = wall_now(programs || n < 0 ? PROGRAM_WALL : box_colour(n));
	still++;
	if (n >= 0)
		scene_change(n);
	if (programs) {
		ui_rect(0, 0, 1280, 720, wall);
		ui_glow(256 + selected % 5 * 200, 303, 760, 460, 0x42FFFFFF);
		shelf_top(false, 30);
	} else {
		ui_rect(0, 0, 1280, 720, shade(wall, 0.72f));
		ui_gradient(0, 0, 1280, 288, 0x59000000, 0x1F000000);
		ui_gradient(0, 288, 1280, 432, 0x1F000000, 0x59000000);
	}
	if (n < 0) {
		if (!programs)
			shelf_top(false, 24);
		nothing_here(640, 300);
	} else if (programs) {
		programs_shelf();
	} else {
		boxes_shelf(wall);
		shelf_top(false, 24);
	}
	if (!programs)
		list_row(&(ListLook){ 34, 12, 4, 4, UI_BODY, WHITE, 0xCCFFFFFF, 0x33FFFFFF, WHITE, SHELF_INK, false }, 48 - 12, 72);
	const float y = programs ? 652 : 682;
	if (n < 0)
		shelf_hints(y, (const Hint[]){ { "Y", "Procurar de novo" }, { "B", "Voltar" } }, 2);
	else
		shelf_hints(y, (const Hint[]){ { "Y", "Abrir caixa" }, { "X", "Favorito" }, { "B", "Voltar" }, { "A", items[n].game ? "Jogar" : "Abrir" } }, 4);
}

// ---- detalhes: a caixa aberta ----

static void details_shelf(int n, bool from_library)
{
	const uint32_t c = box_colour(n), wall = wall_now(c), dark = shade(c, 0.5f);
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	scene_change(n);
	ui_rect(0, 0, 1280, 720, wall);
	ui_glow(538, 331, 900, 640, 0x48FFFFFF);
	shelf_top(true, 24);
	ui_icon(ICON_BACK, 48, 28, 24, WHITE);
	ui_text(82, 30, UI_BOLD, WHITE, 0, !from_library ? "Prateleira" : tab == PROGRAMS ? "Programas" : "Biblioteca");
	ui_shadow(48, 106, 868, 566, 14, 60, 0x8C000000);
	ui_round(48, 78, 868, 566, 14, dark, dark);
	ui_border(48, 78, 868, 566, 14, 2, 0x38FFFFFF);
	ui_hgradient(474, 80, 9, 562, 0x80000000, 0x38FFFFFF);
	ui_hgradient(483, 80, 9, 562, 0x38FFFFFF, 0x80000000);

	// o encarte: a arte, o nome e as opções
	ui_shadow(64, 100, 398, 534, 4, 18, 0x73000000);
	ui_round(64, 94, 398, 534, 4, WHITE, WHITE);
	const Cover *first = still < 8 ? NULL : shot_get(items[n].path, 0);
	plain_wide(n, 64, 94, 398, 186, 4);
	if (first)
		fill_image(&first->texture, (float)first->width / first->height, false, 64, 94, 398, 186, 4, fade(WHITE, (still - 8) / 14.0f));
	wide_title(82, 315, 0.45f, 362, SHELF_INK, false, items[n].name);
	for (int i = 0; i < DETAIL_ITEMS; i++) {
		const float y = 345 + i * 46;
		const bool lit = i == detail_sel;
		if (lit)
			ui_round(78, y, 370, 46, 4, c, c);
		ui_icon(i == DETAIL_STAR && star ? ICON_STAR_FULL : detail_icons[i], 92, y + 12, 22, lit ? WHITE : SHELF_INK);
		ui_text(128, y + 12, UI_BOLD, lit ? WHITE : SHELF_INK, 310, detail_name(n, i));
	}

	// o disco no lugar dele
	ui_round(504, 94, 396, 534, 4, shade(c, 0.72f), dark);
	ui_border(504, 94, 396, 534, 4, 2, 0x40000000);
	ui_circle(702, 303, 374, 0x4D000000);
	disc(n, 525, 126, 354, dark);
	char line[96];
	ui_text(526, 512, UI_BODY, WHITE, 352, played(n));
	const int rank = rank_of(n);
	float y = 541;
	if (rank) {
		snprintf(line, sizeof line, "Nº %d entre os mais abertos", rank);
		ui_text(526, y, UI_BODY, WHITE, 352, line);
		y += 29;
	}
	snprintf(line, sizeof line, "%s%s", where_from(n), star ? ", nos favoritos" : "");
	ui_text(526, y, UI_BODY, WHITE, 352, line);

	// os prints, como fotos soltas ao lado
	int at = 0;
	for (int i = 0; i < SHOTS && at < 4 && still >= 8; i++) {
		const Cover *s = shot_get(items[n].path, i);
		if (!s)
			continue;
		const float alpha = (still - 8) / 14.0f, x = 948 + at % 2 * 16, top = 84 + at * 140;
		ui_shadow(x, top + 9, 242, 142, 3, 22, fade(0x66000000, alpha));
		ui_round(x, top, 242, 142, 3, fade(WHITE, alpha), fade(WHITE, alpha));
		fill_image(&s->texture, (float)s->width / s->height, false, x + 7, top + 7, 228, 128, 0, fade(WHITE, alpha));
		at++;
	}
	shelf_hints(670, (const Hint[]){ { "X", "Favorito" }, { "B", "Fechar caixa" }, { "A", "Escolher" } }, 3);
}
