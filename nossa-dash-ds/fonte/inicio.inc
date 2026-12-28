// Peças comuns e a tela inicial de cada estilo, nas duas telas. Em cima, a vitrine; embaixo, o que se toca. Incluído por dash.c.

#define STYLE theme
// nestes valem as configurações, os menus e o rodapé do SteamOS
#define STEAMY (STYLE == STYLE_STEAM || STYLE >= STYLE_CATALOG)
#define BG (wearing.bg)
#define TEXT (wearing.text)
#define DIM (wearing.dim)
#define CARD (wearing.card)
#define LINE (wearing.line)
#define ACCENT (wearing.accent)
#define PANEL (wearing.panel)
#define WHITE 0xFFFFFFFFu
#define INK 0xFF10243Au
#define YELLOW 0xFFF5C542u
#define GREEN 0xFF1FA85Au
#define RED 0xFFE0453Au

// ---- onde a caneta pode tocar: cada peça se registra ao ser desenhada ----

enum { HIT_NONE, HIT_GAME, HIT_KEY, HIT_AREA, HIT_LIST, HIT_PLAY, HIT_OPTIONS, HIT_FAVORITE, HIT_MENU, HIT_ROW, HIT_SECTION, HIT_TOP, HIT_LETTER, HIT_SHOT,
	HIT_PILE, HIT_BUTTON };
typedef struct {
	int16_t x, y, w, h;
	int16_t what, arg;
} Hit;
static Hit hits[120];
static int hit_count;
static bool top_on = true, low_on = true; // qual tela está sendo refeita: quase sempre é uma por vez
static int slide_y0, slide_y1;            // as linhas de baixo onde os jogos andam; o resto não muda durante o movimento

static void hit(int x, int y, int w, int h, int what, int arg)
{
	if (low_on && what == HIT_GAME) {
		slide_y0 = y < slide_y0 ? y : slide_y0;
		slide_y1 = y + h > slide_y1 ? y + h : slide_y1;
	}
	if (low_on && hit_count < 120)
		hits[hit_count++] = (Hit){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)what, (int16_t)arg };
}

// ---- estado da tela inicial ----

enum { Z_GAMES, Z_KEYS, Z_TOP, Z_PILES };
enum { GO_HOME, GO_LIBRARY, GO_FAVORITES, GO_PROGRAMS, GO_THEMES, GO_CARTRIDGE, GO_FILES, GO_PADS, GO_WHO, GO_SETTINGS, GO_POWER, GOES };
static const char *const go_names[GOES] = { "Início", "Biblioteca", "Favoritos", "Programas", "Temas", "Cartucho", "Arquivos", "Controles", "Perfil",
	"Configurações", "Energia" };
static const Icon go_icons[GOES] = { ICON_HOME, ICON_GRID, ICON_STAR, ICON_APPS, ICON_BAG, ICON_CARTRIDGE, ICON_FOLDER, ICON_PAD, ICON_USER, ICON_GEAR, ICON_POWER };

static int tab = ALL_GAMES, selected, zone, card;
static int slide; // de -256 ou 256 a zero depois de cada troca de jogo
static int area;  // Início, Biblioteca ou Programas
enum { AREA_HOME, AREA_LIBRARY, AREA_PROGRAMS, AREAS };
static const char *const area_names[AREAS] = { "Início", "Biblioteca", "Programas" };
static const char *const list_names[] = { "Todos", "Recentes", "Favoritos", "Mais abertos" };
static bool on_lists;     // na biblioteca: escolhendo entre Todos, Recentes, Favoritos e Mais abertos

static const uint8_t *keys(int *n)
{
	static const uint8_t all[] = { GO_HOME, GO_LIBRARY, GO_PROGRAMS, GO_THEMES, GO_CARTRIDGE, GO_FILES, GO_WHO, GO_SETTINGS, GO_POWER };
	*n = STYLE == STYLE_TAHOE ? 9 : 8;
	return STYLE == STYLE_TAHOE ? all : all + 1;
}

// ---- peças ----

static const char *clock_text(void)
{
	static char s[8];
	strftime(s, sizeof s, "%H:%M", sys_clock());
	return s;
}

static void battery(int right, int y, uint32_t colour)
{
	bool charging;
	const int level = sys_battery(&charging);
	if (level < 0)
		return;
	const int x = right - 15;
	g_border(x, y, 13, 7, 2, colour);
	g_rect(x + 13, y + 2, 1, 3, colour);
	g_rect(x + 2, y + 2, (9 * level + 50) / 100, 3, charging ? GREEN : level <= 20 ? RED : colour);
}

static void avatar(int x, int y, int size, int radius, int profile)
{
	static const uint32_t top[] = { 0xFF8A5CF6, 0xFF3D8BFF, 0xFF2FBF71, 0xFFF59E2B, 0xFFEF4F6B, 0xFF1FB6C4, 0xFFD6428A, 0xFF7A8594 };
	const uint32_t c = top[profiles[profile].colour & 7];
	g_round(x, y, size, size, radius, c, shade(c, 130));
	char letter[8];
	const char *n = profiles[profile].name;
	int k = 1;
	while (((uint8_t)n[k] & 0xC0) == 0x80)
		k++;
	snprintf(letter, sizeof letter, "%.*s", k > 4 ? 4 : k, n);
	if (letter[0] >= 'a' && letter[0] <= 'z')
		letter[0] = (char)(letter[0] - 32);
	const Font f = size >= 40 ? F_TITLE : size >= 24 ? F_HEAD : F_BOLD;
	g_center(x + size / 2, y + size / 2 - (f == F_TITLE ? 11 : f == F_HEAD ? 9 : 6), f, WHITE, 0, letter);
}

static uint16_t *top_px, *low_px; // o que está sendo desenhado
static bool top_only;             // a biblioteca e os detalhes usam só a tela de cima de cada estilo

typedef struct {
	const char *button, *text;
} Hint;

static int hint_width(const Hint *h)
{
	const int b = g_width(F_TINY, h->button) + 6;
	return (b < 11 ? 11 : b) + 3 + g_width(STEAMY ? F_TINY : F_SMALL, h->text);
}

static void hint(int x, int cy, const Hint *h)
{
	const bool dark = STYLE == STYLE_SWITCH;
	int b = g_width(F_TINY, h->button) + 6;
	b = b < 11 ? 11 : b;
	uint32_t fill = dark ? 0xFF2D2D30 : WHITE, ink = dark ? WHITE : 0xFF000000;
	if (STYLE == STYLE_BLOCKS && !h->button[1]) {
		fill = h->button[0] == 'A' ? 0xFF4FA32A : h->button[0] == 'B' ? 0xFFD0342C : h->button[0] == 'X' ? 0xFF2E6FD0 : 0xFFE0A526;
		ink = WHITE;
	}
	g_round(x, cy - 5, b, 11, 5, fill, fill);
	g_center(x + b / 2, cy - 5, F_TINY, ink, 0, h->button);
	g_text(x + b + 3, cy - (STEAMY ? 5 : 6), STEAMY ? F_TINY : F_SMALL, dark ? TEXT : STYLE == STYLE_TAHOE ? WHITE : 0xE0FFFFFF, 0, h->text);
}

// o rodapé da tela de baixo, terminando à direita; menu: o que o START faz
static void hints(const Hint *list, int n, bool menu)
{
	const int cy = 184;
	if (STYLE == STYLE_STEAM || STYLE == STYLE_CATALOG)
		g_rect(0, 176, 256, 16, 0xFF000000);
	else if (STYLE == STYLE_SWITCH)
		g_rect(8, 175, 240, 1, LINE);
	int x = 248;
	for (int i = n - 1; i >= 0; i--) {
		x -= hint_width(&list[i]);
		hint(x, cy, &list[i]);
		x -= 8;
	}
	if (menu) {
		hint(8, cy, &(Hint){ "START", "Menu" });
		hit(0, 174, 66, 18, HIT_MENU, 0);
	}
}

static const uint32_t art_top[] = { 0xFF3A5F8A, 0xFF5E4A8A, 0xFF3D7A52, 0xFF9A5A2C, 0xFF8A3F55, 0xFF2F7F8C };
static const uint32_t art_low[] = { 0xFF141D29, 0xFF1A1429, 0xFF12231A, 0xFF291A10, 0xFF290F18, 0xFF0E2429 };

static const Picture *cover_of(int n) { return use_covers ? art_get(ART_COVER, items[n].key, items[n].path) : NULL; }
static const Picture *back_of(int n) { return use_covers ? art_get(ART_BACK, items[n].key, items[n].path) : NULL; }

// o ícone que vem dentro da ROM
static void rom_icon(int n, int x, int y, int times)
{
	const uint8_t *tiles = items[n].icon, *pal = tiles + 512;
	for (int py = 0; py < 32; py++) {
		int from = 0, had = 0;
		for (int px = 0; px <= 32; px++) {
			const int at = ((py >> 3) * 4 + (px >> 3)) * 32 + (py & 7) * 4 + ((px & 7) >> 1), v = px < 32 ? tiles[at] >> ((px & 1) * 4) & 15 : 0;
			if (v == had && px < 32)
				continue;
			const int c = pal[had * 2] | pal[had * 2 + 1] << 8;
			if (had) // os pixels iguais vão juntos
				g_rect(x + from * times, y + py * times, (px - from) * times, times, 0xFF000000 | (uint32_t)((c & 31) * 255 / 31) << 16 |
					(uint32_t)((c >> 5 & 31) * 255 / 31) << 8 | (uint32_t)((c >> 10 & 31) * 255 / 31));
			had = v;
			from = px;
		}
	}
}

static void plain_tile(int n, int x, int y, int w, int h, int radius)
{
	const int k = (int)(hash_of(items[n].path) % 6), side = w < h ? w : h, times = side >= 84 ? 2 : 1;
	g_round(x, y, w, h, radius, art_top[k], art_low[k]);
	const bool named = h >= 56 && w >= 50;
	if (items[n].has_icon && side >= 34)
		rom_icon(n, x + (w - 32 * times) / 2, y + (h - 32 * times) / 2 - (named ? 6 : 0), times);
	else
		g_icon(items[n].game ? ICON_PAD : ICON_APPS, x + (w - 20) / 2, y + (h - 20) / 2, 20, WHITE);
	if (named)
		g_center(x + w / 2, y + (h + 32 * times) / 2 - 3, F_TINY, WHITE, w - 6, items[n].name);
}

static void tile(int n, int x, int y, int w, int h, int radius, bool star)
{
	const Picture *c = cover_of(n);
	if (c)
		g_image(&c->image, x, y, w, h, radius, c->strip, 256);
	else
		plain_tile(n, x, y, w, h, radius);
	if (star && is_fav(n)) {
		g_circle(x + w - 8, y + 8, 13, 0xA0000000);
		g_icon(ICON_STAR_FULL, x + w - 13, y + 3, 10, YELLOW);
	}
}

// imagem deitada do jogo: o fundo; sem ele, a parte de dentro da capa
static void wide(int n, int x, int y, int w, int h, int radius)
{
	const Picture *b = back_of(n);
	if (b)
		g_image(&b->image, x, y, w, h, radius, false, 256);
	else
		tile(n, x, y, w, h, radius, false);
}

// ---- a cena: o quadro de cima já pronto, sem os textos. Só é refeito quando o jogo ou o estilo muda ----

static uint16_t *scene;
static uint32_t scene_id;
static bool scene_new; // a cena mudou: a tela de cima troca aos poucos

static void scene_reset(void) { scene_id = 0; }

// true se precisa ser desenhada; quem chama desenha em seguida e termina com scene_show
static bool scene_begin(int n, int kind)
{
	if (!top_on)
		return false;
	const Picture *b = n >= 0 ? back_of(n) : NULL, *c = n >= 0 ? cover_of(n) : NULL;
	const uint32_t id = (n >= 0 ? item_hash(n) : 1u) * 31 + (uint32_t)kind * 8 + (b ? 4 : 0) + (c ? 2 : 0) + 1 + (uint32_t)theme * 977;
	if (id == scene_id)
		return false;
	scene_new = true;
	scene_id = id;
	g_target(scene);
	return true;
}

static void scene_show(void)
{
	g_target(top_px);
	g_copy(scene);
}

static void art_full(int n)
{
	const Picture *b = back_of(n), *c = b ? NULL : cover_of(n);
	if (b)
		g_image(&b->image, 0, 0, 256, 192, 0, false, 256);
	else if (c)
		g_image(&c->image, 0, 0, 256, 192, 0, c->strip, 256);
	else {
		const int k = (int)(hash_of(items[n].path) % 6);
		g_gradient(0, 0, 256, 192, art_top[k], art_low[k]);
		if (items[n].has_icon)
			rom_icon(n, 112, 60, 1);
	}
}

static void art_blurred(int n, int light)
{
	const Picture *c = cover_of(n);
	if (c)
		g_blurred(&c->image, c->strip, light);
	else {
		const int k = (int)(hash_of(items[n].path) % 6);
		g_gradient(0, 0, 256, 192, shade(art_top[k], light), shade(art_low[k], light));
	}
}

static const char *played(int n)
{
	const int r = find(recents, recent_count, item_hash(n));
	return r == 0 ? "Jogado por último" : r > 0 ? "Jogado há pouco tempo" : items[n].game ? "Pronto para jogar" : "Pronto para abrir";
}

static const char *upper(const char *s)
{
	static char to[96];
	size_t n = 0;
	for (; *s && n < sizeof to - 1; s++) {
		const uint8_t c = (uint8_t)*s, before = n ? (uint8_t)to[n - 1] : 0;
		// em UTF-8, os acentos minúsculos vêm depois de C3, 32 acima dos maiúsculos
		to[n++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : before == 0xC3 && c >= 0xA0 && c != 0xB7 ? c - 32 : c);
	}
	to[n] = 0;
	return to;
}

// Texto em várias linhas; devolve quantas. draw falso: só conta.
static int paragraph(int x, int y, Font font, uint32_t argb, int w, int step, int max, const char *s, bool center, bool draw)
{
	char line[128];
	int lines = 0;
	while (*s && lines < max) {
		size_t end = 0, n = 0;
		while (s[n] && n < sizeof line - 1) {
			while (s[n] && s[n] != ' ' && n < sizeof line - 1)
				n++;
			snprintf(line, sizeof line, "%.*s", (int)n, s);
			if (g_width(font, line) > w && end)
				break;
			end = n;
			while (s[n] == ' ')
				n++;
		}
		// na última linha permitida vai tudo o que sobrou, cortado com reticências
		snprintf(line, sizeof line, "%.*s", lines == max - 1 ? 127 : (int)end, s);
		if (draw && center)
			g_center(x + w / 2, y + lines * step, font, argb, w, line);
		else if (draw)
			g_text(x, y + lines * step, font, argb, w, line);
		lines++;
		s += end;
		while (*s == ' ')
			s++;
	}
	return lines;
}

static void nothing_here(void)
{
	g_center(128, 70, F_HEAD, TEXT, 0, "Nada por aqui ainda");
	g_center(128, 92, F_SMALL, DIM, 0, "Copie os jogos para a pasta Jogos do cartão");
	g_center(128, 104, F_SMALL, DIM, 0, "e escolha Procurar jogos, em Configurações.");
}

static int glide(int v) { return slide * v / 256; }

static const Hint game_hints[] = { { "X", "Favorito" }, { "Y", "Detalhes" }, { "A", "Jogar" } };
static const Hint key_hints[] = { { "L R", "Área" }, { "A", "Abrir" } };

static void home_hints(void)
{
	if (zone == Z_KEYS || zone == Z_PILES || !shown_count)
		hints(key_hints, 2, true);
	else
		hints(game_hints, 3, true);
}

// as fotos do jogo escolhido
static int shots(int n, int x, int y, int w, int h, int gap, int radius)
{
	int at = 0;
	for (int i = 0; i < 2; i++) {
		const Picture *p = use_covers ? art_get(i ? ART_SHOT_LOW : ART_SHOT_TOP, items[n].key, items[n].path) : NULL;
		if (!p)
			continue;
		const int px = x + at++ * (w + gap);
		g_image(&p->image, px, y, w, h, radius, false, 256);
		hit(px, y, w, h, HIT_SHOT, i);
	}
	return at;
}

// ---- Tahoe ----

static void glass(int x, int y, int w, int h, int radius)
{
	g_round(x, y, w, h, radius, 0x66FFFFFF, 0x52FFFFFF);
	g_border(x, y, w, h, radius, 0x90FFFFFF);
}

static uint16_t *paper_px[2]; // o papel de parede pronto, metade em cada tela
static char paper_of[34];

static void paper_free(void)
{
	for (int s = 0; s < 2; s++) {
		free(paper_px[s]);
		paper_px[s] = NULL;
	}
}

static void wallpaper(int which)
{
	char want[34];
	snprintf(want, sizeof want, "%d%s", own_paper, skin);
	if (strcmp(want, paper_of) || !paper_px[0]) {
		snprintf(paper_of, sizeof paper_of, "%s", want);
		Picture p = { 0 };
		char path[200];
		if (own_paper)
			snprintf(path, sizeof path, "%s/NossaDash/temas/%s/papel.jpg", sys_root, skin);
		else
			snprintf(path, sizeof path, "%s/NossaDash/sistema/papel.jpg", sys_root);
		const bool ok = picture_load(path, 256, 256, &p);
		// a imagem ocupa as duas telas, como se fossem uma janela só
		for (int s = 0; s < 2; s++) {
			if (!paper_px[s])
				paper_px[s] = malloc(SCREEN_W * SCREEN_H * 2);
			if (!paper_px[s])
				return;
			g_target(paper_px[s]);
			g_gradient(0, 0, 256, 192, s ? 0xFF4FA3E6 : 0xFF1C6FD0, s ? 0xFFA8DCF4 : 0xFF4FA3E6);
			if (ok)
				g_image(&p.image, 0, s ? -192 : 0, 256, 384, 0, false, 256);
		}
		image_free(&p.image);
		g_target(which == TOP ? top_px : low_px);
	}
	g_copy(paper_px[which]);
}

static void menu_bar(void)
{
	static const char *const days[] = { "dom.", "seg.", "ter.", "qua.", "qui.", "sex.", "sáb." };
	static const char *const months[] = { "jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez" };
	const struct tm *t = sys_clock();
	char line[40];
	g_rect(0, 0, 256, 15, 0x30FFFFFF);
	g_icon(ICON_DS, 5, 0, 14, WHITE);
	g_text(21, 1, F_BOLD, WHITE, 0, "Nossa Dash");
	snprintf(line, sizeof line, "%s %d %s  %s", days[t->tm_wday % 7], t->tm_mday, months[t->tm_mon % 12], clock_text());
	battery(253, 4, WHITE);
	g_right(233, 1, F_BOLD, WHITE, line);
}

static void dock(int focus, int open)
{
	static const uint32_t top[GOES] = { 0xFF4DB5FF, 0xFFB58BFF, 0xFFFFC84A, 0xFF4FD6C4, 0xFFFF6F61, 0xFFFFB84A, 0xFF6FD9FF, 0xFFFF7FA6, 0xFFFF9F6B, 0xFFAAB4C0, 0xFF4A5563 };
	static const uint32_t low[GOES] = { 0xFF0A6CF0, 0xFF6A3DF0, 0xFFE09A00, 0xFF0E9A88, 0xFFD92B2B, 0xFFF57C10, 0xFF1B9FE6, 0xFFEA2F63, 0xFFE0561C, 0xFF69747F, 0xFF1F2732 };
	int n;
	const uint8_t *k = keys(&n);
	const int cell = 25, w = n * cell + 9;
	int x = (256 - w) / 2;
	glass(x, 157, w, 32, 11);
	x += 6;
	for (int i = 0; i < n; i++, x += cell) {
		const bool lit = i == focus;
		const int s = lit ? 27 : 22, y = 183 - s, px = x + (22 - s) / 2;
		g_round(px, y, s, s, 6, top[k[i]], low[k[i]]);
		g_border(px, y, s, s, 6, 0x50FFFFFF);
		g_icon(go_icons[k[i]], px + (s - 14) / 2, y + (s - 14) / 2, 14, WHITE);
		if (k[i] == open)
			g_circle(x + 11, 186, 3, INK);
		if (lit) {
			const int lw = g_width(F_SMALLB, go_names[k[i]]) + 12;
			int lx = x + 11 - lw / 2;
			lx = lx < 4 ? 4 : lx + lw > 252 ? 252 - lw : lx;
			g_round(lx, y - 17, lw, 14, 7, 0xF4FFFFFF, 0xF4EAF6FF);
			g_center(lx + lw / 2, y - 16, F_SMALLB, INK, 0, go_names[k[i]]);
		}
		hit(x - 2, 157, cell, 35, HIT_KEY, i);
	}
}

static void home_tahoe(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		wallpaper(TOP);
		g_target(scene);
		wallpaper(TOP);
		if (n >= 0) {
			g_shadow(10, 24, 236, 158, 16, 10, 0x90042548);
			wide(n, 10, 22, 236, 160, 16);
			g_ring(10, 22, 236, 160, 16, 0, 2, 0xE0FFFFFF);
			// começa transparente, então os cantos de cima não aparecem
			g_round(10, 92, 236, 90, 16, 0x00000000, 0xE8000000);
		} else {
			glass(10, 22, 236, 160, 16);
		}
	}
	scene_show();
	menu_bar();
	if (n >= 0) {
		g_text(22, 146, F_HEAD, WHITE, 150, items[n].name);
		g_text(22, 163, F_SMALL, 0xE0FFFFFF, 0, played(n));
		g_round(184, 150, 52, 22, 11, WHITE, WHITE);
		g_icon(ICON_PLAY, 190, 156, 10, INK);
		g_text(203, 154, F_BOLD, INK, 0, items[n].game ? "Jogar" : "Abrir");
		if (is_fav(n))
			g_icon(ICON_STAR_FULL, 226, 28, 14, YELLOW);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	wallpaper(BOTTOM);
	static const char *const days[] = { "DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SÁB" };
	static const char *const months[] = { "janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro" };
	const struct tm *t = sys_clock();
	char line[48];
	glass(8, 7, 118, 50, 12);
	g_text(16, 11, F_TINY, 0xFFD6283F, 0, days[t->tm_wday % 7]);
	snprintf(line, sizeof line, "%d", t->tm_mday);
	g_text(16, 20, F_TITLE, INK, 0, line);
	g_text(16, 43, F_TINY, DIM, 0, months[t->tm_mon % 12]);
	g_right(120, 13, F_CLOCK, INK, clock_text());
	glass(130, 7, 118, 50, 12);
	uint32_t free_mb = 0, total_mb = 0;
	const bool disk = sys_card(&free_mb, &total_mb) && total_mb;
	g_round(138, 13, 19, 19, 5, 0xFF6FD9FF, 0xFF1B9FE6);
	g_icon(ICON_DATABASE, 140, 15, 14, WHITE);
	g_text(162, 11, F_SMALLB, INK, 0, "Cartão SD");
	if (disk)
		snprintf(line, sizeof line, "%u,%u GB livres", (unsigned)(free_mb / 1024), (unsigned)(free_mb % 1024 * 10 / 1024));
	else
		snprintf(line, sizeof line, "Lendo...");
	g_text(162, 22, F_SMALL, DIM, 0, line);
	g_round(138, 43, 102, 6, 3, 0x2A102438, 0x2A102438);
	if (disk)
		g_round(138, 43, 6 + (int)(96 * (uint64_t)(total_mb - free_mb) / total_mb), 6, 3, 0xFF2F95FF, 0xFF0A6CF0);
	for (int k = -1; k < 5 && n >= 0; k++) {
		const int i = selected + k;
		if (i < 0 || i >= shown_count)
			continue;
		const int x = 12 + k * 66 + glide(66);
		if (x > 256 || x < -60)
			continue;
		const bool lit = !k && zone == Z_GAMES;
		g_shadow(x, 72, 58, 58, 10, 5, 0x60042548);
		tile(shown[i], x, 70, 58, 58, 10, true);
		if (lit)
			g_ring(x, 70, 58, 58, 10, 0, 2, WHITE);
		hit(x, 66, 62, 66, HIT_GAME, i);
	}
	if (zone == Z_GAMES && n >= 0) {
		int x = 12;
		for (int i = 0; i < 3; i++) {
			const Hint h = { i == 0 ? "A" : i == 1 ? "Y" : "X", i == 0 ? "Abrir" : i == 1 ? "Detalhes" : "Favoritar" };
			hint(x, 143, &h);
			x += hint_width(&h) + 12;
		}
	}
	dock(zone == Z_KEYS ? card : -1, GO_HOME);
}

// ---- SteamOS ----

static void corner(uint32_t colour)
{
	avatar(236, 5, 14, 2, profile_now);
	battery(231, 9, colour);
	g_right(212, 5, F_NAME, colour, clock_text());
}

static void areas_text(int x, int y, Font font)
{
	for (int k = 0; k < AREAS; k++) {
		const int w = g_text(x, y, font, k == area ? TEXT : fade(TEXT, 110), 0, area_names[k]);
		hit(x - 4, y - 4, w + 8, 22, HIT_AREA, k);
		x += w + 11;
	}
}

static void door_bar(int y, int h)
{
	int n;
	const uint8_t *k = keys(&n);
	int x = 8, named = -1;
	if (zone == Z_KEYS)
		named = card;
	const int extra = named >= 0 ? g_width(F_SMALLB, go_names[k[named]]) + 5 : 0, w = (240 - extra - (n - 1) * 4) / n;
	for (int i = 0; i < n; i++) {
		const bool lit = i == named;
		const int bw = w + (lit ? extra : 0);
		g_round(x, y, bw, h, 3, lit ? WHITE : 0x24FFFFFF, lit ? WHITE : 0x24FFFFFF);
		g_icon(go_icons[k[i]], lit ? x + 5 : x + (bw - 14) / 2, y + (h - 14) / 2, 14, lit ? 0xFF0E141B : WHITE);
		if (lit)
			g_text(x + 22, y + (h - 12) / 2, F_SMALLB, 0xFF0E141B, 0, go_names[k[i]]);
		hit(x - 2, y - 2, bw + 4, h + 4, HIT_KEY, i);
		x += bw + 4;
	}
}

static void home_steam(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		if (n >= 0)
			art_blurred(n, 150);
		else
			g_rect(0, 0, 256, 192, BG);
		g_gradient(0, 96, 256, 96, fade(BG, 0), BG);
		if (n >= 0) {
			g_shadow(12, 28, 232, 118, 4, 12, 0xD0000000);
			wide(n, 12, 26, 232, 120, 4);
			g_ring(12, 26, 232, 120, 4, 1, 1, WHITE);
		}
	}
	scene_show();
	g_text(12, 5, F_NAME, WHITE, 0, area == AREA_PROGRAMS ? "Programas" : area == AREA_LIBRARY ? "Biblioteca" : "Jogos recentes");
	corner(WHITE);
	if (n >= 0) {
		const int w = g_text(12, 153, F_HEAD, WHITE, 210, items[n].name);
		if (is_fav(n))
			g_icon(ICON_STAR_FULL, 16 + w, 155, 14, YELLOW);
		g_icon(ICON_PLAY, 12, 173, 10, 0xFF59BF40);
		g_text(25, 173, F_TINY, DIM, 0, upper(played(n)));
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_rect(0, 0, 256, 192, BG);
	areas_text(8, 4, F_NAME);
	for (int k = -1; k < 5 && n >= 0; k++) {
		const int i = selected + k;
		if (i < 0 || i >= shown_count)
			continue;
		const int x = 10 + k * 62 + glide(62);
		if (x > 256)
			break;
		tile(shown[i], x, 26, 55, 74, 3, true);
		if (!k)
			g_ring(x, 26, 55, 74, 3, 1, 2, zone == Z_GAMES ? WHITE : 0x60FFFFFF);
		hit(x, 22, 60, 80, HIT_GAME, i);
	}
	if (n >= 0) {
		const int got = shots(n, 58, 112, 52, 34, 6, 3);
		if (got) {
			g_text(8, 113, F_TINY, DIM, 0, "CAPTURAS");
			g_text(8, 123, F_TINY, DIM, 0, "DE TELA");
		}
		char line[40];
		const int times = times_opened(item_hash(n));
		snprintf(line, sizeof line, times == 1 ? "Jogou 1 vez" : "%d vezes", times);
		g_text(got ? 180 : 8, 113, F_SMALLB, WHITE, 70, items[n].maker[0] ? items[n].maker : "Nintendo DS");
		g_text(got ? 180 : 8, 125, F_SMALL, DIM, 70, times ? line : "Novo");
	}
	door_bar(153, 19);
	home_hints();
}

// ---- PS5 ----

static void ps5_blue(int which)
{
	g_gradient(0, 0, 256, 192, which == TOP ? 0xFF17305F : 0xFF0A1122, which == TOP ? 0xFF0A1122 : 0xFF10203F);
}

static void home_ps5(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		if (n >= 0) {
			art_full(n);
			g_gradient(0, 0, 256, 50, 0xB0000000, 0x00000000);
			g_gradient(0, 80, 256, 112, 0x00000000, 0xE8000000);
			g_hgradient(0, 0, 150, 192, 0x80000000, 0x00000000);
		} else {
			ps5_blue(TOP);
		}
	}
	scene_show();
	int x = 12;
	x += g_text(x, 6, F_NAME, area == AREA_PROGRAMS ? 0x99FFFFFF : WHITE, 0, "Jogos") + 12;
	g_text(x, 6, F_NAME, area == AREA_PROGRAMS ? WHITE : 0x99FFFFFF, 0, "Programas");
	battery(246, 10, WHITE);
	g_right(227, 6, F_NAME, WHITE, clock_text());
	if (n >= 0) {
		const bool two = g_width(F_LIGHT, items[n].name) > 232;
		paragraph(12, two ? 122 : 146, F_LIGHT, WHITE, 232, 24, 2, items[n].name, false, true);
		char line[96];
		snprintf(line, sizeof line, "%s%s%s", played(n), items[n].maker[0] ? "  •  " : "", items[n].maker);
		g_text(13, 173, F_BODY, 0xC0FFFFFF, 232, line);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	if (n >= 0) {
		const Picture *c = cover_of(n);
		const uint32_t tone = c ? c->tone : ACCENT;
		g_gradient(0, 0, 256, 192, shade(tone, 90), shade(tone, 22));
	} else {
		ps5_blue(BOTTOM);
	}
	int total;
	const uint8_t *k = keys(&total);
	for (int i = 0; i < total; i++) {
		const int cx = 22 + i * 30;
		const bool lit = zone == Z_KEYS && card == i;
		if (lit)
			g_circle(cx, 16, 24, WHITE);
		g_icon(go_icons[k[i]], cx - 7, 9, 14, lit ? 0xFF000000 : WHITE);
		hit(cx - 15, 0, 30, 32, HIT_KEY, i);
	}
	for (int i = selected - 1; i < shown_count; i++) {
		if (i < 0 || i == selected)
			continue;
		const int px = (i < selected ? 12 - 50 : 86 + (i - selected - 1) * 50) + glide(50);
		if (px > 256)
			break;
		tile(shown[i], px, 40, 44, 44, 9, false);
		hit(px, 36, 50, 52, HIT_GAME, i);
	}
	if (n >= 0) {
		tile(n, 14, 40, 62, 62, 11, false);
		g_ring(14, 40, 62, 62, 11, 2, 2, zone == Z_GAMES ? WHITE : 0x70FFFFFF);
		hit(8, 36, 74, 72, HIT_GAME, selected);
		g_text(86, 89, F_BOLD, WHITE, 160, items[n].name);
		g_round(12, 122, 134, 34, 17, WHITE, WHITE);
		g_center(79, 131, F_NAME, 0xFF000000, 0, items[n].game ? "Jogar" : "Abrir");
		hit(12, 118, 134, 42, HIT_PLAY, 0);
		g_circle(172, 139, 34, 0x33FFFFFF);
		g_icon(ICON_DOTS, 162, 129, 20, WHITE);
		hit(152, 118, 40, 42, HIT_OPTIONS, 0);
		g_circle(214, 139, 34, 0x33FFFFFF);
		g_icon(is_fav(n) ? ICON_STAR_FULL : ICON_STAR, 204, 129, 20, is_fav(n) ? YELLOW : WHITE);
		hit(196, 118, 40, 42, HIT_FAVORITE, 0);
	}
	if (zone == Z_KEYS)
		g_center(128, 164, F_BOLD, WHITE, 0, go_names[k[card]]);
	home_hints();
}

// ---- Xbox Series ----

static void home_xbox(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		if (n >= 0)
			art_full(n);
		else
			g_rect(0, 0, 256, 192, BG);
		g_gradient(0, 0, 256, 44, 0xA0000000, 0x00000000);
		g_gradient(0, 90, 256, 102, 0x00000000, 0xF00C0C0C);
		g_hgradient(0, 0, 140, 192, 0x90000000, 0x00000000);
	}
	scene_show();
	avatar(10, 8, 22, 11, profile_now);
	g_text(38, 7, F_BOLD, WHITE, 100, profiles[profile_now].name);
	g_text(38, 18, F_TINY, 0xB0FFFFFF, 0, "Nossa Dash");
	battery(248, 15, WHITE);
	g_right(229, 11, F_NAME, WHITE, clock_text());
	if (n >= 0) {
		paragraph(11, g_width(F_TITLE, items[n].name) > 234 ? 126 : 147, F_TITLE, WHITE, 234, 21, 2, items[n].name, false, true);
		g_text(12, 171, F_BODY, 0xC0FFFFFF, 0, played(n));
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_rect(0, 0, 256, 192, 0xFF0C0C0C);
	int total;
	const uint8_t *k = keys(&total);
	for (int i = 0; i < total; i++) {
		const int cx = 23 + i * 30;
		const bool lit = zone == Z_KEYS && card == i;
		g_circle(cx, 17, 24, lit ? WHITE : 0xFF262626);
		g_icon(go_icons[k[i]], cx - 7, 10, 14, lit ? 0xFF101010 : WHITE);
		hit(cx - 15, 0, 30, 34, HIT_KEY, i);
	}
	if (zone == Z_KEYS)
		g_center(128, 30, F_SMALLB, WHITE, 0, go_names[k[card]]);
	for (int i = selected - 1; i < shown_count && n >= 0; i++) {
		if (i < 0 || i == selected)
			continue;
		const int x = (i < selected ? 11 - 66 : 92 + (i - selected - 1) * 66) + glide(66);
		if (x > 256)
			break;
		tile(shown[i], x, 46, 60, 60, 5, true);
		hit(x, 42, 66, 76, HIT_GAME, i);
	}
	if (n >= 0) {
		tile(n, 11, 44, 72, 72, 5, true);
		g_ring(11, 44, 72, 72, 5, 1, 2, zone == Z_GAMES ? WHITE : 0x60FFFFFF);
		hit(8, 40, 78, 80, HIT_GAME, selected);
		const int got = shots(n, 11, 135, 56, 36, 6, 5);
		if (got)
			g_text(11, 121, F_SMALLB, WHITE, 0, "Capturas de tela");
		for (int i = 0; i < 2; i++) {
			const int x = 137 + i * 57;
			const uint32_t c = i ? 0xFF3D4DB8 : skin[0] ? ACCENT : 0xFF1A9A1A;
			g_round(x, 135, 51, 36, 5, c, shade(c, 130));
			g_icon(i ? ICON_GRID : ICON_BAG, x + 5, 139, 14, WHITE);
			g_text(x + 5, 156, F_SMALLB, WHITE, 0, i ? "Biblioteca" : "Temas");
			hit(x, 131, 54, 42, HIT_KEY, i ? 0 : 2);
		}
	}
	home_hints();
}

// ---- Switch 2 ----

static void home_switch(void)
{
	static const uint32_t colours[GOES] = { 0xFFE60012, 0xFFD8480A, 0xFFF5A300, 0xFF0E9A88, 0xFFE60012, 0xFF7A4FE0, 0xFF1E88E5, 0xFF00A5C8, 0xFFD6428A, 0xFF6D7075, 0xFF6D7075 };
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		g_rect(0, 0, 256, 192, BG);
		if (n >= 0) {
			const Picture *c = cover_of(n);
			g_shadow(14, 42, 128, 128, 14, 8, 0x40000000);
			g_round(14, 40, 128, 128, 14, WHITE, WHITE);
			if (c)
				g_image(&c->image, 14, 40, 128, 128, 14, c->strip, 256);
			else
				tile(n, 14, 40, 128, 128, 14, false);
		}
	}
	scene_show();
	avatar(12, 9, 22, 11, profile_now);
	battery(246, 16, TEXT);
	g_right(227, 12, F_NAME, TEXT, clock_text());
	if (n >= 0) {
		const int lines = paragraph(152, 0, F_HEAD, ACCENT, 94, 17, 4, items[n].name, false, false), y = 92 - lines * 9;
		paragraph(152, y, F_HEAD, ACCENT, 94, 17, 4, items[n].name, false, true);
		g_text(152, y + lines * 17 + 5, F_SMALL, DIM, 94, items[n].maker);
		g_text(152, y + lines * 17 + 17, F_SMALL, DIM, 100, played(n));
		if (is_fav(n))
			g_icon(ICON_STAR_FULL, 152, y - 19, 14, 0xFFF5A300);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_rect(0, 0, 256, 192, BG);
	const bool games = zone == Z_GAMES;
	if (games && n >= 0)
		g_text(16, 7, F_NAME, ACCENT, 230, items[n].name);
	for (int i = selected - 1; i < shown_count && n >= 0; i++) {
		if (i < 0)
			continue;
		const int x = 18 + (i - selected) * 100 + glide(100);
		if (x > 256)
			break;
		g_shadow(x, 29, 90, 90, 12, 5, 0x30000000);
		tile(shown[i], x, 28, 90, 90, 12, true);
		if (games && i == selected)
			g_ring(x, 28, 90, 90, 12, 2, 3, ACCENT);
		hit(x, 24, 96, 98, HIT_GAME, i);
	}
	int total;
	const uint8_t *k = keys(&total);
	g_shadow(6, 130, 244, 32, 16, 6, 0x30000000);
	g_round(6, 129, 244, 32, 16, WHITE, WHITE);
	for (int i = 0; i < total; i++) {
		const int cx = 24 + i * 30;
		g_circle(cx, 145, 24, 0xFFF0F0F2);
		g_icon(go_icons[k[i]], cx - 7, 138, 14, colours[k[i]]);
		if (zone == Z_KEYS && card == i) {
			g_ring(cx - 12, 133, 24, 24, 12, 1, 2, ACCENT);
			g_center(cx < 44 ? 44 : cx > 212 ? 212 : cx, 162, F_SMALLB, ACCENT, 0, go_names[k[i]]);
		}
		hit(cx - 15, 127, 30, 36, HIT_KEY, i);
	}
	home_hints();
}

// ---- Catálogo ----

enum { PILES = 4 };
static const struct {
	const char *name;
	int tab;
} piles[PILES] = { { "Todos", ALL_GAMES }, { "Favoritos", FAVORITES }, { "Recentes", RECENTS }, { "Programas", PROGRAMS } };

// o jogo escolhido no Catálogo pode estar na fileira dos mais abertos
static int focus_item(void)
{
	if (STYLE == STYLE_CATALOG && zone == Z_TOP && card < top_count)
		return tops[card];
	return shown_count ? shown[selected] : -1;
}

static void home_catalog(void)
{
	const int n = focus_item();
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		if (n >= 0)
			art_full(n);
		else
			g_rect(0, 0, 256, 192, BG);
		g_hgradient(0, 0, 190, 192, 0xE8000000, 0x00000000);
		g_gradient(0, 110, 256, 82, fade(BG, 0), BG);
		g_gradient(0, 0, 256, 40, 0xC0000000, 0x00000000);
	}
	scene_show();
	corner(WHITE);
	if (n >= 0) {
		const char *name = upper(items[n].name);
		char big[96];
		snprintf(big, sizeof big, "%s", name);
		// um nome comprido demais para duas linhas grandes vai em letra menor
		const bool small = paragraph(12, 0, F_POSTER, WHITE, 196, 35, 9, big, false, false) > 2 || g_width(F_POSTER, big) > 370;
		const Font font = small ? F_POSTER_SMALL : F_POSTER;
		const int step = small ? 22 : 35, lines = paragraph(12, 0, font, WHITE, 196, step, 3, big, false, false), y = lines * step > 50 ? 36 : 56;
		paragraph(12, y, font, WHITE, 196, step, 3, big, false, true);
		int at = y + lines * step + 3;
		for (int r = 0; r < top_count; r++)
			if (tops[r] == n) {
				char line[12];
				snprintf(line, sizeof line, "Nº %d", r + 1);
				const int w = g_width(F_SMALLB, line) + 8;
				g_round(12, at, w, 13, 2, ACCENT, ACCENT);
				g_text(16, at, F_SMALLB, WHITE, 0, line);
				g_text(16 + w, at, F_SMALLB, WHITE, 0, "entre os seus mais abertos");
				at += 17;
			}
		g_icon(ICON_PLAY, 11, at, 10, 0xFF59BF40);
		int x = 24 + g_text(24, at, F_TINY, DIM, 0, upper(played(n))) + 8;
		if (is_fav(n)) {
			g_icon(ICON_STAR_FULL, x, at, 10, YELLOW);
			g_text(x + 12, at, F_TINY, DIM, 0, "FAVORITO");
		}
		at += 15;
		g_round(12, at, 56, 19, 2, WHITE, WHITE);
		g_icon(ICON_PLAY, 18, at + 4, 10, 0xFF000000);
		g_text(32, at + 3, F_BOLD, 0xFF000000, 0, items[n].game ? "Jogar" : "Abrir");
		g_round(73, at, 66, 19, 2, 0x60808890, 0x60808890);
		g_icon(ICON_INFO, 78, at + 4, 10, WHITE);
		g_text(92, at + 3, F_BOLD, WHITE, 0, "Detalhes");
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_rect(0, 0, 256, 192, BG);
	// três fileiras de alturas diferentes; a escolhida sobe para o alto
	static int scroll;
	const int row = zone == Z_TOP ? 1 : zone == Z_PILES ? 2 : zone == Z_KEYS ? 3 : 0, want = row == 0 ? 0 : row == 1 ? 82 : 108;
	scroll += (want - scroll) / 2;
	if (scroll - want < 2 && want - scroll < 2)
		scroll = want;
	else
		animating = true;
	g_clip(0, 0, 256, 176);
	int y = 5 - scroll;
	g_text(10, y, F_SMALLB, WHITE, 0, "Voltar a jogar");
	for (int i = selected - 1; i < shown_count; i++) {
		if (i < 0)
			continue;
		const int x = (i < selected ? 10 - 54 : i == selected ? 10 : 118 + (i - selected - 1) * 54) + glide(54);
		if (x > 256)
			break;
		if (i == selected)
			wide(shown[i], x, y + 15, 102, 60, 3);
		else
			tile(shown[i], x, y + 15, 48, 60, 3, false);
		if (i == selected && zone == Z_GAMES)
			g_ring(x, y + 15, 102, 60, 3, 1, 2, WHITE);
		hit(x, y + 12, i == selected ? 106 : 54, 66, HIT_GAME, i);
	}
	y += 83;
	g_text(10, y, F_SMALLB, WHITE, 0, "Seus 10 mais abertos");
	const int first = zone == Z_TOP ? (card > 1 ? card - 1 : 0) : 0;
	for (int i = first; i < top_count; i++) {
		const int x = 6 + (i - first) * 82;
		if (x > 256)
			break;
		char num[4];
		snprintf(num, sizeof num, "%d", i + 1);
		const bool lit = zone == Z_TOP && card == i;
		g_text(x, y + 16, F_RANK, 0xFF1C242E, 0, num);
		g_text(x, y + 16, F_RANK_LINE, lit ? WHITE : 0xFF7E8893, 0, num);
		const int cx = x + (i == 9 ? 38 : 24);
		tile(tops[i], cx, y + 16, 48, 56, 3, false);
		if (lit)
			g_ring(cx, y + 16, 48, 56, 3, 1, 2, WHITE);
		hit(x, y + 12, 80, 62, HIT_TOP, i);
	}
	if (!top_count)
		g_text(10, y + 20, F_SMALL, DIM, 0, "Abra um jogo e ele aparece aqui.");
	y += top_count ? 80 : 40;
	g_text(10, y, F_SMALLB, WHITE, 0, "Coleções");
	for (int i = 0; i < PILES; i++) {
		const int x = 10 + i * 60, py = y + 15;
		const bool lit = zone == Z_PILES && card == i;
		g_round(x, py, 55, 46, 3, 0xFF39414A, 0xFF242A31);
		static int in[MAX_ITEMS];
		const int have = fill_list(piles[i].tab, in);
		for (int c = have > 2 ? 2 : have - 1; c >= 0; c--)
			tile(in[c], x + 30 - c * 6, py + 3 + c * 2, 19 - c * 2, 20 - c * 4, 2, false);
		char line[16];
		g_text(x + 4, py + 23, F_TINY, WHITE, 50, piles[i].name);
		snprintf(line, sizeof line, "%d", have);
		g_text(x + 4, py + 33, F_TINY, DIM, 0, line);
		if (lit)
			g_ring(x, py, 55, 46, 3, 1, 2, WHITE);
		hit(x, py, 58, 50, HIT_PILE, i);
	}
	g_noclip();
	if (zone == Z_KEYS) {
		g_gradient(0, 128, 256, 20, fade(BG, 0), BG);
		g_rect(0, 148, 256, 28, BG);
		door_bar(152, 20);
	}
	home_hints();
}

// ---- Xbox 360 ----

static const struct {
	const char *name;
	int key;
	uint32_t shade;
} green_blocks[3] = { { "Meus jogos", GO_LIBRARY, 0 }, { "Favoritos", GO_FAVORITES, 0 }, { "Programas", GO_PROGRAMS, 0 } };

static void blocks_back(int which)
{
	g_gradient(0, 0, 256, 192, which == TOP ? 0xFF171B1E : 0xFF30383C, which == TOP ? 0xFF30383C : 0xFF59656A);
	if (skin[0])
		g_rect(0, 0, 256, 192, fade(BG, 160));
}

static void home_blocks(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		blocks_back(TOP);
		if (n >= 0) {
			g_shadow(12, 46, 232, 138, 0, 8, 0x80000000);
			wide(n, 12, 44, 232, 140, 0);
			g_gradient(12, 124, 232, 60, 0x00000000, 0xD0000000);
			g_ring(12, 44, 232, 140, 2, 0, 2, WHITE);
		}
	}
	scene_show();
	static const char *const tabs[] = { "início", "biblioteca", "programas" };
	int x = 12;
	for (int i = 0; i < 3; i++)
		x += g_text(x, i == area ? 21 : 22, i == area ? F_HEAD : F_NAME, i == area ? WHITE : 0x80FFFFFF, 0, tabs[i]) + 11;
	g_text(12, 5, F_SMALL, 0xC0FFFFFF, 120, profiles[profile_now].name);
	battery(246, 8, WHITE);
	g_right(227, 5, F_SMALLB, WHITE, clock_text());
	if (n >= 0) {
		g_text(21, 150, F_HEAD, WHITE, 200, items[n].name);
		g_text(21, 168, F_SMALL, 0xE0FFFFFF, 210, played(n));
		if (is_fav(n))
			g_icon(ICON_STAR_FULL, 224, 164, 14, WHITE);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	blocks_back(BOTTOM);
	enum { BH = 53, GAP = 3 };
	for (int i = 0; i < 3; i++) {
		const int y = 7 + i * (BH + GAP);
		const bool lit = zone == Z_KEYS && card == i;
		g_gradient(8, y, 66, BH, mix(ACCENT, WHITE, 20), shade(ACCENT, 215));
		const int many = sizes[i == 0 ? ALL_GAMES : i == 1 ? FAVORITES : PROGRAMS];
		char line[12];
		snprintf(line, sizeof line, "%d", many);
		const int w = 20 + 4 + g_width(F_LIGHT, line), bx = 8 + (66 - w) / 2;
		g_icon(go_icons[green_blocks[i].key], bx, y + 9, 20, WHITE);
		g_text(bx + 24, y + 5, F_LIGHT, WHITE, 0, line);
		g_text(13, y + BH - 14, F_SMALLB, WHITE, 58, green_blocks[i].name);
		if (lit)
			g_ring(8, y, 66, BH, 1, 0, 2, WHITE);
		hit(8, y, 66, BH, HIT_BUTTON, i);
	}
	// os jogos em duas colunas; a fileira do escolhido fica sempre à vista
	const int row = selected / 2, first = row > 1 ? row - 1 : 0;
	for (int i = first * 2; i < shown_count && i < first * 2 + 6; i++) {
		const int px = 77 + i % 2 * 87, y = 7 + (i / 2 - first) * (BH + GAP);
		tile(shown[i], px, y, 84, BH, 0, false);
		g_gradient(px, y + BH - 22, 84, 22, 0x00000000, 0xD0000000);
		g_text(px + 4, y + BH - 13, F_TINY, WHITE, 76, items[shown[i]].name);
		if (is_fav(shown[i]))
			g_icon(ICON_STAR_FULL, px + 72, y + 2, 10, WHITE);
		if (zone == Z_GAMES && i == selected)
			g_ring(px, y, 84, BH, 1, 0, 2, WHITE);
		hit(px, y, 84, BH, HIT_GAME, i);
	}
	home_hints();
}

// ---- Painéis ----

static int panel_list; // 0 recentes primeiro, 1 favoritos, 2 mais abertos
static const char *const panel_names[] = { "Recentes", "Favoritos", "Mais abertos" };

static void pill_areas(int y)
{
	int w = 6, x;
	for (int k = 0; k < AREAS; k++)
		w += g_width(F_SMALLB, area_names[k]) + 14;
	x = (256 - w) / 2;
	g_round(x, y, w, 19, 9, 0x40FFFFFF, 0x40FFFFFF);
	x += 3;
	for (int k = 0; k < AREAS; k++) {
		const int tw = g_width(F_SMALLB, area_names[k]) + 14;
		if (k == area)
			g_round(x, y + 3, tw, 13, 6, WHITE, WHITE);
		g_text(x + 7, y + 3, F_SMALLB, k == area ? 0xFF101216 : WHITE, 0, area_names[k]);
		hit(x, y - 2, tw, 24, HIT_AREA, k);
		x += tw;
	}
}

static void home_panels(void)
{
	const int n = shown_count ? shown[selected] : -1;
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		g_rect(0, 0, 256, 192, BG);
		if (n >= 0) {
			const Picture *c = cover_of(n);
			if (c)
				g_gradient(0, 0, 256, 192, shade(c->tone, 70), BG);
			wide(n, 8, 24, 240, 164, 13);
			g_round(8, 74, 240, 114, 13, 0x00000000, 0xF0000000);
		}
	}
	scene_show();
	avatar(8, 4, 16, 8, profile_now);
	g_text(28, 6, F_SMALLB, WHITE, 120, profiles[profile_now].name);
	battery(250, 9, WHITE);
	g_right(231, 5, F_BOLD, WHITE, clock_text());
	if (n >= 0) {
		const bool two = g_width(F_BIG, items[n].name) > 214;
		g_text(20, two ? 98 : 124, F_SMALL, 0xE0FFFFFF, 200, played(n));
		paragraph(19, two ? 107 : 133, F_BIG, WHITE, 216, 25, 2, items[n].name, false, true);
		g_round(20, 163, 54, 18, 9, WHITE, WHITE);
		g_icon(ICON_PLAY, 27, 167, 10, 0xFF000000);
		g_text(40, 165, F_BOLD, 0xFF000000, 0, items[n].game ? "Jogar" : "Abrir");
		g_circle(88, 172, 18, 0x66000000);
		g_icon(is_fav(n) ? ICON_STAR_FULL : ICON_STAR, 83, 167, 10, WHITE);
		g_circle(110, 172, 18, 0x66000000);
		g_icon(ICON_DOTS, 105, 167, 10, WHITE);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_rect(0, 0, 256, 192, BG);
	pill_areas(5);
	// o escolhido é largo; os outros são faixas com a arte, que abrem quando chega a vez
	int x = 8;
	const int open = 86, thin = 30, opened = 256 - (slide < 0 ? -slide : slide);
	for (int i = selected > 0 ? selected - 1 : 0; i < shown_count && x < 256; i++) {
		const int w = i == selected ? thin + (open - thin) * opened / 256 : i == selected + (slide > 0 ? -1 : 1) && slide ? thin + (open - thin) * (256 - opened) / 256 : thin;
		const Picture *c = cover_of(shown[i]);
		if (c)
			g_window(&c->image, x, 30, w, 116, open, 9, c->strip);
		else
			tile(shown[i], x, 30, w, 116, 9, false);
		g_round(x, 84, w, 62, 9, 0x00000000, 0xC0000000);
		if (i == selected) {
			g_text(x + 7, 131, F_TINY, WHITE, w - 12, items[shown[i]].name);
			if (zone == Z_GAMES)
				g_ring(x, 30, w, 116, 9, 0, 2, WHITE);
		} else {
			tile(shown[i], x + 5, 121, 20, 20, 5, false);
		}
		hit(x, 28, w + 4, 120, HIT_GAME, i);
		x += w + 5;
	}
	if (zone == Z_KEYS) {
		door_bar(152, 19);
	} else {
		int tx = 10;
		for (int i = 0; i < 3; i++) {
			const int w = g_text(tx, 154, i == panel_list ? F_BOLD : F_BODY, i == panel_list ? WHITE : DIM, 0, panel_names[i]);
			hit(tx - 4, 150, w + 8, 20, HIT_LIST, i);
			tx += w + 12;
		}
	}
	home_hints();
}

// ---- Estante ----

static uint32_t shelf_tone(int n)
{
	const Picture *c = n >= 0 ? cover_of(n) : NULL;
	return skin[0] ? BG : c ? c->tone : n >= 0 ? art_top[hash_of(items[n].path) % 6] : BG;
}

// a caixa de plástico do DS, com a capa inteira
static void game_box(int n, int x, int y, int w)
{
	const Picture *c = cover_of(n);
	const int h = w * 9 / 10;
	g_shadow(x, y + 3, w, h, 3, w > 80 ? 10 : 4, 0xB0000000);
	g_round(x - 2, y - 2, w + 4, h + 4, 4, 0xFF1A1C1F, 0xFF0C0D0F);
	if (c)
		g_stretch(&c->image, x, y, w, h, 2, 256);
	else
		tile(n, x, y, w, h, 2, false);
	g_rect(x, y, 1, h, 0x50FFFFFF);
	g_rect(x, y, w, 1, 0x40FFFFFF);
}

// o cartucho saindo de trás da caixa
static void game_card(int n, int x, int y)
{
	g_shadow(x, y + 2, 56, 60, 5, 6, 0x90000000);
	g_round(x, y, 56, 60, 5, 0xFF4A4D52, 0xFF2A2C30);
	g_border(x, y, 56, 60, 5, 0x40FFFFFF);
	tile(n, x + 6, y + 13, 44, 38, 2, false);
	g_text(x + 7, y + 2, F_TINY, 0xB0FFFFFF, 0, "NOSSA DS");
}

static void home_shelf(void)
{
	const int n = shown_count ? shown[selected] : -1;
	const uint32_t tone = shelf_tone(n);
	if (!top_on)
		goto low;
	if (scene_begin(n, 0)) {
		g_gradient(0, 0, 256, 192, shade(tone, 190), shade(tone, 120));
		if (n >= 0) {
			game_card(n, 162, 112);
			game_box(n, 42, 74, 124);
		}
		g_gradient(0, 182, 256, 10, shade(tone, 90), shade(tone, 50));
	}
	scene_show();
	battery(250, 8, WHITE);
	g_right(231, 5, F_SMALLB, WHITE, clock_text());
	avatar(8, 4, 13, 6, profile_now);
	g_text(25, 5, F_SMALLB, WHITE, 120, profiles[profile_now].name);
	if (n >= 0) {
		char big[96];
		snprintf(big, sizeof big, "%s", upper(items[n].name));
		if (g_width(F_WIDE, big) <= 244)
			g_center(128, 34, F_WIDE, WHITE, 244, big);
		else if (paragraph(6, 0, F_WIDE, WHITE, 244, 23, 9, big, true, false) <= 2 && g_width(F_WIDE, big) < 440)
			paragraph(6, 24, F_WIDE, WHITE, 244, 23, 2, big, true, true);
		else
			paragraph(6, 26, F_POSTER_SMALL, WHITE, 244, 22, 2, big, true, true);
	} else {
		nothing_here();
	}

	if (top_only || !low_on)
		return;

low:
	g_target(low_px);
	g_gradient(0, 0, 256, 192, shade(tone, 150), shade(tone, 70));
	int x = 10;
	for (int k = 0; k < AREAS; k++) {
		const int w = g_text(x, 4, F_SMALLB, k == area ? WHITE : 0x99FFFFFF, 0, area_names[k]);
		if (k == area)
			g_rect(x, 17, w, 1, WHITE);
		hit(x - 4, 0, w + 8, 20, HIT_AREA, k);
		x += w + 12;
	}
	enum { FLOOR = 132, SPINE = 19 };
	g_gradient(0, FLOOR, 256, 7, mix(shade(tone, 200), WHITE, 60), shade(tone, 90));
	g_gradient(0, FLOOR + 7, 256, 6, 0x70000000, 0x00000000);
	const int box = 82, bx = 128 - box / 2;
	for (int side = -1; side <= 1 && n >= 0; side += 2)
		for (int k = 1; k < 6; k++) {
			const int i = selected + side * k;
			if (i < 0 || i >= shown_count)
				break;
			const int sx = (side < 0 ? bx - 9 - k * SPINE : bx + box + 9 + (k - 1) * SPINE) + glide(SPINE);
			const Picture *c = cover_of(shown[i]);
			const uint32_t colour = c ? c->tone : art_top[hash_of(items[shown[i]].path) % 6];
			const int top = FLOOR - 96;
			g_hgradient(sx, top, SPINE - 1, 96, shade(colour, 210), shade(colour, 130));
			g_rect(sx, top, 1, 96, 0x50FFFFFF);
			tile(shown[i], sx + 2, top + 2, SPINE - 5, 15, 1, false);
			g_text_down(sx + 1, top + 21, F_TINY, WHITE, 72, items[shown[i]].name);
			hit(sx, top, SPINE, 96, HIT_GAME, i);
		}
	if (n >= 0) {
		game_box(n, bx, FLOOR - box * 9 / 10 - 2, box);
		if (zone == Z_GAMES)
			g_ring(bx - 2, FLOOR - box * 9 / 10 - 4, box + 4, box * 9 / 10 + 4, 4, 0, 2, WHITE);
		hit(bx, FLOOR - 80, box, 80, HIT_GAME, selected);
		if (zone == Z_KEYS) {
			door_bar(149, 20);
		} else {
			g_round(42, 147, 172, 24, 3, WHITE, WHITE);
			g_icon(ICON_PLAY, 49, 154, 10, 0xFF000000);
			g_text(62, 151, F_NAME, 0xFF000000, 0, items[n].game ? "Jogar" : "Abrir");
			g_text(101, 153, F_SMALL, 0xFF303030, 92, played(n));
			g_icon(is_fav(n) ? ICON_STAR_FULL : ICON_STAR, 198, 154, 10, 0xFF000000);
			hit(42, 145, 148, 28, HIT_PLAY, 0);
			hit(190, 145, 26, 28, HIT_FAVORITE, 0);
		}
	}
	home_hints();
}

static void draw_home(void)
{
	static void (*const homes[THEMES])(void) = { home_tahoe, home_steam, home_ps5, home_xbox, home_switch, home_catalog, home_blocks, home_panels, home_shelf };
	homes[theme]();
}
