// Estilo Xbox 360: a última dash oficial, de blocos com abas em cima, com cara de hoje. Incluído por main.c.
// Cada aba é uma página de blocos de 1040x460; as vizinhas aparecem apagadas nas beiradas da tela.

enum { PAGE_HOME, PAGE_SHOP, PAGE_SOCIAL, PAGE_GAMES, PAGE_PROGRAMS, PAGE_SETTINGS, PAGES };
enum { B_LINK, B_ART, B_PROGRAM, B_RANK, B_EMPTY }; // B_EMPTY só ocupa o lugar e não recebe o foco

// o que o A faz num bloco ou num atalho; os blocos que têm item abrem o jogo ou o programa
enum { TO_LIBRARY, TO_SHOP, TO_COMMUNITY, TO_SECTION, TO_GO, TO_RESCAN };

typedef struct {
	int kind, act, arg, item;
	float x, y, w, h;
	uint32_t top, low;
	UiIcon icon;
	const char *name, *sub;
	int number; // ao lado do ícone; 0 não aparece
} Block;

enum { MAX_BLOCKS = 14, BLOCK_X = 120, BLOCK_Y = 146, PAGE_STEP = 1080, PAGE_W = 1040, PAGE_H = 460 };
static const char *const page_names[PAGES] = { "início", "loja", "social", "jogos", "programas", "ajustes" };
static Block blocks[PAGES][MAX_BLOCKS];
static int block_count[PAGES], block_sel[PAGES] = { 3, 0, 3, 3, 3, 0 }, block_page;

// o verde dos blocos, ou a cor de destaque de um tema da comunidade
#define LEAF_TOP (skin[0] ? ACCENT : 0xFF1FA32A)
#define LEAF_LOW (skin[0] ? shade(ACCENT, 0.62f) : 0xFF0C7A17)
#define LEAF LEAF_TOP, LEAF_LOW
#define SLATE 0xFF39424A, 0xFF20262B

static void add_block(int p, Block b)
{
	if (block_count[p] < MAX_BLOCKS)
		blocks[p][block_count[p]++] = b;
}

static void link_block(int p, float x, float y, float w, float h, uint32_t top, uint32_t low, UiIcon icon, const char *name, int number, int act, int arg)
{
	add_block(p, (Block){ .kind = B_LINK, .act = act, .arg = arg, .item = -1, .x = x, .y = y, .w = w, .h = h, .top = top, .low = low,
		.icon = icon, .name = name, .number = number });
}

// o jogo ou programa na vaga; sem nenhum, um bloco vazio
static void item_block(int p, float x, float y, float w, float h, int item, int colour)
{
	static const uint32_t top[] = { 0xFF2B7BD6, 0xFF7A4FD0, 0xFFD98613, 0xFFCF3B4A, 0xFF158F8C };
	static const uint32_t low[] = { 0xFF134A94, 0xFF44237F, 0xFF995203, 0xFF861626, 0xFF075553 };
	Block b = { .kind = item < 0 ? B_EMPTY : p == PAGE_PROGRAMS ? B_PROGRAM : B_ART, .item = item, .x = x, .y = y, .w = w, .h = h,
		.top = top[colour % 5], .low = low[colour % 5] };
	if (item >= 0)
		b.name = items[item].name;
	add_block(p, b);
}

// Se a seleção caiu numa vaga vazia, vai para o primeiro bloco que serve.
static void fix_block(int p)
{
	int *s = &block_sel[p];
	if (*s < block_count[p] && blocks[p][*s].kind != B_EMPTY)
		return;
	for (*s = 0; *s < block_count[p] - 1 && blocks[p][*s].kind == B_EMPTY; (*s)++)
		;
}

// Monta as páginas. Usa shown como rascunho: chamar antes de filter() pôr a lista da tela.
static void arrange_blocks(void)
{
	enum { BIG = 6 };
	int games[BIG], programs[5], picks[4];
	filter(HOME_GAMES);
	for (int i = 0; i < BIG; i++)
		games[i] = i < shown_count ? shown[i] : -1;
	filter(HOME_PROGRAMS);
	for (int i = 0; i < 5; i++)
		programs[i] = i < shown_count ? shown[i] : -1;
	// na aba jogos: os favoritos, depois os que não estão no início, depois qualquer um
	int n = 0;
	for (int pass = 0; pass < 3; pass++)
		for (int i = 0; i < count && n < 4; i++) {
			bool twice = !items[i].game, front = false;
			for (int k = 0; k < n; k++)
				twice |= picks[k] == i;
			for (int k = 0; k < BIG; k++)
				front |= games[k] == i;
			if (!twice && (pass == 0 ? find(favs, fav_count, items[i].path) >= 0 : pass == 2 || !front))
				picks[n++] = i;
		}
	while (n < 4)
		picks[n++] = -1;
	memset(block_count, 0, sizeof block_count);

	enum { H = 148 };
	int p = PAGE_HOME;
	link_block(p, 0, 0, 196, H, LEAF, ICON_PAD, "Meus jogos", tab_count(ALL_GAMES), TO_LIBRARY, ALL_GAMES);
	link_block(p, 0, 156, 196, H, LEAF, ICON_STAR, "Favoritos", tab_count(FAVORITES), TO_LIBRARY, FAVORITES);
	link_block(p, 0, 312, 196, H, 0xFF2B7BD6, 0xFF134A94, ICON_BAG, "Loja", 0, TO_SHOP, TAB_ALL);
	if (games[0] >= 0) {
		item_block(p, 204, 0, 624, 304, games[0], 0);
	} else {
		link_block(p, 204, 0, 624, 304, SLATE, ICON_REFRESH, "Nenhum jogo ainda", 0, TO_RESCAN, 0);
		blocks[p][3].sub = "Copie os jogos para Hdd1\\Games, cada um na sua pasta, e aperte A.";
	}
	item_block(p, 204, 312, 308, H, games[1], 0);
	item_block(p, 520, 312, 308, H, games[2], 0);
	for (int i = 0; i < 3; i++)
		item_block(p, 836, i * 156, 204, H, games[3 + i], 0);

	p = PAGE_SHOP;
	link_block(p, 0, 0, 624, PAGE_H, 0xFF2B7BD6, 0xFF0F3A78, ICON_BAG, "Loja", 0, TO_SHOP, TAB_ALL);
	blocks[p][0].sub = "Ports, emuladores, programas e temas para baixar";
	link_block(p, 632, 0, 200, H, LEAF, ICON_PAD, "Ports", 0, TO_SHOP, TAB_PORTS);
	link_block(p, 840, 0, 200, H, LEAF, ICON_CPU, "Emuladores", 0, TO_SHOP, TAB_EMULATORS);
	link_block(p, 632, 156, 200, H, LEAF, ICON_APPS, "Programas", 0, TO_SHOP, TAB_APPS);
	link_block(p, 840, 156, 200, H, 0xFF7A4FD0, 0xFF44237F, ICON_PALETTE, "Temas", 0, TO_SHOP, TAB_THEMES);
	link_block(p, 632, 312, 408, H, SLATE, ICON_CHECK_FULL, "Instalados", 0, TO_SHOP, TAB_MINE);

	p = PAGE_SOCIAL;
	link_block(p, 0, 0, 196, H, LEAF, ICON_USERS, "Amigos", 0, TO_COMMUNITY, CT_FRIENDS);
	link_block(p, 0, 156, 196, H, LEAF, ICON_WIFI, "Jogar online", 0, TO_COMMUNITY, CT_SERVERS);
	link_block(p, 0, 312, 196, H, LEAF, ICON_USER, "Meu perfil", 0, TO_GO, GO_WHO);
	link_block(p, 204, 0, 624, 460, 0xFF2F6F86, 0xFF123644, ICON_MESSAGES, "Chat da comunidade", 0, TO_COMMUNITY, CT_CHAT);
	blocks[p][3].sub = "Converse com quem usa a Nossa Dash";
	link_block(p, 836, 0, 204, 460, SLATE, ICON_ROOMS, "Salas", 0, TO_COMMUNITY, CT_ROOMS);

	p = PAGE_GAMES;
	link_block(p, 0, 0, 196, H, LEAF, ICON_PAD, "Meus jogos", tab_count(ALL_GAMES), TO_LIBRARY, ALL_GAMES);
	link_block(p, 0, 156, 196, H, LEAF, ICON_DATABASE, "HD do Xbox", tab_count(ON_DISK), TO_LIBRARY, ON_DISK);
	link_block(p, 0, 312, 196, H, LEAF, ICON_FOLDER, "Pendrive", tab_count(ON_STICK), TO_LIBRARY, ON_STICK);
	for (int i = 0; i < 4; i++)
		item_block(p, 204 + i % 2 * 316, i / 2 * 234, 308, 226, picks[i], 0);
	for (int i = 0; i < top_count && i < 5; i++)
		add_block(p, (Block){ .kind = B_RANK, .item = tops[i], .x = 842, .y = 44 + i * 82, .w = 192, .h = 80, .name = items[tops[i]].name });

	p = PAGE_PROGRAMS;
	link_block(p, 0, 0, 196, H, LEAF, ICON_APPS, "Meus programas", tab_count(PROGRAMS), TO_LIBRARY, PROGRAMS);
	link_block(p, 0, 156, 196, H, LEAF, ICON_FOLDER, "Arquivos", 0, TO_GO, GO_FILES);
	link_block(p, 0, 312, 196, H, LEAF, ICON_DISC, "Copiar disco", 0, TO_GO, GO_DISC);
	item_block(p, 204, 0, 624, 304, programs[0], 0);
	item_block(p, 204, 312, 308, H, programs[1], 1);
	item_block(p, 520, 312, 308, H, programs[2], 2);
	item_block(p, 836, 0, 204, 226, programs[3], 3);
	item_block(p, 836, 234, 204, 226, programs[4], 4);

	static const struct {
		UiIcon icon;
		const char *name;
		int act, arg;
	} settings[] = { { ICON_PALETTE, "Aparência", TO_SECTION, SEC_LOOK }, { ICON_GRID, "Biblioteca", TO_SECTION, SEC_LIBRARY },
		{ ICON_USER, "Perfis", TO_SECTION, SEC_PROFILES }, { ICON_WIFI, "Rede", TO_SECTION, SEC_NET }, { ICON_PAD, "Controles", TO_SECTION, SEC_PADS },
		{ ICON_DATABASE, "Armazenamento", TO_SECTION, SEC_DISK }, { ICON_INFO, "Sobre", TO_SECTION, SEC_ABOUT }, { ICON_POWER, "Desligar", TO_GO, GO_POWER } };
	for (int i = 0; i < 8; i++)
		link_block(PAGE_SETTINGS, i % 4 * 262, i / 4 * 234, 254, 226, LEAF, settings[i].icon, settings[i].name, 0, settings[i].act, settings[i].arg);
	for (int i = 0; i < PAGES; i++)
		fix_block(i);
}

// a página de programas usa uma lista só com eles
static bool on_programs(void) { return block_page == PAGE_PROGRAMS; }

static const Block *block_now(void)
{
	return &blocks[block_page][block_sel[block_page]];
}

// O bloco mais perto na direção apertada, ou -1 se ali acaba a página.
static int near_block(int dx, int dy)
{
	const Block *a = block_now();
	int best = -1;
	float score = 1e9f;
	for (int i = 0; i < block_count[block_page]; i++) {
		const Block *b = &blocks[block_page][i];
		const float ahead = dx > 0 ? b->x - a->x - a->w : dx < 0 ? a->x - b->x - b->w : dy > 0 ? b->y - a->y - a->h : a->y - b->y - b->h;
		if (b == a || b->kind == B_EMPTY || ahead < -1)
			continue;
		// distância de lado entre os dois, e a dos centros só para desempatar
		const float a0 = dx ? a->y : a->x, a1 = a0 + (dx ? a->h : a->w), b0 = dx ? b->y : b->x, b1 = b0 + (dx ? b->h : b->w);
		const float apart = b0 > a1 ? b0 - a1 : a0 > b1 ? a0 - b1 : 0, mid = (b0 + b1 - a0 - a1) / 2;
		// para cima e para baixo só vale o que está na mesma coluna
		if (dy && apart > 0)
			continue;
		const float s = ahead + apart * 4 + (mid < 0 ? -mid : mid) * 0.3f;
		if (s < score) {
			score = s;
			best = i;
		}
	}
	return best;
}

// Troca de página entrando pelo lado de onde veio, na altura em que estava.
static void enter_page(int to, bool from_left)
{
	const Block a = *block_now();
	block_page = to;
	float score = 1e9f;
	for (int i = 0; i < block_count[block_page]; i++) {
		const Block *b = &blocks[block_page][i];
		const float side = from_left ? b->x : PAGE_W - b->x - b->w, off = b->y + b->h / 2 - a.y - a.h / 2, s = side * 8 + (off < 0 ? -off : off);
		if (b->kind != B_EMPTY && s < score) {
			score = s;
			block_sel[block_page] = i;
		}
	}
}

// ---- desenho ----

// Quebra o texto em até max linhas; o que não couber fica na última, para o "…" de ui_text. Devolve quantas usou.
static int split_lines(char line[4][128], UiFont font, float size, float w, int max, const char *s)
{
	int n = 0;
	max = max > 4 ? 4 : max;
	while (*s && n < max) {
		size_t end = 0, at = 0;
		while (s[at] && at < sizeof line[0] - 1) {
			while (s[at] && s[at] != ' ' && at < sizeof line[0] - 1)
				at++;
			snprintf(line[n], sizeof line[0], "%.*s", (int)at, s);
			// na última linha vai tudo, e o corte fica com ui_text
			if (end && n < max - 1 && ui_width(font, line[n]) * size > w)
				break;
			end = at;
			while (s[at] == ' ')
				at++;
		}
		snprintf(line[n++], sizeof line[0], "%.*s", (int)end, s);
		s += end;
		while (*s == ' ')
			s++;
	}
	return n;
}

// Texto em poucas linhas, com o meio em cy; o que não couber na última termina em "…". Devolve quantas usou.
static int short_lines(float x, float cy, UiFont font, float size, uint32_t argb, float w, float step, int max, const char *s)
{
	char line[4][128];
	const int n = split_lines(line, font, size, w, max, s);
	for (int i = 0; i < n; i++)
		ui_text_sized(x, cy + (i - n / 2.0f) * step, font, size, argb, w, line[i]);
	return n;
}

static void blocks_floor(uint32_t alpha)
{
	const uint32_t a = alpha << 24;
	if (skin[0]) {
		const Cover *own = paper[0] ? banner_get(paper) : NULL;
		if (own)
			fill_image(&own->texture, (float)own->width / own->height, false, 0, 0, 1280, 720, 0, a | 0xFFFFFF);
		else
			ui_gradient(0, 0, 1280, 720, a | (shade(BG, 0.7f) & 0xFFFFFF), a | (BG & 0xFFFFFF));
		return;
	}
	ui_gradient(0, 0, 1280, 288, a | 0x101315, a | 0x1F2427);
	ui_gradient(0, 288, 1280, 288, a | 0x1F2427, a | 0x3B4347);
	ui_gradient(0, 576, 1280, 44, a | 0x3B4347, a | 0x4D565B);
	ui_gradient(0, 620, 1280, 100, a | 0x4D565B, a | 0x2A3033);
}

static const char *player_name(void)
{
	return signed_name[0] ? signed_name : "Sem perfil";
}

static void blocks_corner(void)
{
	avatar(1120, 26, 40, 6);
	float x = 1104 - ui_width(UI_BOLD, player_name());
	ui_text(x, 35, UI_BOLD, WHITE, 0, player_name());
	x -= 16 + ui_width(UI_BODY, clock_text());
	ui_text(x, 35, UI_BODY, WHITE, 0, clock_text());
	ui_icon(ICON_WIFI, x - 38, 35, 22, online(NULL) ? WHITE : 0x60FFFFFF);
}

// os botões com a cor de cada um no controle
static void blocks_hints(const Hint *list, int n)
{
	float x = 120;
	for (int i = 0; i < n; i++) {
		const char k = list[i].button[1] ? 0 : list[i].button[0];
		const uint32_t colour = k == 'A' ? 0xFF4C9A10 : k == 'B' ? 0xFFC8262C : k == 'X' ? 0xFF1F66C1 : k == 'Y' ? 0xFFD99A00 : 0xFF5B656B;
		float w = ui_width(UI_SMALLB, list[i].button) + 16;
		w = w < 28 ? 28 : w;
		ui_round(x, 660, w, 28, 14, colour, colour);
		centered(x + w / 2, 665, UI_SMALLB, WHITE, 0, list[i].button);
		x += w + 9;
		x += ui_text(x, 663, UI_BODY, WHITE, 0, list[i].text) + 26;
	}
}

static const char *where_from(int n)
{
	const int d = drive_of(items[n].path);
	return !strncmp(items[n].path, "dvd:", 4) ? "Leitor de disco" : d >= 0 ? drives[d].label : "HD do Xbox";
}

static bool has_art(int n)
{
	return banner_get(items[n].path) || cover_get(items[n].path);
}

// wide sem o nome no meio, para as telas que já o escrevem embaixo
static void plain_wide(int n, float x, float y, float w, float h, float radius)
{
	if (has_art(n)) {
		wide(n, x, y, w, h, radius);
		return;
	}
	const float s = h > 250 ? 144 : 56;
	ui_round(x, y, w, h, radius, art_top[n % 6], art_low[n % 6]);
	ui_icon(item_icon(n), x + (w - s) / 2, y + h * 0.4f - s / 2, s, WHITE);
}

static void draw_block(const Block *b, float left, bool lit, float grow)
{
	const float s = lit ? 0.02f * grow : 0;
	const float x = left + b->x - b->w * s / 2, y = BLOCK_Y + b->y - b->h * s / 2, w = b->w * (1 + s), h = b->h * (1 + s);
	const bool big = b->w > 600;
	if (b->kind == B_RANK) {
		if (lit)
			ui_round(x, y, w, h, 6, LEAF);
		clean_tile(b->item, x + 8, y + 6, 56, 68, 4, false);
		short_lines(x + 74, y + h / 2, UI_SMALLB, 1, lit ? WHITE : 0xFF1A1F22, w - 78, 19, 3, b->name);
		return;
	}
	if (lit)
		ui_shadow(x, y + 18, w, h, 8, 44, 0xA0000000);
	else if (b->kind != B_EMPTY)
		ui_shadow(x, y + 4, w, h, 8, 12, 0x58000000);
	const float text = big ? 22 : 14;
	if (b->kind == B_EMPTY) {
		ui_round(x, y, w, h, 8, 0x14FFFFFF, 0x0CFFFFFF);
		return;
	}
	if (b->kind == B_ART || (b->kind == B_PROGRAM && has_art(b->item))) {
		plain_wide(b->item, x, y, w, h, 8);
		const float dark = big ? 150 : 84;
		ui_round(x, y + h - dark, w, dark, 8, 0x00000000, 0xD0000000);
	} else {
		ui_round(x, y, w, h, 8, b->top, b->low);
	}
	if (b->kind == B_LINK || b->kind == B_PROGRAM) {
		const UiIcon icon = b->kind == B_PROGRAM ? item_icon(b->item) : b->icon;
		const bool art = b->kind == B_PROGRAM && has_art(b->item);
		const float size = big ? 144 : b->h > 300 ? 56 : 52;
		char number[12] = "";
		if (b->number)
			snprintf(number, sizeof number, "%d", b->number);
		const float nw = b->number ? 12 + ui_width(UI_HUGE, number) * 0.75f : 0, cx = x + (w - size - nw) / 2, cy = y + (h - (big ? 70 : 34) - size) / 2;
		if (!art)
			ui_icon(icon, cx, cy, size, WHITE);
		if (b->number)
			ui_text_sized(cx + size + 12, cy + size / 2 - 27, UI_HUGE, 0.75f, WHITE, 0, number);
	}
	if (big) {
		char line[96];
		const char *sub = b->sub;
		if (b->item >= 0) {
			snprintf(line, sizeof line, "%s, %s", played(b->item), where_from(b->item));
			sub = line;
		}
		ui_text(x + text, y + h - 86, UI_TITLE, WHITE, w - 2 * text, b->name);
		ui_text(x + text, y + h - 40, UI_BODY, WHITE, w - 2 * text, sub ? sub : "");
	} else {
		const bool star = b->kind == B_ART && find(favs, fav_count, items[b->item].path) >= 0;
		ui_text(x + text, y + h - 32, UI_BOLD, WHITE, w - 2 * text - (star ? 24 : 0), b->name);
		if (star)
			ui_icon(ICON_STAR_FULL, x + w - 34, y + h - 31, 18, WHITE);
	}
	if (lit)
		ui_ring(x, y, w, h, 8, 0, 4, WHITE);
}

static void home_blocks(void)
{
	static float at, grow;
	static int lit_page = -1, lit_block;
	at += (block_page - at) * 0.2f;
	if (at - block_page < 0.001f && block_page - at < 0.001f)
		at = block_page;
	if (lit_page != block_page || lit_block != block_sel[block_page])
		grow = 0;
	lit_page = block_page;
	lit_block = block_sel[block_page];
	grow += (1 - grow) * 0.35f;

	blocks_floor(255);
	ui_glow(640, 620, 900, 420, 0x30DCFFE0);
	blocks_corner();
	float x = 120;
	for (int i = 0; i < PAGES; i++) {
		// a escolhida é mais forte e um pouco mais larga
		const UiFont font = i == block_page ? UI_TITLE : UI_LIGHT;
		x += ui_text(x, i == block_page ? 81 : 80, font, i == block_page ? WHITE : 0x99FFFFFF, 0, page_names[i]) + 32;
	}
	for (int p = 0; p < PAGES; p++) {
		const float left = BLOCK_X + (p - at) * PAGE_STEP;
		if (left > 1280 || left + PAGE_W < 0)
			continue;
		if (p == PAGE_GAMES) {
			ui_shadow(left + 836, BLOCK_Y + 4, 204, PAGE_H, 8, 12, 0x58000000);
			ui_round(left + 836, BLOCK_Y, 204, PAGE_H, 8, 0xFFF3F5F5, 0xFFE3E7E7);
			ui_text(left + 852, BLOCK_Y + 14, UI_BOLD, LEAF_LOW, 0, "Mais abertos");
			if (!top_count)
				paragraph(left + 852, BLOCK_Y + 52, UI_SMALL, 0xFF4A5257, 176, 21, "Os jogos que você mais abrir aparecem aqui.", false);
		}
		for (int pass = 0; pass < 2; pass++)
			for (int i = 0; i < block_count[p]; i++) {
				const bool lit = p == block_page && i == block_sel[p];
				if (lit == (pass == 1))
					draw_block(&blocks[p][i], left, lit, grow);
			}
		// as vizinhas ficam apagadas: o próprio fundo por cima, quase inteiro
		const float off = p > at ? p - at : at - p;
		if (off > 0.004f) {
			ui_clip(left - 12, BLOCK_Y - 8, PAGE_W + 24, PAGE_H + 40);
			const float over = (off > 1 ? 1 : off) * 0.68f;
			blocks_floor((uint32_t)(over * 255));
			ui_glow(640, 620, 900, 420, fade(0x30DCFFE0, over));
			ui_noclip();
		}
	}
	const Block *b = block_now();
	if (b->item >= 0)
		blocks_hints((const Hint[]){ { "A", items[b->item].game ? "Jogar" : "Abrir" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "LB RB", "Abas" }, { "START", "Menu" } }, 5);
	else
		blocks_hints((const Hint[]){ { "A", "Escolher" }, { "LB RB", "Abas" }, { "START", "Menu" } }, 3);
}

// ---- biblioteca: duas fileiras que correm para o lado ----

static void library_blocks(void)
{
	enum { STEP = 164, W = 156, H = 190 };
	static float scroll, grow;
	static int lit = -1;
	const int n = selected < shown_count ? shown[selected] : -1;
	grow = lit == n ? grow + (1 - grow) * 0.35f : 0;
	lit = n;
	blocks_floor(255);
	ui_glow(640, 620, 900, 420, 0x30DCFFE0);
	blocks_corner();
	ui_text_sized(120, 22, UI_HUGE, 0.75f, WHITE, 0, tab == PROGRAMS ? "meus programas" : "meus jogos");
	if (tab != PROGRAMS)
		list_row(&(ListLook){ 38, 14, 4, 6, UI_BODY, WHITE, 0xBFFFFFFF, LEAF_LOW, WHITE, 0xFF101315, false }, 120, 90);
	// a coluna escolhida e a vizinha de cada lado ficam na tela
	const int column = selected / 2, columns = (shown_count + 1) / 2;
	float want = scroll;
	want = (column + 2) * STEP - want > PAGE_W ? (column + 2) * STEP - PAGE_W : want;
	want = (column - 1) * STEP < want ? (column - 1) * STEP : want;
	const float most = columns * STEP - 8 - PAGE_W;
	want = want > most ? most : want;
	want = want < 0 ? 0 : want;
	scroll += (want - scroll) * 0.3f;
	if (scroll - want < 0.5f && want - scroll < 0.5f)
		scroll = want;
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < shown_count; i++) {
			const float cx = 120 + i / 2 * STEP - scroll, cy = BLOCK_Y + i % 2 * 200;
			if (cx < -W || cx > 1290 || (i == selected) != (pass == 1))
				continue;
			const float s = pass ? 0.05f * grow : 0, w = W * (1 + s), h = H * (1 + s), px = cx - W * s / 2, py = cy - H * s / 2;
			ui_shadow(px, py + (pass ? 14 : 4), w, h, 8, pass ? 40 : 12, pass ? 0xA0000000 : 0x58000000);
			clean_tile(shown[i], px, py, w, h, 8, true);
			if (pass && !on_lists)
				ui_ring(px, py, w, h, 8, 0, 4, WHITE);
		}
	if (n < 0) {
		nothing_here(640, 300);
		blocks_hints((const Hint[]){ { "Y", "Procurar de novo" }, { "B", "Voltar" } }, 2);
		return;
	}
	char line[96];
	snprintf(line, sizeof line, "%s, %s", played(n), where_from(n));
	ui_text(120, 556, UI_TITLE, WHITE, 1040, items[n].name);
	ui_text(120, 602, UI_BODY, WHITE, 0, line);
	blocks_hints((const Hint[]){ { "A", items[n].game ? "Jogar" : "Abrir" }, { "Y", "Detalhes" }, { "X", "Favorito" }, { "B", "Voltar" }, { "START", "Opções" } }, 5);
}

// ---- detalhes ----

static void details_blocks(int n)
{
	static float grow;
	static int lit = -1;
	grow = lit == detail_sel ? grow + (1 - grow) * 0.35f : 0;
	lit = detail_sel;
	scenery_blend(n, false);
	ui_gradient(0, 0, 1280, 720, 0xED101315, 0xB8101315);
	blocks_corner();
	ui_text_sized(120, 68, UI_HUGE, 0.82f, WHITE, 1040, items[n].name);
	const bool star = find(favs, fav_count, items[n].path) >= 0;
	const Block all[DETAIL_ITEMS] = {
		{ .kind = B_LINK, .item = -1, .w = 196, .h = 148, .top = LEAF_TOP, .low = LEAF_LOW, .icon = ICON_PLAY, .name = detail_name(n, DETAIL_PLAY) },
		{ .kind = B_LINK, .item = -1, .y = 156, .w = 196, .h = 148, .top = LEAF_TOP, .low = LEAF_LOW, .icon = star ? ICON_STAR_FULL : ICON_STAR,
			.name = detail_name(n, DETAIL_STAR) },
		{ .kind = B_LINK, .item = -1, .y = 312, .w = 196, .h = 148, .top = LEAF_TOP, .low = LEAF_LOW, .icon = ICON_PENCIL, .name = "Mudar o nome" },
		{ .kind = B_LINK, .item = -1, .x = 204, .y = 312, .w = 202, .h = 148, .top = 0xFF39424A, .low = 0xFF20262B, .icon = ICON_PHOTO, .name = "Trocar a capa" },
		{ .kind = B_LINK, .item = -1, .x = 414, .y = 312, .w = 203, .h = 148, .top = 0xFF39424A, .low = 0xFF20262B, .icon = ICON_DESKTOP, .name = "Trocar o fundo" },
		{ .kind = B_LINK, .item = -1, .x = 625, .y = 312, .w = 203, .h = 148, .top = 0xFF39424A, .low = 0xFF20262B, .icon = ICON_DOTS, .name = "Mais opções" },
	};
	// o que fazer no meio: a arte, com a posição entre os mais abertos
	ui_shadow(324, BLOCK_Y + 4, 624, 304, 8, 12, 0x58000000);
	plain_wide(n, 324, BLOCK_Y, 624, 304, 8);
	ui_round(324, BLOCK_Y + 154, 624, 150, 8, 0x00000000, 0xD0000000);
	char line[96];
	const int rank = rank_of(n);
	if (rank) {
		snprintf(line, sizeof line, "Nº %d entre os mais abertos", rank);
		ui_text(346, BLOCK_Y + 218, UI_TITLE, WHITE, 580, line);
	}
	snprintf(line, sizeof line, "%s, %s", played(n), where_from(n));
	ui_text(346, BLOCK_Y + 264, UI_BODY, WHITE, 580, line);
	int at = 0;
	for (int i = 0; i < SHOTS && at < 3 && still >= 8; i++) {
		const Cover *c = shot_get(items[n].path, i);
		if (c)
			fill_image(&c->texture, (float)c->width / c->height, false, 956, BLOCK_Y + at++ * 156, 204, 148, 8, fade(WHITE, (still - 8) / 14.0f));
	}
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < DETAIL_ITEMS; i++)
			if ((i == detail_sel) == (pass == 1))
				draw_block(&all[i], BLOCK_X, pass, grow);
	blocks_hints((const Hint[]){ { "A", "Escolher" }, { "X", "Favorito" }, { "B", "Voltar" } }, 3);
}
