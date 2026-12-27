// Estilo Catálogo: a cara do SteamOS arrumada como um catálogo de filmes. Incluído por screens.inc.
// Início em duas alturas: em cima o jogo escolhido e a fila para voltar a jogar; embaixo os 10 mais abertos e as coleções.

typedef struct {
	const char *name;
	int tab, count, first[3]; // três aparecem empilhados
} Pile;

static int tops[MAX_TOP], top_count, top_sel;
static Pile piles[4];
static int pile_count, pile_sel;
static int detail_sel;
static int detail_from; // tela que abriu os detalhes

// Nestes estilos os programas ficam só na coleção e na aba deles.
static bool programs_apart(void) { return APART; }

// abas da biblioteca nestes estilos, na ordem da tela
static const struct {
	const char *name;
	int tab;
} catalog_tabs[] = { { "JOGOS", 4 }, { "RECENTES", 3 }, { "FAVORITOS", 2 }, { "PROGRAMAS", 1 }, { "HD DO XBOX", ON_DISK }, { "PENDRIVE", ON_STICK } };
enum { CATALOG_TABS = sizeof catalog_tabs / sizeof catalog_tabs[0] };

// Refaz os mais abertos e as coleções. Chamar quando a lista, os favoritos ou os recentes mudarem.
static void arrange_catalog(void)
{
	top_count = rank_items(tops);
	top_sel = top_sel < top_count ? top_sel : 0;
	static const Pile all[] = { { .name = "Favoritos", .tab = 2 }, { .name = "HD do Xbox", .tab = ON_DISK }, { .name = "Pendrive", .tab = ON_STICK },
		{ .name = "Recentes", .tab = 3 }, { .name = "Jogos", .tab = 4 }, { .name = "Programas", .tab = 1 } };
	pile_count = 0;
	// cabem quatro: a última vaga é dos programas, que não aparecem em mais nenhum lugar do início
	const int last = tab_count(1) ? 3 : 4;
	bool used[MAX_ITEMS] = { 0 };
	for (size_t k = 0; k < sizeof all / sizeof all[0]; k++) {
		if (all[k].tab != 1 && pile_count >= last)
			continue;
		Pile p = all[k];
		for (int i = 0; i < count; i++)
			p.count += in_tab(p.tab, i);
		// de preferência capas que nenhuma outra coleção mostrou
		int have = 0;
		for (int again = 0; again < 2; again++)
			for (int i = 0; i < count && have < 3; i++)
				if (in_tab(p.tab, i) && used[i] == again) {
					bool twice = false;
					for (int j = 0; j < have; j++)
						twice |= p.first[j] == i;
					if (!twice)
						p.first[have++] = i;
				}
		for (int j = 0; j < have; j++)
			used[p.first[j]] = true;
		if (p.count)
			piles[pile_count++] = p;
	}
	pile_sel = pile_sel < pile_count ? pile_sel : 0;
}

// o nome no singular do que há na coleção
static const char *pile_kind(const Pile *p)
{
	return p->tab == 1 ? "programa" : "jogo";
}

static int rank_of(int n)
{
	for (int i = 0; i < top_count; i++)
		if (tops[i] == n)
			return i + 1;
	return 0;
}

// o item em destaque na tela inicial, ou -1
static int catalog_item(void)
{
	if (zone == Z_TOP && top_sel < top_count)
		return tops[top_sel];
	if (zone == Z_PILES && pile_sel < pile_count)
		return piles[pile_sel].first[0];
	return selected < shown_count ? shown[selected] : -1;
}

static float mix(float a, float b, float t) { return a + (b - a) * t; }

static const char *upper(char *out, size_t size, const char *s)
{
	size_t n = 0;
	for (; *s && n + 1 < size; s++) {
		const uint8_t c = (uint8_t)*s, before = n ? (uint8_t)out[n - 1] : 0;
		// em UTF-8 as letras acentuadas são 0xC3 e mais um byte
		out[n++] = (char)((c >= 'a' && c <= 'z') || (before == 0xC3 && c >= 0xA0 && c != 0xB7 && c != 0xBF) ? c - 32 : c);
	}
	out[n] = 0;
	return out;
}

// título em letras de pôster: encolhe até a metade antes de cortar; y é o topo das letras
static void poster(float x, float y, UiFont font, float size, float max, const char *name)
{
	char s[128];
	upper(s, sizeof s, name);
	const float w = ui_width(font, s) * size;
	const float fit = w > max ? (max / w < 0.5f ? 0.5f : max / w) : 1;
	const float tall = font == UI_POSTER ? 72 : 35;
	ui_text_sized(x, y + tall * size * (1 - fit) / 2, font, size * fit, WHITE, max, s);
}

// ---- fundo na cor da arte ----

static uint32_t mood_of(int n)
{
	if (n < 0)
		return BG;
	const Cover *b = banner_get(items[n].path), *c = b ? b : cover_get(items[n].path);
	return c && c->mood ? c->mood : art_low[n % 6];
}

// a cor de agora, indo aos poucos para a do jogo escolhido
static uint32_t mood_now(int n)
{
	static float now[3] = { 0x0E, 0x14, 0x1B };
	const uint32_t want = mood_of(n);
	uint32_t c = 0xFF;
	for (int i = 0; i < 3; i++) {
		now[i] += ((float)(want >> (16 - i * 8) & 255) - now[i]) * 0.14f;
		c = c << 8 | (uint32_t)(now[i] + 0.5f);
	}
	return c;
}

static void scene_image(int n, float x, float y, float w, float h, float alpha)
{
	const Cover *b = banner_get(items[n].path);
	if (b) {
		fill_image(&b->texture, (float)b->width / b->height, false, x, y, w, h, 0, fade(WHITE, alpha));
		return;
	}
	const Cover *c = cover_get(items[n].path);
	if (c && c->has_blur)
		fill_image(&c->blur, (float)c->width / c->height, false, x, y, w, h, 0, fade(0xFFB0B0B0, alpha));
}

// Arte à direita, sumindo na cor dela para a esquerda e para baixo. from e over: onde começa a sumir e em quantos pixels.
static uint32_t catalog_scene(int n, float w, float from, float over)
{
	const uint32_t mood = mood_now(n), clear = mood & 0xFFFFFF;
	const float x = 1280 - w, h = w * 9 / 16;
	// a arte cresce até o canto da TV, sem mudar de proporção
	const float more = ui_margin(), top = -more * 9 / 16, full = w + more;
	ui_rect(0, 0, 1280, 720, mood);
	if (n >= 0) {
		const float in = scene_change(n);
		if (scene_before >= 0 && scene_before < count)
			scene_image(scene_before, x, top, full, full * 9 / 16, 1 - in);
		scene_image(n, x, top, full, full * 9 / 16, in);
	}
	ui_hgradient(x - 1, 0, w * 0.58f, h + 1, mood, clear);
	ui_gradient(0, from, 1280, over, clear, mood);
	ui_rect(0, from + over, 1280, 720 - from - over, mood);
	ui_gradient(0, 0, 1280, 90, 0x99080B0F, 0x00080B0F);
	return mood;
}

// imagem do cartão largo: o primeiro print, se o jogo tiver; até ele chegar, o fundo
static void card_art(int n, float x, float y, float w, float h, float radius)
{
	wide(n, x, y, w, h, radius);
	const Cover *c = still < 14 ? NULL : shot_get(items[n].path, 0);
	if (c)
		fill_image(&c->texture, (float)c->width / c->height, false, x, y, w, h, radius, fade(WHITE, (still - 14) / 14.0f));
}

// Capa em pé sem a faixa "XBOX 360" das caixas, que estragaria a parede de capas coladas.
static void clean_tile(int n, float x, float y, float w, float h, float radius, bool star)
{
	const Cover *c = cover_get(items[n].path);
	if (!c || !c->boxart) {
		tile(n, x, y, w, h, radius, star);
		return;
	}
	const float top = 0.145f, art = (float)c->width / (c->height * (1 - top)), want = w / h;
	const float pu = want < art ? want / art : 1, pv = want < art ? 1 - top : (1 - top) * art / want;
	ui_image(&c->texture, x, y, w, h, (1 - pu) / 2, top, (1 + pu) / 2, top + pv, radius, WHITE);
	if (star && find(favs, fav_count, items[n].path) >= 0) {
		ui_circle(x + w - 20, y + 20, 28, 0x90000000);
		ui_icon(ICON_STAR_FULL, x + w - 28, y + 12, 16, YELLOW);
	}
}

// ---- textos do jogo ----

static float info_line(int n, float x, float y)
{
	char line[96];
	ui_icon(ICON_PLAY, x, y + 2, 15, 0xFF59BF40);
	x += 25;
	x += ui_text(x, y, UI_TINY, 0xFFDCDEDF, 0, upper(line, sizeof line, played(n))) + 24;
	const int d = drive_of(items[n].path);
	x += ui_text(x, y, UI_TINY, 0xFFDCDEDF, 0,
		upper(line, sizeof line, !strncmp(items[n].path, "dvd:", 4) ? "Leitor de disco" : d >= 0 ? drives[d].label : "HD do Xbox")) + 24;
	if (find(favs, fav_count, items[n].path) >= 0) {
		ui_icon(ICON_STAR_FULL, x, y, 18, 0xFFFFC83D);
		x += 25 + ui_text(x + 25, y, UI_TINY, 0xFFDCDEDF, 0, "FAVORITO");
	}
	return x;
}

// nome, posição entre os mais abertos e a linha de baixo; down: 0 em cima, 1 na parte de baixo do início
static void game_head(int n, float down)
{
	poster(48, mix(77, 44, down), UI_POSTER, mix(1, 60 / 84.0f, down), 980, items[n].name);
	const float y = mix(172, 113, down);
	const int rank = rank_of(n);
	if (rank) {
		char line[16];
		snprintf(line, sizeof line, "Nº %d", rank);
		const float w = ui_width(UI_SMALLB, line) + 16;
		ui_round(48, y, w, 24, 3, ACCENT, ACCENT);
		ui_text(56, y + 3, UI_SMALLB, 0xFF0A0F14, 0, line);
		ui_text(58 + w, y + 1, UI_BOLD, WHITE, 0, "entre os seus mais abertos");
	}
	info_line(n, 48, y + (rank ? 34 : 4));
}

// ---- início ----

static void card_ring(float x, float y, float w, float h)
{
	ui_shadow(x, y + 14, w, h, 5, 34, 0xB0000000);
	ui_ring(x, y, w, h, 5, 0, 4, WHITE);
}

static void draw_tops(float y, uint32_t mood)
{
	static float scroll;
	const float step = 236, whole = top_count * step + (top_count == MAX_TOP ? 72 : 0) - 16, most = whole > 1184 ? whole - 1184 : 0;
	const float want = top_sel * step > most ? most : top_sel * step;
	scroll += (want - scroll) * 0.25f;
	// os números primeiro, para ficarem atrás de todas as capas
	for (int pass = 0; pass < 2; pass++)
		for (int k = 0; k < top_count; k++) {
			// o 10 tem dois algarismos e pede mais espaço
			const float x = 48 + k * step + (k == 9 ? 72 : 0) - scroll;
			const bool lit = zone == Z_TOP && k == top_sel;
			if (x < -300 || x > 1340)
				continue;
			if (pass) {
				if (lit)
					card_ring(x + 76, y, 144, 175);
				else
					ui_shadow(x + 76, y + 6, 144, 175, 5, 16, 0x80000000);
				clean_tile(tops[k], x + 76, y, 144, 175, 5, false);
				continue;
			}
			char number[12];
			snprintf(number, sizeof number, "%d", k + 1);
			const float left = x + 92 - ui_width(UI_RANK, number);
			ui_text(left, y + 1, UI_RANK, lit ? WHITE : mood, 0, number);
			if (!lit)
				ui_text(left, y + 1, UI_RANK_LINE, 0xFF8B96A3, 0, number);
		}
}

static void draw_piles(float y)
{
	for (int k = 0; k < pile_count; k++) {
		const Pile *p = &piles[k];
		const float x = 48 + k * 300, w = 284, h = 162;
		if (zone == Z_PILES && k == pile_sel)
			ui_ring(x, y, w, h, 5, 0, 4, WHITE);
		ui_round(x, y, w, h, 5, 0x1FFFFFFF, 0x1FFFFFFF);
		for (int back = p->count < 3 ? p->count - 1 : 2; back >= 0; back--) {
			const float cw = 108 - back * 13, ch = 131 - back * 16, cx = x + w - 12 - back * 34 - cw, cy = y + 16 + back * 8;
			ui_shadow(cx, cy + 4, cw, ch, 4, 12, 0x99000000);
			clean_tile(p->first[back], cx, cy, cw, ch, 4, false);
		}
		char line[24];
		snprintf(line, sizeof line, "%d %s%s", p->count, pile_kind(p), p->count == 1 ? "" : "s");
		ui_text(x + 14, y + 104, UI_BOLD, WHITE, 106, p->name);
		ui_text(x + 14, y + 130, UI_SMALL, 0xFFDCDEDF, 106, line);
	}
}

// sem nenhum jogo, sobram as coleções (os programas)
static void catalog_zone(void)
{
	if (!shown_count && pile_count)
		zone = Z_PILES;
}

static void home_catalog(void)
{
	catalog_zone();
	static float down; // 0: parte de cima; 1: parte de baixo
	const bool low = zone == Z_TOP || zone == Z_PILES;
	down += ((low ? 1 : 0) - down) * 0.2f;
	if (down < 0.003f || down > 0.997f)
		down = low ? 1 : 0;
	const int n = catalog_item();
	const uint32_t mood = catalog_scene(n, mix(1040, 800, down), mix(230, 30, down), 220);
	steam_corner();
	if (n < 0) {
		nothing_here(640, 300);
		hints((const Hint[]){ { "Y", "ATUALIZAR" } }, 1, "MENU");
		return;
	}
	if (zone == Z_PILES) {
		char line[48];
		const Pile *p = &piles[pile_sel];
		poster(48, mix(77, 44, down), UI_POSTER, mix(1, 60 / 84.0f, down), 980, p->name);
		snprintf(line, sizeof line, "%d %s%s nesta coleção", p->count, pile_kind(p), p->count == 1 ? "" : "s");
		char big[48];
		ui_text(48, mix(176, 117, down), UI_TINY, 0xFFDCDEDF, 0, upper(big, sizeof big, line));
	} else {
		game_head(n, down);
	}
	const float seen = 1 - down * 3; // os botões somem antes de a fila passar
	if (seen > 0) {
		const char *go = items[n].game ? "Jogar" : "Abrir";
		const float w = ui_width(UI_BOLD, go) + 72, x = 60 + w;
		ui_round(48, 247, w, 48, 4, fade(WHITE, seen), fade(WHITE, seen));
		ui_icon(ICON_PLAY, 70, 261, 20, fade(0xFF0A0F14, seen));
		ui_text(96, 260, UI_BOLD, fade(0xFF0A0F14, seen), 0, go);
		ui_round(x, 247, 149, 48, 4, fade(0x3DFFFFFF, seen), fade(0x3DFFFFFF, seen));
		ui_icon(ICON_INFO, x + 18, 260, 22, fade(WHITE, seen));
		ui_text(x + 50, 260, UI_BOLD, fade(WHITE, seen), 0, "Detalhes");
		if (zone == Z_PLAY)
			ui_ring(card ? x : 48, 247, card ? 149 : w, 48, 4, 3, 3, fade(WHITE, seen));
	}

	const float top = mix(336, 196, down), up = down * 400, lower = 400 - up;
	ui_clip(0, top, 1280, 670 - top);
	if (down < 1 && shown_count) {
		const float move = slide * 140;
		ui_text(48, 348 - up, UI_BOLD, WHITE, 0, "Voltar a jogar");
		for (int i = selected ? selected - 1 : 1; i < shown_count; i++) {
			if (i == selected)
				continue;
			const float x = (i < selected ? 48 - 140 : 408 + (i - selected - 1) * 140) + move;
			if (x > 1280)
				break;
			clean_tile(shown[i], x, 400 - up, 140, 170, 0, false);
		}
		const int main_one = shown[selected];
		ui_shadow(48, 398 - up, 360, 202, 5, 34, 0xB0000000);
		card_art(main_one, 48, 384 - up, 360, 202, 5);
		ui_ring(48, 384 - up, 360, 202, 5, 0, 4, zone == Z_PLAY ? 0x80FFFFFF : WHITE);
	}
	if (top_count) {
		ui_text(48, 202 + lower, UI_BOLD, WHITE, 0, top_count < MAX_TOP ? "Seus mais abertos" : "Seus 10 mais abertos");
		draw_tops(240 + lower, mood);
	}
	if (pile_count) {
		const float y = (top_count ? 454 : 202) + lower;
		ui_text(48, y, UI_BOLD, 0xFFDCDEDF, 0, "Coleções");
		draw_piles(y + 36);
	}
	ui_noclip();
	if (zone == Z_PILES)
		hints((const Hint[]){ { "Y", "ATUALIZAR" }, { "A", "ABRIR" } }, 2, "MENU");
	else
		hints((const Hint[]){ { "Y", "ATUALIZAR" }, { "X", "FAVORITO" },
			{ "A", zone == Z_PLAY && card ? "DETALHES" : items[n].game ? "JOGAR" : "ABRIR" } }, 3, "MENU");
}

// ---- biblioteca: parede de capas, com o escolhido num cartão por cima ----

static bool catalog_tab_shown(int k)
{
	return !k || catalog_tabs[k].tab == tab || tab_count(catalog_tabs[k].tab);
}

static void library_catalog(void)
{
	static float scroll;
	const Grid *g = &grids[STYLE_CATALOG];
	const int n = selected < shown_count ? shown[selected] : -1;
	still++;
	if (n >= 0)
		scene_change(n);
	const uint32_t mood = mood_now(n);
	ui_rect(0, 0, 1280, 720, mood);
	poster(48, 27, UI_POSTER_SMALL, 1, 300, "Biblioteca");
	float x = 48 + ui_width(UI_POSTER_SMALL, "BIBLIOTECA") + 34;
	for (int k = 0; k < CATALOG_TABS; k++) {
		if (!catalog_tab_shown(k))
			continue;
		char line[32];
		const bool on = catalog_tabs[k].tab == tab;
		snprintf(line, sizeof line, "%s %d", catalog_tabs[k].name, tab_count(catalog_tabs[k].tab));
		const float w = ui_text(x, 35, UI_TINY, on ? WHITE : 0xFFC3C8CE, 0, line);
		if (on)
			ui_rect(x, 59, w, 3, ACCENT);
		x += w + 24;
	}
	steam_corner();

	const int row = selected / g->columns, rows = (shown_count + g->columns - 1) / g->columns;
	const float seen = g->bottom - g->y, most = rows * g->dy - seen;
	float want = scroll;
	want = (row + 1) * g->dy - want > seen ? (row + 1) * g->dy - seen : want;
	want = row * g->dy < want ? row * g->dy : want;
	want = want > most ? most : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.35f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;

	ui_clip(0, g->top, 1280, g->bottom - g->top);
	for (int i = 0; i < shown_count; i++) {
		const float y = g->y + i / g->columns * g->dy - scroll;
		if (y + g->dy > g->top && y < g->bottom)
			clean_tile(shown[i], g->x + i % g->columns * g->dx, y, g->w, g->h, 0, true);
	}
	ui_rect(0, g->top, 1280, g->bottom - g->top, 0x57080B0F);
	if (n < 0) {
		nothing_here(640, 300);
	} else {
		const float w = 372, h = 326;
		float cx = selected % g->columns * g->dx - 95, cy = g->y + row * g->dy - scroll - 52;
		cx = cx < 16 ? 16 : cx > 1280 - w - 16 ? 1280 - w - 16 : cx;
		cy = cy < g->top + 12 ? g->top + 12 : cy > g->bottom - h - 14 ? g->bottom - h - 14 : cy;
		ui_shadow(cx, cy + 20, w, h, 6, 50, 0xD8000000);
		ui_round(cx, cy, w, h, 6, mood, mood);
		card_art(n, cx, cy, w, 215, 6);
		ui_rect(cx, cy + 209, w, 7, mood); // cobre os cantos redondos de baixo da imagem
		ui_ring(cx, cy, w, h, 6, 0, 4, WHITE);
		poster(cx + 18, cy + 228, UI_POSTER_SMALL, 0.675f, w - 36, items[n].name);
		char line[64];
		const int d = drive_of(items[n].path);
		float end = cx + 18 + ui_text(cx + 18, cy + 264, UI_TINY, 0xFFDCDEDF, 0, upper(line, sizeof line, played(n)));
		if (find(favs, fav_count, items[n].path) >= 0)
			ui_icon(ICON_STAR_FULL, end + 10, cy + 263, 18, 0xFFFFC83D);
		ui_icon(ICON_DATABASE, cx + 18, cy + 290, 18, 0xFFDCDEDF);
		ui_text(cx + 45, cy + 291, UI_TINY, 0xFFDCDEDF, 0,
			upper(line, sizeof line, !strncmp(items[n].path, "dvd:", 4) ? "Leitor de disco" : d >= 0 ? drives[d].label : "HD do Xbox"));
		ui_circle(cx + w - 40, cy + h - 40, 44, WHITE);
		ui_icon(ICON_PLAY, cx + w - 50, cy + h - 51, 22, 0xFF0A0F14);
	}
	ui_noclip();
	hints((const Hint[]){ { "LB RB", "ABAS" }, { "START", "DETALHES" }, { "X", "FAVORITO" }, { "B", "VOLTAR" },
		{ "A", n >= 0 && !items[n].game ? "ABRIR" : "JOGAR" } }, 5, NULL);
	hint(48, 695, &(Hint){ "BACK", "MENU" });
}

// ---- detalhes do jogo ----

enum { DETAIL_PLAY, DETAIL_STAR, DETAIL_NAME, DETAIL_COVER, DETAIL_BANNER, DETAIL_MORE, DETAIL_ITEMS };

static void details_catalog(int n, bool from_library)
{
	catalog_scene(n, 1040, 60, 460);
	steam_corner();
	ui_icon(ICON_BACK, 48, 28, 22, WHITE);
	ui_text(80, 31, UI_TINY, WHITE, 0, from_library ? "BIBLIOTECA" : "VOLTAR A JOGAR");
	game_head(n, 0);
	const char *const names[DETAIL_ITEMS] = { items[n].game ? "Jogar" : "Abrir",
		find(favs, fav_count, items[n].path) >= 0 ? "Tirar dos favoritos" : "Favoritar", "Mudar o nome", "Trocar a capa", "Trocar o fundo", "Mais opções" };
	static const UiIcon icons[DETAIL_ITEMS] = { ICON_PLAY, ICON_STAR, ICON_KEYBOARD, ICON_PHOTO, ICON_DESKTOP, ICON_DOTS };
	for (int i = 0; i < DETAIL_ITEMS; i++) {
		const float y = 255 + i * 58;
		const bool lit = i == detail_sel;
		if (lit)
			ui_round(48, y, 340, 52, 4, WHITE, WHITE);
		const uint32_t ink = lit ? 0xFF0A0F14 : WHITE;
		ui_icon(i == DETAIL_STAR && find(favs, fav_count, items[n].path) >= 0 ? ICON_STAR_FULL : icons[i], 66, y + 15, 22, ink);
		ui_text(102, y + 15, UI_BOLD, ink, 270, names[i]);
	}
	int at = 0;
	for (int i = 0; i < SHOTS && at < 4 && still >= 8; i++) {
		const Cover *c = shot_get(items[n].path, i);
		if (!c)
			continue;
		const float x = 572 + at % 2 * 336, y = 262 + at / 2 * 194;
		at++;
		ui_shadow(x, y + 8, 324, 182, 5, 22, 0x99000000);
		fill_image(&c->texture, (float)c->width / c->height, false, x, y, 324, 182, 5, fade(WHITE, (still - 8) / 14.0f));
	}
	hints((const Hint[]){ { "B", "VOLTAR" }, { "A", "ESCOLHER" } }, 2, "MENU");
}
