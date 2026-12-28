// A Loja: ports, emuladores e temas. O que já está no Xbox à esquerda, o destaque com a arte e a fila de capas. Veste as
// cores, as letras e os cantos do estilo em uso. Os ports vêm de ports.c e package.c; os temas, de themes.inc e looks.c.
// Incluído por main.c.
//
// Cada item tem um número: os ports de 0 em diante, na ordem da lista, e os temas de THEME_AT em diante.

enum { SHOP_LIST, SHOP_GRID, SHOP_DETAILS, SHOP_LACKS, SHOP_REMOVE };
static int shop, shop_from; // shop_from: a tela por baixo da pergunta de remover
static int shop_home;       // SHOP_LIST ou SHOP_GRID: para onde os detalhes voltam
static int shop_tab, shop_sel;  // shop_sel: o número do item escolhido
static int shop_back;           // para onde o B volta: a tela inicial ou as Configurações
static bool on_mine;            // o foco está no painel da esquerda
static int shop_pressed;         // na tela de detalhes
static int port_waits, port_asked;

static const char *const shop_tabs[SHOP_TABS] = { "Tudo", "Ports", "Emuladores", "Programas", "Temas", "Instalados" };

enum { THEME_AT = 1000, SHOP_MAX = PORTS_MAX + THEME_ITEMS };
static ThemeItem theme_items[THEME_ITEMS]; // refeita a cada quadro: quem ela aponta muda quando a lista chega
static int theme_count;
static bool on_groups;                            // na grade: o foco está nas categorias
static int group_at = 1;                          // linha das categorias: 0 busca, 1 todos, depois os grupos
static char group_name[24], shop_query[32];       // o que a grade mostra; vazios: tudo
static int picked_style; // o tema escolhido, para achar de novo depois de refazer a lista
static char picked_id[32];

// ---- medidas de cada estilo ----

typedef struct {
	float x, w, side, gap, y, hero, row, tall, wide, between; // painel, destaque e fila
	float r_hero, r_side, r_cover, r_small;                   // cantos
	UiFont title;
	float size, high; // tamanho do título e a altura que ele ocupa
	uint32_t top, low; // painel da esquerda
} ShopLook;

static const ShopLook *shop_look(void)
{
	static const ShopLook looks[THEMES] = {
		[STYLE_TAHOE] = { 32, 1216, 244, 12, 102, 330, 444, 202, 151, 12, 26, 26, 18, 10, UI_BIG, 0.94f, 70, 0, 0 },
		[STYLE_STEAM] = { 48, 1184, 232, 20, 88, 322, 460, 192, 144, 12, 5, 5, 4, 3, UI_BIG, 0.94f, 70, 0x14FFFFFF, 0x14FFFFFF },
		[STYLE_PS5] = { 48, 1184, 240, 16, 92, 326, 434, 208, 156, 14, 16, 16, 10, 7, UI_BIG, 0.90f, 68, 0x1CFFFFFF, 0x1CFFFFFF },
		[STYLE_XBOX] = { 48, 1184, 232, 12, 92, 326, 434, 208, 156, 12, 10, 10, 8, 5, UI_BIG, 0.90f, 68, 0xFF262626, 0xFF202020 },
		[STYLE_SWITCH] = { 48, 1184, 236, 16, 92, 316, 424, 208, 156, 14, 14, 14, 10, 6, UI_BIG, 0.90f, 68, 0xFFFFFFFF, 0xFFFFFFFF },
		[STYLE_CATALOG] = { 48, 1184, 232, 20, 88, 322, 460, 192, 144, 12, 5, 5, 4, 3, UI_POSTER, 0.9f, 84, 0x14FFFFFF, 0x14FFFFFF },
		[STYLE_BLOCKS] = { 120, 1040, 204, 8, 146, 290, 444, 184, 131, 8, 8, 8, 8, 5, UI_BIG, 0.72f, 58, 0, 0 },
		[STYLE_PANELS] = { 32, 1216, 244, 12, 90, 334, 436, 212, 159, 12, 28, 28, 20, 12, UI_BIG, 0.94f, 70, 0x1AFFFFFF, 0x1AFFFFFF },
		[STYLE_SHELF] = { 48, 1184, 236, 24, 84, 318, 428, 204, 153, 20, 8, 8, 5, 4, UI_WIDE, 0.58f, 62, 0x33000000, 0x33000000 },
	};
	return &looks[STYLE];
}

// ---- a lista ----

static const ThemeItem *theme_of(int i) { return i >= THEME_AT && i - THEME_AT < theme_count ? &theme_items[i - THEME_AT] : NULL; }
static bool port_busy(int i) { return package_state() != PACKAGE_IDLE && port_working() == i; }
static bool port_queued(int i) { return port_place(i) > 0; }
static bool shop_empty(void) { return !ports_count() && !theme_count; }
static const char *shop_name(int i) { return theme_of(i) ? theme_name(theme_of(i)) : port_at(i)->name; }

static bool shop_have(int i)
{
	const ThemeItem *t = theme_of(i);
	return t ? t->have || theme_loading(t) : port_state(i) != PORT_NEW || port_busy(i) || port_queued(i);
}

static bool shop_in_tab(int i)
{
	switch (shop_tab) {
	case TAB_PORTS:
		return i < THEME_AT && port_at(i)->kind == PORT_GAME;
	case TAB_EMULATORS:
		return i < THEME_AT && port_at(i)->kind == PORT_EMULATOR;
	case TAB_APPS:
		return i < THEME_AT && port_at(i)->kind == PORT_APP;
	case TAB_THEMES:
		return i >= THEME_AT;
	case TAB_MINE:
		return shop_have(i);
	default:
		return true;
	}
}

// O que está no console ou a caminho; o que está baixando vem na frente, depois a fila, e o tema em uso antes dos outros.
static int shop_mine(int out[SHOP_MAX])
{
	const int busy = port_working();
	int n = 0;
	if (busy >= 0)
		out[n++] = busy;
	for (int place = 1; place <= ports_waiting(); place++)
		for (int i = 0; i < ports_count(); i++)
			if (i != busy && port_place(i) == place)
				out[n++] = i;
	for (int i = 0; i < ports_count(); i++)
		if (i != busy && !port_queued(i) && port_state(i) != PORT_NEW)
			out[n++] = i;
	for (int used = 1; used >= 0; used--)
		for (int i = 0; i < theme_count; i++)
			if (shop_have(THEME_AT + i) && theme_in_use(&theme_items[i]) == used)
				out[n++] = THEME_AT + i;
	return n;
}

static int shop_shown(int out[SHOP_MAX])
{
	if (shop_tab == TAB_MINE)
		return shop_mine(out);
	int n = 0;
	for (int i = 0; i < ports_count(); i++)
		if (shop_in_tab(i))
			out[n++] = i;
	for (int i = 0; i < theme_count; i++)
		if (shop_in_tab(THEME_AT + i))
			out[n++] = THEME_AT + i;
	return n;
}

// ---- busca e categorias ----

// Sem acento e em minúsculas, para "pokemon" achar "Pokémon". As duas metades de uma letra acentuada viram uma só.
static void fold(const char *from, char *out, size_t size)
{
	size_t n = 0;
	for (const unsigned char *c = (const unsigned char *)from; *c && n + 1 < size; c++) {
		unsigned char k = *c;
		if (k == 0xC3 && c[1]) {
			static const char plain[] = "aaaaaaaceeeeiiiidnooooo/ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
			k = (unsigned char)plain[*++c & 63];
		}
		out[n++] = (char)(k >= 'A' && k <= 'Z' ? k + 32 : k);
	}
	out[n] = 0;
}

static const char *shop_group(int i)
{
	const ThemeItem *t = theme_of(i);
	return t ? t->look ? "Da comunidade" : "Da Nossa Dash" : port_at(i)->group[0] ? port_at(i)->group : "Outros";
}

// Todas as palavras da busca têm de aparecer no nome, no autor, no grupo ou na frase.
static bool shop_found(int i)
{
	if (!shop_query[0])
		return true;
	char all[320], text[320], query[sizeof shop_query], *save = NULL;
	snprintf(all, sizeof all, "%s %s %s %s", shop_name(i), theme_of(i) ? "tema" : port_at(i)->author, shop_group(i), theme_of(i) ? "" : port_at(i)->phrase);
	fold(all, text, sizeof text);
	fold(shop_query, query, sizeof query);
	for (char *word = strtok_r(query, " ", &save); word; word = strtok_r(NULL, " ", &save))
		if (!strstr(text, word))
			return false;
	return true;
}

typedef struct {
	const char *name;
	int count;
} Group;
enum { GROUPS = 40 };

// Os grupos da aba, na ordem em que aparecem na lista, contando só o que a busca acha.
static int shop_groups(Group out[GROUPS], int *total)
{
	int all[SHOP_MAX], n = 0;
	const int count = shop_shown(all);
	*total = 0;
	for (int k = 0; k < count; k++) {
		if (!shop_found(all[k]))
			continue;
		++*total;
		const char *name = shop_group(all[k]);
		int at = 0;
		while (at < n && strcmp(out[at].name, name))
			at++;
		if (at == GROUPS)
			continue;
		if (at == n)
			out[n++] = (Group){ name, 0 };
		out[at].count++;
	}
	return n;
}

static int grid_shown(int out[SHOP_MAX])
{
	const int count = shop_shown(out);
	int n = 0;
	for (int k = 0; k < count; k++)
		if (shop_found(out[k]) && (!group_name[0] || !strcmp(shop_group(out[k]), group_name)))
			out[n++] = out[k];
	return n;
}

static void group_reset(void)
{
	group_name[0] = 0;
	group_at = 1;
	on_groups = false;
}

static int place_of(const int *list, int n, int what)
{
	for (int i = 0; i < n; i++)
		if (list[i] == what)
			return i;
	return -1;
}

static void shop_pick(int i)
{
	if (i != shop_sel)
		still = 0;
	shop_sel = i;
	const ThemeItem *t = theme_of(i);
	if (t) {
		picked_style = t->style;
		snprintf(picked_id, sizeof picked_id, "%s", t->look ? t->look->id : "");
	}
}

// Refaz a lista de temas e acha de novo o escolhido, que pode ter mudado de lugar ou saído.
static void shop_fill(void)
{
	theme_count = theme_list(theme_items);
	if (shop_sel < THEME_AT) {
		if (shop_sel >= ports_count())
			shop_pick(ports_count() ? 0 : THEME_AT);
		return;
	}
	for (int i = 0; i < theme_count; i++) {
		const ThemeItem *t = &theme_items[i];
		if (t->look ? !strcmp(t->look->id, picked_id) : !picked_id[0] && t->style == picked_style) {
			shop_sel = THEME_AT + i;
			return;
		}
	}
	shop_pick(THEME_AT);
	shop = shop_home;
}

// O mesmo, e tira o foco do que acabou de ser removido.
static void shop_settle(void)
{
	shop_fill();
	if (shop_empty())
		return;
	int row[SHOP_MAX];
	if (shop == SHOP_GRID) {
		const int n = grid_shown(row);
		if (n && place_of(row, n, shop_sel) < 0)
			shop_pick(row[0]);
		return;
	}
	if (shop != SHOP_LIST)
		return;
	if (on_mine && !shop_have(shop_sel)) {
		on_mine = false;
		if (!shop_in_tab(shop_sel))
			shop_tab = TAB_ALL;
	}
	if (!on_mine && !shop_in_tab(shop_sel) && shop_shown(row))
		shop_pick(row[0]);
}

// "Baixando 42%", ou o que estiver acontecendo com o item
static const char *port_doing(void)
{
	static char s[32];
	const int state = package_state();
	if (state == PACKAGE_REMOVING || state == PACKAGE_REMOVED)
		return "Removendo";
	snprintf(s, sizeof s, "%s %d%%", state == PACKAGE_LOADING ? "Baixando" : "Instalando", (int)(package_progress() * 100));
	return s;
}

// "Na fila, 2º"
static const char *port_queue_text(int i)
{
	static char s[32];
	if (port_leaving(i))
		return "Vai ser removido";
	snprintf(s, sizeof s, "Na fila, %dº", port_place(i));
	return s;
}

static const char *shop_action(int i)
{
	if (theme_of(i))
		return theme_verb(theme_of(i));
	if (port_queued(i))
		return port_queue_text(i);
	switch (port_busy(i) ? -1 : port_state(i)) {
	case -1:
		return port_doing();
	case PORT_NEW:
		return "Baixar";
	case PORT_BROKEN:
		return "Baixar de novo";
	case PORT_LACKS:
		return "Ver o que falta";
	default:
		return port_at(i)->kind == PORT_GAME ? "Jogar" : "Abrir";
	}
}

static const char *shop_label(int i)
{
	const ThemeItem *t = theme_of(i);
	if (t)
		return theme_in_use(t) ? "Em uso" : t->newer ? "Versão nova" : t->have ? "Instalado" : t->look ? "Tema da comunidade" : "Tema da Nossa Dash";
	const Port *p = port_at(i);
	if (port_busy(i))
		return package_state() == PACKAGE_LOADING ? "Baixando" : package_state() == PACKAGE_REMOVING ? "Removendo" : "Instalando";
	if (port_queued(i))
		return "Na fila";
	switch (port_state(i)) {
	case PORT_BROKEN:
		return "Parou no meio";
	case PORT_LACKS:
		return "Quase pronto";
	case PORT_DONE:
		return port_old(i) ? "Tem versão nova" : "Instalado";
	default:
		return p->kind == PORT_EMULATOR ? "Emulador" : p->kind == PORT_APP ? "Programa" : !p->needs[0] ? "Completo e grátis" : strstr(p->needs, " seu") ? "Precisa do seu jogo" : "Precisa de mais arquivos";
	}
}

// true se está tudo no lugar
static bool shop_status(int i, char *out, size_t size)
{
	const ThemeItem *t = theme_of(i);
	if (t) {
		theme_status(t, out, size);
		return !t->newer && (t->have || !t->look);
	}
	const Port *p = port_at(i);
	const int state = port_state(i);
	if (port_queued(i)) {
		snprintf(out, size, port_leaving(i) ? "Sai quando o de agora terminar" : port_place(i) == 1 ? "É o próximo a baixar" : "Baixa sozinho quando chegar a vez");
		return true;
	}
	if (state == PORT_BROKEN)
		snprintf(out, size, "A instalação não terminou");
	else if (state == PORT_LACKS)
		snprintf(out, size, "%s %s", !strncmp(p->lacks, "os ", 3) || !strncmp(p->lacks, "as ", 3) ? "Faltam" : "Falta", p->lacks);
	else if (state == PORT_DONE)
		snprintf(out, size, "%s", p->needs[0] ? "Seus arquivos já estão no lugar" : p->kind == PORT_GAME ? "Pronto para jogar" : "Pronto para usar");
	else if (p->needs[0])
		snprintf(out, size, "Usa %s", p->needs);
	else
		snprintf(out, size, p->kind == PORT_GAME ? "É só baixar e jogar" : "É só baixar e usar");
	return state == PORT_DONE || (state == PORT_NEW && !p->needs[0]);
}

static void size_text(uint32_t bytes, char *out, size_t size)
{
	const float mb = bytes / 1048576.0f;
	snprintf(out, size, mb < 10 ? "%.1f MB" : "%.0f MB", mb);
	char *dot = strchr(out, '.');
	if (dot)
		*dot = ',';
}

static const char *shop_about(int i) { return theme_of(i) ? theme_about(theme_of(i)) : port_at(i)->phrase; }

// ---- peças ----

static const Cover *shop_picture(int i, bool banner)
{
	char path[96];
	if (theme_of(i))
		return theme_art(theme_of(i), !banner);
	if (!port_has_art(i, banner))
		return NULL;
	port_art(i, path, sizeof path);
	return banner ? banner_get(path) : cover_get(path);
}

static UiIcon shop_symbol(int i) { return theme_of(i) ? ICON_PALETTE : port_at(i)->kind == PORT_GAME ? ICON_PAD : port_at(i)->kind == PORT_EMULATOR ? ICON_DISC : ICON_APPS; }

static uint32_t shop_mood(int i)
{
	const Cover *c = shop_picture(i, true);
	return c && c->mood ? c->mood : art_low[i % 6];
}

static void shop_tile(int i, float x, float y, float w, float h, float radius)
{
	const Cover *c = shop_picture(i, false);
	const float part = c ? w / h * c->height / c->width : 1;
	if (c && part < 0.7f) {
		// a prévia de um tema da comunidade é deitada: aparece o pedaço à direita do meio, onde fica a tela dele
		const float u = 0.62f - part / 2;
		ui_image(&c->texture, x, y, w, h, u, 0, u + part, 1, radius, WHITE);
		return;
	}
	if (c) {
		fill_image(&c->texture, (float)c->width / c->height, false, x, y, w, h, radius, WHITE);
		return;
	}
	const float s = w * 0.4f;
	ui_round(x, y, w, h, radius, art_top[i % 6], art_low[i % 6]);
	ui_icon(shop_symbol(i), x + (w - s) / 2, y + (h - s) / 2 - h * 0.06f, s, 0xE0FFFFFF);
}

// A arte à direita, sumindo na cor dela para a esquerda. part: quanto da largura ela ocupa.
static void shop_scene(int i, uint32_t colour, float x, float y, float w, float h, float radius, float part)
{
	const float aw = w * part, ax = x + w - aw, in = still < 12 ? still / 12.0f : 1;
	ui_round(x, y, w, h, radius, colour, colour);
	const Cover *c = shop_picture(i, true);
	if (c)
		fill_image(&c->texture, (float)c->width / c->height, false, ax, y, aw, h, radius, fade(WHITE, in));
	else
		ui_icon(shop_symbol(i), x + w * 0.78f - 72, y + h / 2 - 72, 144, 0x50FFFFFF);
	// a primeira faixa cobre também os cantos redondos do lado de dentro
	ui_rect(ax - 1, y, radius + 2, h, colour);
	ui_hgradient(ax + radius, y, aw * 0.52f, h, colour, colour & 0xFFFFFF);
}

static uint32_t shop_ink(void) { return STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? TEXT : WHITE; }
static uint32_t shop_soft(void) { return STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? DIM : 0xFFD3D7DB; }

static void shop_panel(float x, float y, float w, float h)
{
	const ShopLook *l = shop_look();
	if (STYLE == STYLE_TAHOE) {
		ui_glass(x, y, w, h, l->r_side);
		return;
	}
	if (STYLE == STYLE_SWITCH)
		ui_shadow(x, y + 3, w, h, l->r_side, 14, 0x30000000);
	const bool leaf = STYLE == STYLE_BLOCKS;
	ui_round(x, y, w, h, l->r_side, leaf ? shade(LEAF_TOP, 0.88f) : l->top, leaf ? shade(LEAF_LOW, 0.88f) : l->low);
}

// o título grande, na letra do estilo; y é o topo da área dele
static void shop_title(float x, float y, float grow, float max, const char *name)
{
	const ShopLook *l = shop_look();
	if (l->title == UI_POSTER) {
		poster(x, y + 5 * grow, UI_POSTER, l->size * grow, max, name);
	} else if (l->title == UI_WIDE) {
		wide_title(x, y + l->high * grow / 2, l->size * grow, max, WHITE, false, name);
	} else {
		const float size = l->size * grow, w = ui_width(l->title, name) * size, fit = w > max ? (max / w < 0.5f ? 0.5f : max / w) : 1;
		ui_text_sized(x, y - 4 * grow + l->high * grow * (1 - fit) / 2, l->title, size * fit, WHITE, max + 2, name);
	}
}

static void shop_badge(float x, float y, const char *text)
{
	const bool pill = STYLE == STYLE_PANELS || STYLE == STYLE_TAHOE || STYLE == STYLE_PS5;
	const float w = ui_width(UI_SMALLB, text) + (pill ? 24 : 16);
	const uint32_t colour = pill ? 0x38FFFFFF : STYLE == STYLE_SHELF ? WHITE : STYLE == STYLE_BLOCKS ? shade(LEAF_TOP, 0.82f) : ACCENT;
	ui_round(x, y, w, 25, pill ? 12.5f : 4, colour, colour);
	ui_text(x + (pill ? 12 : 8), y + 3, UI_SMALLB, STYLE == STYLE_SHELF ? SHELF_INK : (STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM) && !skin[0] ? 0xFF06121D : WHITE, 0, text);
}

static float shop_note(int i, float x, float y)
{
	char line[96], big[128];
	const bool fine = shop_status(i, line, sizeof line);
	ui_icon(fine ? ICON_CHECK : theme_of(i) ? theme_of(i)->newer ? ICON_REFRESH : ICON_USER : ICON_FILE, x, y, 20, fine ? 0xFF6FD152 : 0xFFFFC83D);
	if (STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM)
		return ui_text(x + 29, y + 2, UI_TINY, 0xFFE3E5E7, 0, upper(big, sizeof big, line));
	return ui_text(x + 29, y - 1, UI_BODY, 0xFFECECED, 0, line);
}

static float shop_button_high(void) { return STYLE == STYLE_PANELS || STYLE == STYLE_TAHOE || STYLE == STYLE_PS5 ? 54 : 48; }
static float shop_button_round(void) { return STYLE == STYLE_PANELS || STYLE == STYLE_TAHOE || STYLE == STYLE_PS5 ? 27 : STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM ? 4 : 7; }

// done: quanto já encheu, para o botão que está baixando; 0 nos outros
static float shop_button(float x, float y, UiIcon icon, const char *text, bool strong, bool lit, float full)
{
	const float h = shop_button_high(), r = shop_button_round(), w = ui_width(UI_BOLD, text) + (h > 50 ? 82 : 72);
	const uint32_t back = strong ? WHITE : 0x9E5A5A5A, ink = strong ? 0xFF0A0F14 : WHITE;
	ui_round(x, y, w, h, r, back, back);
	if (full > 0) {
		ui_clip(x, y, w * full, h);
		ui_round(x, y, w, h, r, fade(0xFF1A9FFF, 0.45f), fade(0xFF1A9FFF, 0.45f));
		ui_noclip();
	}
	ui_icon(icon, x + (h > 50 ? 26 : 21), y + h / 2 - 11, 22, ink);
	ui_text(x + (h > 50 ? 57 : 52), y + h / 2 - 11, UI_BOLD, ink, 0, text);
	if (lit)
		ui_ring(x, y, w, h, r, 3, 3, WHITE);
	return w;
}

// o mesmo, com a letra do botão no lugar do ícone
static float shop_key_button(float x, float y, const char *key, const char *text, bool strong)
{
	const float h = shop_button_high(), r = shop_button_round(), w = ui_width(UI_BOLD, text) + 76;
	const uint32_t back = strong ? WHITE : 0x9E5A5A5A, ink = strong ? 0xFF0A0F14 : WHITE;
	ui_round(x, y, w, h, r, back, back);
	ui_circle(x + 33, y + h / 2, 26, ink);
	centered(x + 33, y + h / 2 - 9, UI_SMALLB, strong ? WHITE : 0xFF0A0F14, 0, key);
	ui_text(x + 55, y + h / 2 - 11, UI_BOLD, ink, 0, text);
	return w;
}

// Os arquivos de um tema são pequenos e não têm porcentagem: uma faixa corre embaixo do botão.
static void shop_running(float x, float y, float w)
{
	static int step;
	step = (step + 3) % 200;
	const float at = (step < 100 ? step : 200 - step) / 100.0f;
	ui_round(x, y, w, 4, 2, 0x40FFFFFF, 0x40FFFFFF);
	ui_round(x + (w - 40) * at, y, 40, 4, 2, WHITE, WHITE);
}

static float shop_main_button(int i, float x, float y, bool lit)
{
	const ThemeItem *t = theme_of(i);
	if (t) {
		const float w = shop_button(x, y, theme_icon(t), theme_verb(t), !theme_in_use(t) || t->newer, lit, 0);
		if (theme_loading(t))
			shop_running(x, y + shop_button_high() + 8, w);
		return w;
	}
	const bool busy = port_busy(i);
	const int state = port_state(i);
	const UiIcon icon = port_queued(i) ? ICON_CLOCK : busy || state == PORT_NEW || state == PORT_BROKEN ? ICON_DOWNLOAD : state == PORT_LACKS ? ICON_FILE : ICON_PLAY;
	return shop_button(x, y, icon, shop_action(i), true, lit, busy ? package_progress() : 0);
}

// Os botões do rodapé. page: tela cheia com a arte, sempre escura.
static void shop_hints(const Hint *list, int n, const char *left, bool page)
{
	if (STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM) {
		static char text[6][32];
		Hint big[6];
		char line[96];
		for (int i = 0; i < n && i < 6; i++)
			big[i] = (Hint){ list[i].button, upper(text[i], sizeof text[i], list[i].text) };
		hints(big, n, NULL);
		if (left)
			ui_text(48, 687, UI_TINY, 0xFFC9CED4, 0, upper(line, sizeof line, left));
	} else if (STYLE == STYLE_BLOCKS) {
		blocks_hints(list, n);
		if (left)
			right_text(1160, 663, UI_BODY, 0xFFD8DADD, left);
	} else if (STYLE == STYLE_SHELF) {
		shelf_hints(674, list, n);
		if (left)
			ui_text(48, 677, UI_BODY, WHITE, 0, left);
	} else if (page || STYLE == STYLE_PANELS) {
		panels_hints(list, n);
		if (left)
			ui_text(shop_look()->x, 670, UI_BODY, 0xFFD8DADD, 0, left);
	} else {
		// nestes o rodapé já ocupa o lado esquerdo
		hints(list, n, NULL);
	}
}

// ---- a loja ----

static void shop_floor(uint32_t mood)
{
	switch (STYLE) {
	case STYLE_TAHOE:
		wallpaper();
		break;
	case STYLE_PS5:
		ps5_blue();
		break;
	case STYLE_XBOX:
	case STYLE_SWITCH:
	case STYLE_STEAM:
		ui_rect(0, 0, 1280, 720, BG);
		break;
	case STYLE_BLOCKS:
		blocks_floor(255);
		break;
	case STYLE_SHELF:
		ui_rect(0, 0, 1280, 720, mood);
		ui_gradient(0, 0, 1280, 640, 0x14FFFFFF, 0x3D000000);
		break;
	default:
		ui_rect(0, 0, 1280, 720, mood);
		ui_gradient(0, 0, 1280, 720, 0x0DFFFFFF, 0x2E000000);
	}
}

static void key_cap(float x, float y, const char *name, uint32_t ink)
{
	ui_round(x, y, 34, 22, 11, fade(ink, 0.16f), fade(ink, 0.16f));
	centered(x + 17, y + 3, UI_SMALLB, ink, 0, name);
}

static void shop_top(void)
{
	if (STYLE == STYLE_BLOCKS) {
		ui_text(120, 35, UI_BOLD, WHITE, 0, "Loja");
		blocks_corner();
		float x = 120;
		for (int i = 0; i < SHOP_TABS; i++) {
			char name[16];
			snprintf(name, sizeof name, "%s", shop_tabs[i]);
			name[0] = (char)(name[0] + 32);
			x += ui_text(x, 80, i == shop_tab ? UI_TITLE : UI_LIGHT, i == shop_tab ? WHITE : 0xFFB4BABD, 0, name) + 32;
		}
		return;
	}
	if (STYLE == STYLE_PANELS || STYLE == STYLE_TAHOE) {
		const float y = STYLE == STYLE_TAHOE ? 50 : 20, h = STYLE == STYLE_TAHOE ? 44 : 50;
		if (STYLE == STYLE_TAHOE) {
			menu_bar("Loja");
		} else {
			avatar(32, 23, 44, 22);
			ui_text(88, 34, UI_BOLD, WHITE, 0, "Loja");
			const float cw = ui_width(UI_NAME, clock_text());
			ui_text(1248 - cw, 32, UI_NAME, WHITE, 0, clock_text());
			ui_icon(ICON_WIFI, 1248 - cw - 38, 33, 24, online(NULL) ? WHITE : 0x60FFFFFF);
		}
		float w = 8;
		for (int i = 0; i < SHOP_TABS; i++)
			w += ui_width(UI_BOLD, shop_tabs[i]) + 40;
		float x = 640 - w / 2;
		ui_round(x, y, w, h, h / 2, 0x29FFFFFF, 0x29FFFFFF);
		for (int side = 0; side < 2; side++)
			centered(side ? x + w + 26 : x - 26, y + h / 2 - 9, UI_SMALLB, 0xB0FFFFFF, 0, side ? "RB" : "LB");
		x += 4;
		for (int i = 0; i < SHOP_TABS; i++) {
			const float tw = ui_width(UI_BOLD, shop_tabs[i]) + 40;
			if (i == shop_tab)
				ui_round(x, y + 4, tw, h - 8, h / 2 - 4, WHITE, WHITE);
			ui_text(x + 20, y + h / 2 - 11, UI_BOLD, i == shop_tab ? PANEL_INK : WHITE, 0, shop_tabs[i]);
			x += tw;
		}
		return;
	}
	const uint32_t ink = shop_ink();
	float x = 48;
	if (STYLE == STYLE_CATALOG) {
		poster(48, 27, UI_POSTER_SMALL, 1, 300, "Loja");
		x += ui_width(UI_POSTER_SMALL, "LOJA");
	} else if (STYLE == STYLE_SHELF) {
		wide_title(48, 41, 0.42f, 300, WHITE, false, "Loja");
		x += ui_width(UI_WIDE, "LOJA") * 0.42f;
	} else {
		x += ui_text(48, 28, UI_HEAD, ink, 0, "Loja");
	}
	x += 34;
	key_cap(x, 32, "LB", ink);
	x += 58;
	for (int i = 0; i < SHOP_TABS; i++) {
		const bool on = i == shop_tab, small = STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM;
		char big[24];
		const float w = ui_text(x, small ? 35 : 32, small ? UI_TINY : on ? UI_BOLD : UI_BODY, on ? ink : fade(ink, 0.75f), 0,
			small ? upper(big, sizeof big, shop_tabs[i]) : shop_tabs[i]);
		if (on)
			ui_rect(x, 60, w, 3, STYLE == STYLE_SHELF ? WHITE : ACCENT);
		x += w + 28;
	}
	key_cap(x - 4, 32, "RB", ink);
	if (STYLE == STYLE_SHELF) {
		shelf_top(true, 26);
	} else if (STYLE == STYLE_SWITCH) {
		avatar(1194, 22, 38, 19);
		right_text(1176, 28, UI_NAME, ink, clock_text());
	} else {
		steam_corner();
	}
}

static void shop_side(float bottom)
{
	static float scroll;
	const ShopLook *l = shop_look();
	const float box = 82, gap = l->gap < 12 ? l->gap : 10, h = bottom - l->y - box - gap;
	const uint32_t ink = shop_ink(), soft = STYLE == STYLE_BLOCKS ? WHITE : shop_soft();
	int mine[SHOP_MAX];
	const int n = shop_mine(mine), at = place_of(mine, n, shop_sel);
	shop_panel(l->x, l->y, l->side, h);
	ui_text(l->x + 18, l->y + 17, UI_BOLD, ink, 0, "Já no seu Xbox");
	const float top = l->y + 50, step = 74, room = h - 58, most = n * step > room ? n * step - room : 0;
	float want = scroll;
	if (at >= 0) {
		want = (at + 1) * step - want > room ? (at + 1) * step - room : want;
		want = at * step < want ? at * step : want;
	}
	want = want > most ? most : want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	if (!n)
		short_lines(l->x + 18, top + 25, UI_BODY, 1, soft, l->side - 30, 23, 3, ports_looked() ? "O que você baixar aparece aqui." : "Olhando o HD...");
	ui_clip(l->x, top, l->side, room + 2);
	for (int k = 0; k < n; k++) {
		const int i = mine[k];
		const float x = l->x + 10, y = top + k * step - scroll, w = l->side - 20;
		if (y > top + room || y + step < top)
			continue;
		const bool busy = port_busy(i);
		const ThemeItem *t = theme_of(i);
		if (i == shop_sel) {
			const uint32_t back = STYLE == STYLE_SWITCH ? 0x182D2D30 : 0x2EFFFFFF;
			ui_round(x, y, w, step, l->r_small + 5, back, back);
			if (on_mine)
				ui_border(x, y, w, step, l->r_small + 5, 3, STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? ACCENT : WHITE);
		}
		shop_tile(i, x + 8, y + 8, 48, 58, l->r_small);
		ui_text(x + 68, y + (busy ? 10 : 16), UI_BOLD, ink, w - 74, shop_name(i));
		ui_text(x + 68, y + (busy ? 33 : 39), UI_SMALL, soft, w - 74,
			t ? theme_loading(t) ? "Baixando" : theme_in_use(t) ? "Em uso" : t->newer ? "Tem versão nova" : "Tema" : busy ? port_doing() : port_queued(i) ? port_queue_text(i) : port_state(i) == PORT_DONE ? port_old(i) ? "Tem versão nova" : "Pronto" : port_state(i) == PORT_LACKS ? "Falta arquivo" : "Parou no meio");
		if (busy) {
			ui_round(x + 68, y + 57, w - 80, 5, 2.5f, fade(ink, 0.25f), fade(ink, 0.25f));
			ui_round(x + 68, y + 57, (w - 80) * package_progress(), 5, 2.5f, ink, ink);
		}
	}
	ui_noclip();

	const float y = bottom - box;
	shop_panel(l->x, y, l->side, box);
	float free_gb, total_gb;
	const bool known = ports_space(&free_gb, &total_gb);
	char line[32];
	snprintf(line, sizeof line, known ? "%.0f GB livres" : "...", free_gb);
	ui_text(l->x + 18, y + 16, UI_SMALLB, ink, 0, l->side < 220 ? "HD" : "HD do Xbox");
	right_text(l->x + l->side - 18, y + 16, UI_SMALL, ink, line);
	const float bar = l->side - 36, used = known ? (total_gb - free_gb) / total_gb : 0;
	ui_round(l->x + 18, y + 50, bar, 8, 4, fade(ink, 0.28f), fade(ink, 0.28f));
	if (used > 0.04f)
		ui_round(l->x + 18, y + 50, bar * (used > 1 ? 1 : used), 8, 4, ink, ink);
}

static void shop_hero(int i, uint32_t mood)
{
	const ShopLook *l = shop_look();
	const float x = l->x + l->side + l->gap, w = l->w - l->side - l->gap, tx = x + 28, b = shop_button_high();
	if (STYLE == STYLE_SHELF)
		ui_shadow(x, l->y + 10, w, l->hero, l->r_hero, 30, 0x70000000);
	shop_scene(i, mood, x, l->y, w, l->hero, l->r_hero, 0.74f);
	char line[4][128];
	const int lines = split_lines(line, UI_BODY, 1, STYLE == STYLE_BLOCKS ? 340 : 410, 2, shop_about(i));
	// o bloco de texto fica no meio da altura
	const float drop = l->title == UI_POSTER ? 39 : 33; // as letras de pôster têm acentos altos
	float y = l->y + (l->hero - (drop + l->high + 8 + lines * 26 + 14 + 20 + 20 + b)) / 2;
	shop_badge(tx, y, shop_label(i));
	y += drop;
	shop_title(tx, y, 1, w * 0.62f, shop_name(i));
	y += l->high + 8;
	for (int k = 0; k < lines; k++, y += 26)
		ui_text(tx, y, UI_BODY, WHITE, 0, line[k]);
	y += 14;
	shop_note(i, tx, y);
	y += 40;
	const float used = shop_main_button(i, tx, y, false);
	shop_button(tx + used + 12, y, ICON_INFO, "Detalhes", false, false, 0);
}

// A capa na fila ou na grade. ring: a borda de quem está escolhido, 0 nos outros.
static void shop_card(int i, float x, float y, float w, float h, float ring)
{
	const ShopLook *l = shop_look();
	if (STYLE == STYLE_SHELF) {
		ui_shadow(x + 4, y + 8, w, h - 6, 6, 18, 0x80000000);
		ui_round(x, y, w, h, 5, 0xFF2A2623, 0xFF1B1816);
		shop_tile(i, x + 8, y + 4, w - 12, h - 8, 3);
		box_edge(x, y, 8, h, 4);
	} else {
		if (STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE)
			ui_shadow(x, y + 5, w, h, l->r_cover, 16, 0x50000000);
		shop_tile(i, x, y, w, h, l->r_cover);
	}
	// nome comprido ocupa duas linhas
	char name[4][128];
	const int lines = split_lines(name, UI_BOLD, 1, w - 14, 2, shop_name(i));
	const float dark = lines > 1 ? 100 : 76, top = y + h - 10 - lines * 20;
	ui_round(x, y + h - dark, w, dark, l->r_cover, 0x00000000, 0xF0000000);
	for (int k = 0; k < lines; k++)
		centered(x + w / 2, top + k * 20, UI_BOLD, WHITE, w - 14, name[k]);
	if (port_busy(i)) {
		ui_round(x + 12, top - 12, w - 24, 5, 2.5f, 0x60FFFFFF, 0x60FFFFFF);
		ui_round(x + 12, top - 12, (w - 24) * package_progress(), 5, 2.5f, WHITE, WHITE);
	} else if (!theme_of(i) && port_queued(i)) {
		char place[8];
		snprintf(place, sizeof place, "%dº", port_place(i));
		ui_round(x + w - 46, y + 8, 38, 26, 13, 0xD0000000, 0xD0000000);
		centered(x + w - 27, y + 12, UI_SMALLB, WHITE, 0, port_leaving(i) ? "X" : place);
	} else if (theme_of(i) ? theme_of(i)->have : port_state(i) == PORT_DONE) {
		ui_circle(x + w - 20, y + 20, 26, 0xB0000000);
		ui_icon(ICON_CHECK, x + w - 28, y + 12, 16, 0xFF7FE063);
	}
	if (ring > 0)
		ui_ring(x, y, w, h, l->r_cover, 0, ring, STYLE == STYLE_SWITCH ? ACCENT : ring < 4 ? 0x80FFFFFF : WHITE);
}

// a tábua onde as caixas ficam em pé
static void shop_board(float x, float y, float w)
{
	ui_rect(x, y, w, 16, 0xFF6B4A2E);
	ui_gradient(x, y, w, 4, 0x57FFFFFF, 0x1FFFFFFF);
	ui_gradient(x, y + 4, w, 12, 0x30000000, 0x80000000);
}

static void shop_row(int n, const int *row)
{
	static float scroll;
	const ShopLook *l = shop_look();
	const float x0 = l->x + l->side + l->gap, step = l->wide + l->between, end = STYLE == STYLE_BLOCKS ? l->x + l->w : 1280;
	const int at = place_of(row, n, shop_sel);
	const float most = n * step - l->between - (l->x + l->w - x0);
	float want = (at - 2) * step;
	want = want > most ? most : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.25f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	if (STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM)
		ui_text(x0, 424, UI_BOLD, WHITE, 0, shop_tab ? shop_tabs[shop_tab] : "Tudo na Loja");
	if (STYLE == STYLE_SHELF)
		shop_board(x0 - 12, l->row + l->tall, 1280 - x0 + 12);
	ui_clip(x0 - 10, l->row - 12, end - x0 + (end < 1280 ? 16 : 10), l->tall + (STYLE == STYLE_SHELF ? 12 : 24));
	for (int k = 0; k < n; k++) {
		const float x = x0 + k * step - scroll, y = l->row;
		if (x > end || x + l->wide < x0 - 10)
			continue;
		const int i = row[k];
		shop_card(i, x, y, l->wide, l->tall, k != at ? 0 : on_mine ? 2 : 4);
	}
	ui_noclip();
}

static void draw_shop_list(int i, uint32_t mood)
{
	const ShopLook *l = shop_look();
	int row[SHOP_MAX];
	const int n = shop_shown(row);
	shop_floor(mood);
	shop_top();
	shop_hero(i, STYLE == STYLE_SHELF ? shade(mood, 0.55f) : mood);
	shop_row(n, row);
	shop_side(l->row + l->tall);
	char where[64];
	snprintf(where, sizeof where, "%d de %d%s", place_of(row, n, i) + 1, n,
		shop_tab == TAB_THEMES && looks_failed() ? ", sem conexão para ver os da comunidade" : "");
	const ThemeItem *t = theme_of(i);
	if (t) {
		Hint list[5];
		int k = 0;
		if (!theme_loading(t) && (t->newer || !theme_in_use(t)))
			list[k++] = (Hint){ "A", theme_verb(t) };
		list[k++] = (Hint){ "Y", "Detalhes" };
		if (!theme_loading(t) && !(t->have && theme_fixed(t)))
			list[k++] = (Hint){ "X", t->have ? "Remover" : "Experimentar" };
		list[k++] = (Hint){ "BAIXO", "Ver todos" };
		list[k++] = (Hint){ "START", "Buscar" };
		shop_hints(list, k, where, false);
		return;
	}
	const bool busy = port_busy(i);
	Hint list[5];
	int k = 0;
	const bool queued = port_queued(i);
	if (!busy && !queued)
		list[k++] = (Hint){ "A", shop_action(i) };
	list[k++] = (Hint){ "Y", "Detalhes" };
	if (queued || (busy ? package_state() != PACKAGE_REMOVING : port_state(i) != PORT_NEW && !port_by_hand(i)))
		list[k++] = (Hint){ "X", queued ? "Tirar da fila" : busy ? "Cancelar" : "Remover" };
	list[k++] = (Hint){ "BAIXO", "Ver todos" };
	list[k++] = (Hint){ "START", "Buscar" };
	shop_hints(list, k, where, false);
}

// ---- a grade: tudo de uma vez, com busca e categorias ----

static void grid_side(float bottom)
{
	static float scroll;
	const ShopLook *l = shop_look();
	const uint32_t ink = shop_ink(), soft = STYLE == STYLE_BLOCKS ? WHITE : shop_soft();
	Group groups[GROUPS];
	int total;
	const int n = shop_groups(groups, &total) + 2;
	const float step = 46, top = l->y + 68, room = bottom - top - 10, most = (n - 1) * step > room ? (n - 1) * step - room : 0;
	shop_panel(l->x, l->y, l->side, bottom - l->y);
	float want = scroll;
	if (group_at > 0) {
		want = group_at * step - want > room ? group_at * step - room : want;
		want = (group_at - 1) * step < want ? (group_at - 1) * step : want;
	}
	want = want > most ? most : want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	const float x = l->x + 10, w = l->side - 20, r = l->r_small + 4;
	const uint32_t back = STYLE == STYLE_SWITCH ? 0x182D2D30 : 0x2EFFFFFF, edge = STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? ACCENT : WHITE;
	ui_round(x, l->y + 10, w, 46, r, back, back);
	ui_icon(ICON_KEYBOARD, x + 12, l->y + 23, 20, ink);
	ui_text(x + 42, l->y + 22, shop_query[0] ? UI_BOLD : UI_BODY, shop_query[0] ? ink : soft, w - 50, shop_query[0] ? shop_query : "Buscar");
	if (on_groups && group_at == 0)
		ui_border(x, l->y + 10, w, 46, r, 3, edge);
	ui_clip(l->x, top, l->side, room + 2);
	for (int k = 1; k < n; k++) {
		const float y = top + (k - 1) * step - scroll;
		if (y > top + room || y + step < top)
			continue;
		const char *name = k == 1 ? "Todos" : groups[k - 2].name;
		const bool on = k == 1 ? !group_name[0] : !strcmp(name, group_name);
		char count[12];
		snprintf(count, sizeof count, "%d", k == 1 ? total : groups[k - 2].count);
		if (on)
			ui_round(x, y, w, step - 2, r, back, back);
		if (on_groups && k == group_at)
			ui_border(x, y, w, step - 2, r, 3, edge);
		const float used = ui_width(UI_SMALL, count);
		ui_text(x + 12, y + 11, on ? UI_BOLD : UI_BODY, ink, w - 40 - used, name);
		ui_text(x + w - 12 - used, y + 13, UI_SMALL, soft, 0, count);
	}
	ui_noclip();
}

static int grid_columns(void) { return shop_look()->w - shop_look()->side - shop_look()->gap > 860 ? 6 : 5; }

static void draw_shop_grid(int i, uint32_t mood)
{
	static float scroll;
	const ShopLook *l = shop_look();
	int all[SHOP_MAX];
	const int n = grid_shown(all), at = place_of(all, n, i), columns = grid_columns();
	const float bottom = l->row + l->tall, x0 = l->x + l->side + l->gap, w = l->w - l->side - l->gap;
	const bool shelf = STYLE == STYLE_SHELF;
	shop_floor(mood);
	shop_top();
	grid_side(bottom);
	const uint32_t ink = STYLE == STYLE_BLOCKS ? WHITE : shop_ink(), soft = STYLE == STYLE_BLOCKS ? 0xFFD8DADD : shop_soft();
	char where[64], line[128];
	snprintf(where, sizeof where, "%d de %d", at + 1, n);
	if (!n) {
		if (shop_query[0])
			snprintf(line, sizeof line, "Nada com \"%s\" em %s", shop_query, shop_tabs[shop_tab]);
		else
			snprintf(line, sizeof line, "Nada aqui ainda");
		ui_text(x0, l->y + 4, UI_HEAD, ink, w, line);
		ui_text(x0, l->y + 40, UI_BODY, soft, w, shop_query[0] ? "Aperte B para limpar a busca, ou LB e RB para procurar em outra aba." : "O que você baixar aparece aqui.");
		const Hint list[] = { { "START", "Buscar" }, { "B", shop_query[0] ? "Limpar a busca" : "Voltar" } };
		shop_hints(list, 2, "", false);
		return;
	}
	// quem está escolhido, por escrito: a capa sozinha não diz o que ele é
	const char *label = shop_label(i);
	const float used = ui_width(UI_SMALL, label);
	ui_text(x0, l->y - 2, UI_HEAD, ink, w - used - 24, shop_name(i));
	ui_text(x0 + w - used, l->y + 8, UI_SMALL, soft, 0, label);
	ui_text(x0, l->y + 32, UI_BODY, soft, w, shop_about(i));

	const float gap = 12, cw = (w - gap * (columns - 1)) / columns, ch = cw * 4 / 3, step = ch + (shelf ? 34 : gap);
	const float top = l->y + 70, room = bottom - top;
	const int rows = (n + columns - 1) / columns;
	const float most = rows * step - (shelf ? 0 : gap) > room ? rows * step - (shelf ? 0 : gap) - room : 0;
	float want = scroll;
	const float y0 = at / columns * step;
	want = y0 + ch + 20 - want > room ? y0 + ch + 20 - room : want;
	want = y0 < want ? y0 : want;
	want = want > most ? most : want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	ui_clip(x0 - 10, top - 8, w + 20, room + 16);
	for (int r = 0; shelf && r < rows; r++) {
		const float y = top + r * step + ch - scroll;
		if (y > top - 20 && y < bottom + 8)
			shop_board(x0 - 10, y, w + 20);
	}
	for (int k = 0; k < n; k++) {
		const float x = x0 + k % columns * (cw + gap), y = top + k / columns * step - scroll;
		if (y < bottom + 8 && y + ch > top - 8)
			shop_card(all[k], x, y, cw, ch, k != at ? 0 : on_groups ? 2 : 4);
	}
	ui_noclip();

	Hint list[5];
	int k = 0;
	if (on_groups) {
		list[k++] = (Hint){ "A", group_at ? "Escolher" : "Escrever" };
	} else {
		list[k++] = (Hint){ "A", "Abrir" };
		const ThemeItem *t = theme_of(i);
		if (t ? t->have && !theme_loading(t) && !theme_fixed(t) : port_queued(i) || (port_busy(i) ? package_state() != PACKAGE_REMOVING : port_state(i) != PORT_NEW && !port_by_hand(i)))
			list[k++] = (Hint){ "X", !t && port_queued(i) ? "Tirar da fila" : !t && port_busy(i) ? "Cancelar" : "Remover" };
	}
	if (!on_groups && i < THEME_AT && port_state(i) == PORT_NEW && !port_busy(i) && !port_queued(i))
		list[k++] = (Hint){ "X", "Baixar" };
	list[k++] = (Hint){ "START", "Buscar" };
	list[k++] = (Hint){ "B", shop_query[0] ? "Limpar a busca" : "Voltar" };
	shop_hints(list, k, where, false);
}

// ---- telas cheias ----

static void shop_page(int i, uint32_t mood, float part)
{
	ui_rect(0, 0, 1280, 720, mood);
	shop_scene(i, mood, 0, 0, 1280, 560, 0, part);
	ui_gradient(0, 252, 1280, 309, mood & 0xFFFFFF, mood);
	const float x = shop_look()->x;
	ui_icon(ICON_BACK, x, 35, 22, WHITE);
	if (STYLE == STYLE_CATALOG || STYLE == STYLE_STEAM)
		ui_text(x + 32, 38, UI_TINY, WHITE, 0, "LOJA");
	else
		ui_text(x + 32, 35, UI_BOLD, WHITE, 0, "Loja");
}

enum { PB_MAIN, PB_UPDATE, PB_REMOVE, PB_TRY, PB_LEAVE };

static int shop_buttons(int i, int out[3])
{
	int n = 0;
	const ThemeItem *t = theme_of(i);
	out[n++] = PB_MAIN;
	if (t) {
		if (!theme_loading(t) && !(t->have && theme_fixed(t)))
			out[n++] = t->have ? PB_REMOVE : PB_TRY;
		return n;
	}
	if (port_queued(i)) {
		out[n++] = PB_LEAVE;
	} else if (port_state(i) != PORT_NEW && !port_busy(i)) {
		if (port_old(i))
			out[n++] = PB_UPDATE;
		if (!port_by_hand(i))
			out[n++] = PB_REMOVE;
	}
	return n;
}

static const char *const pressed_names[] = { "", "Atualizar", "Remover", "Experimentar", "Tirar da fila" };

static void theme_facts(const ThemeItem *t)
{
	const ShopLook *l = shop_look();
	const Theme *own = &themes[t->style];
	const uint32_t *c = t->look ? t->look->colours : (const uint32_t[]){ own->bg, 0, 0, own->card, 0, own->accent, own->panel };
	char size[32];
	snprintf(size, sizeof size, t->look && theme_kb(t->look) ? "%u KB" : t->look ? "Menos de 1 KB" : "Já está na dash", t->look ? theme_kb(t->look) : 0);
	const char *const facts[][2] = {
		{ "Feito por", t->look ? t->look->author[0] ? t->look->author : "Sem nome" : "Nossa Dash" },
		{ "O que muda", !t->look ? "A tela inteira" : t->look->paper.hash[0] ? "Cores e fundo" : "Cores" },
		{ "Feito sobre", t->look ? own->name : "Estilo próprio" },
		{ "Tamanho", size },
	};
	const float step = l->w / 5;
	for (int i = 0; i < 4; i++) {
		ui_text(l->x + i * step, 548, UI_SMALL, 0xFFCED2D6, step - 20, facts[i][0]);
		ui_text(l->x + i * step, 571, UI_BOLD, WHITE, step - 20, facts[i][1]);
	}
	static const uint8_t which[] = { 0, 6, 3, 5 }; // fundo, painel, cartão e destaque
	ui_text(l->x + 4 * step, 548, UI_SMALL, 0xFFCED2D6, 0, "Cores");
	for (int i = 0; i < 4; i++) {
		ui_circle(l->x + 4 * step + 14 + i * 36, 588, 30, 0x60FFFFFF);
		ui_circle(l->x + 4 * step + 14 + i * 36, 588, 27, 0xFF000000 | c[which[i]]);
	}
}

static void draw_shop_details(int i, uint32_t mood)
{
	const ShopLook *l = shop_look();
	shop_page(i, mood, 0.8f);
	const float grow = l->title == UI_BIG ? 1.35f / (l->size / 0.94f) : l->title == UI_WIDE ? 1.35f : 1.33f;
	char line[4][128];
	const int lines = split_lines(line, UI_NAME, 1, 500, 3, shop_about(i));
	float y = 120;
	shop_badge(l->x, y, shop_label(i));
	y += 35;
	shop_title(l->x, y, grow, 760, shop_name(i));
	y += l->high * grow + 10;
	for (int k = 0; k < lines; k++, y += 30)
		ui_text(l->x, y, UI_NAME, WHITE, 0, line[k]);
	y += 16;
	shop_note(i, l->x, y);
	y += 46;
	int buttons[3];
	const int n = shop_buttons(i, buttons);
	shop_pressed = shop_pressed >= n ? n - 1 : shop_pressed;
	float x = l->x;
	for (int k = 0; k < n; k++) {
		const bool lit = k == shop_pressed && n > 1;
		x += 14 + (buttons[k] == PB_MAIN ? shop_main_button(i, x, y, lit)
			: shop_button(x, y, buttons[k] == PB_UPDATE ? ICON_REFRESH : buttons[k] == PB_TRY ? ICON_EYE : ICON_CLOSE, pressed_names[buttons[k]], false, lit, 0));
	}
	if (theme_of(i)) {
		const ThemeItem *t = theme_of(i);
		theme_facts(t);
		Hint list[2];
		int k = 0;
		const int what = buttons[shop_pressed];
		if (what != PB_MAIN || (!theme_loading(t) && (t->newer || !theme_in_use(t))))
			list[k++] = (Hint){ "A", what == PB_MAIN ? theme_verb(t) : pressed_names[what] };
		list[k++] = (Hint){ "B", "Voltar" };
		shop_hints(list, k, t->look ? "Só cores e imagem, nunca programa" : "", true);
		return;
	}
	// ficha
	const Port *p = port_at(i);
	char size[24], where[128], needs[72];
	size_text(p->size, size, sizeof size);
	snprintf(where, sizeof where, "%s", p->folder);
	char *slash = strchr(where, '\\');
	if (slash) {
		char rest[96];
		snprintf(rest, sizeof rest, "%s", slash + 1);
		snprintf(slash, sizeof where - (size_t)(slash - where), ", %s", strrchr(rest, '\\') ? strrchr(rest, '\\') + 1 : rest);
	}
	snprintf(needs, sizeof needs, "%s", p->needs[0] ? p->needs : "Nada seu");
	if (needs[0] >= 'a' && needs[0] <= 'z')
		needs[0] = (char)(needs[0] - 32);
	const struct {
		const char *name, *text;
	} facts[] = { { "Precisa de", needs }, { "Tamanho", size }, { "Versão", p->version }, { "Vai para", where }, { "Feito por", p->author },
		{ "Licença", p->licence } };
	const float step = l->w / 6;
	for (int k = 0; k < 6; k++) {
		const float fx = l->x + k * step;
		ui_text(fx, 548, UI_SMALL, 0xFFCED2D6, step - 20, facts[k].name);
		char part[4][128];
		const int m = split_lines(part, UI_BOLD, 1, step - 22, 3, facts[k].text);
		for (int j = 0; j < m; j++)
			ui_text(fx, 571 + j * 24, UI_BOLD, WHITE, step - 20, part[j]);
	}
	const bool cancel = port_busy(i) && package_state() != PACKAGE_REMOVING;
	const char *act = port_busy(i) ? "Cancelar" : buttons[shop_pressed] == PB_MAIN ? shop_action(i) : pressed_names[buttons[shop_pressed]];
	const Hint list[] = { { port_busy(i) ? "X" : "A", act }, { "B", "Voltar" } };
	const bool none = port_busy(i) ? !cancel : port_queued(i) && buttons[shop_pressed] == PB_MAIN;
	shop_hints(list + none, 2 - none, "Baixa direto da página oficial do projeto", true);
}

static void draw_port_lacks(int i, uint32_t mood)
{
	const ShopLook *l = shop_look();
	const Port *p = port_at(i);
	shop_page(i, mood, 0.62f);
	char title[96], line[4][128], text[3][200], ip[32];
	shop_status(i, title, sizeof title);
	shop_title(l->x, 92, l->title == UI_WIDE ? 0.9f : l->title == UI_POSTER ? 0.84f : 0.8f, 700, title);
	const float grow = l->title == UI_WIDE ? 0.9f : 0.84f;
	float y = 100 + l->high * grow;
	char about[160];
	snprintf(about, sizeof about, strstr(p->needs, " seu") ? "O %s já está instalado. O resto é seu: copie do PC."
		: "O %s já está instalado. Esta parte vem de outro lugar.", p->name);
	int n = split_lines(line, UI_BODY, 1, 560, 2, about);
	for (int k = 0; k < n; k++, y += 26)
		ui_text(l->x, y, UI_BODY, WHITE, 0, line[k]);
	y += 22;
	char pick_up[64];
	snprintf(pick_up, sizeof pick_up, "Pegue %s", p->lacks);
	snprintf(text[0], sizeof text[0], "%s", p->tip);
	if (!ftp_on || !ftp_allowed)
		snprintf(text[1], sizeof text[1], "O FTP está desligado. Ligue em Configurações, Rede, ou use um pendrive.");
	else if (online(ip))
		snprintf(text[1], sizeof text[1], "Num programa de FTP, abra %s, porta 2121. Um pendrive também serve.", ip);
	else
		snprintf(text[1], sizeof text[1], "Falta ligar o Xbox na rede. Um pendrive também serve.");
	// "roms\*" quer dizer dentro da pasta roms
	char sub[96];
	snprintf(sub, sizeof sub, "%s", p->check);
	sub[strcspn(sub, "|")] = 0;
	char *star = strstr(sub, "\\*");
	if (star)
		*star = 0;
	snprintf(text[2], sizeof text[2], "Hdd1\\%s%s%s", p->folder, star ? "\\" : "", star ? sub : "");
	const char *const steps[] = { pick_up, "Abra o Xbox no PC pelo FTP", "Copie para esta pasta do HD" };
	for (int k = 0; k < 3; k++) {
		char number[4];
		snprintf(number, sizeof number, "%d", k + 1);
		if (l->title == UI_POSTER)
			ui_text(l->x, y + 3, UI_POSTER_SMALL, WHITE, 0, number);
		else
			ui_text(l->x, y - 4, UI_TITLE, WHITE, 0, number);
		ui_text(l->x + 52, y, UI_NAME, WHITE, 600, steps[k]);
		n = split_lines(line, UI_BODY, 1, 540, 3, text[k]);
		for (int j = 0; j < n; j++)
			ui_text(l->x + 52, y + 30 + j * 24, UI_BODY, 0xFFE3E5E7, 0, line[j]);
		y += 30 + n * 24 + 18;
	}
	shop_button(l->x, y + 4, ICON_CHECK, port_asked > 0 ? "Procurando..." : "Já copiei", true, false, 0);
	shop_hints((const Hint[]){ { "A", "Já copiei" }, { "B", "Deixar para depois" } }, 2, NULL, true);
}

static void draw_shop_remove(int i)
{
	ui_rect(0, 0, 1280, 720, 0xA8000000);
	const float w = 540, h = 232, x = 640 - w / 2, y = 360 - h / 2, r = shop_look()->r_hero;
	ui_round(x, y, w, h, r > 8 ? r : 8, 0xFF1A1D22, 0xFF1A1D22);
	char line[64];
	snprintf(line, sizeof line, "Remover %s?", shop_name(i));
	ui_text(x + 32, y + 30, UI_HEAD, WHITE, w - 64, line);
	const ThemeItem *t = theme_of(i);
	ui_text(x + 32, y + 74, UI_BODY, 0xFFE3E5E7, w - 64, !t ? "Sai do HD só o que a loja instalou."
		: theme_in_use(t) ? "É o tema de agora: a dash volta para o SteamOS." : "Ele sai da lista de temas.");
	ui_text(x + 32, y + 100, UI_BODY, 0xFFE3E5E7, w - 64, t ? "Dá para instalar de novo quando quiser." : "Os arquivos que você copiou continuam lá.");
	const float b = y + h - 28 - shop_button_high(), used = shop_key_button(x + 32, b, "A", "Remover", true);
	shop_key_button(x + 44 + used, b, "B", "Cancelar", false);
}

static void draw_shop(void)
{
	shop_settle();
	if (shop_empty()) {
		shop_floor(BG);
		return;
	}
	still++;
	const int i = shop_sel, under_it = shop == SHOP_REMOVE ? shop_from : shop;
	const uint32_t mood = wall_now(shop_mood(i));
	if (under_it == SHOP_DETAILS)
		draw_shop_details(i, mood);
	else if (under_it == SHOP_LACKS)
		draw_port_lacks(i, mood);
	else if (under_it == SHOP_GRID)
		draw_shop_grid(i, mood);
	else
		draw_shop_list(i, mood);
	if (shop == SHOP_REMOVE)
		draw_shop_remove(i);
}

// ---- para as outras telas ----

// Os primeiros da lista que ainda não estão no Xbox, para mostrar fora da loja. Devolve quantos.
static int shop_picks(int *out, int max)
{
	ports_start();
	int n = 0;
	for (int i = 0; i < ports_count() && n < max; i++)
		if (port_state(i) == PORT_NEW)
			out[n++] = i;
	return n;
}

static const char *shop_pick_name(int pick) { return pick >= 0 && pick < ports_count() ? port_at(pick)->name : ""; }

static void shop_pick_draw(int pick, float x, float y, float w, float h, float radius)
{
	if (pick >= 0 && pick < ports_count())
		shop_tile(pick, x, y, w, h, radius);
}
