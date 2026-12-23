// Tela de perfis, teclado para o nome do jogo e aviso rápido. Incluído por main.c.

// ---- aviso que some sozinho ----

static char toast_text[96];
static int toast_frames;

static void toast(const char *s)
{
	snprintf(toast_text, sizeof toast_text, "%s", s);
	toast_frames = 210;
}

static void draw_toast(void)
{
	if (toast_frames <= 0)
		return;
	toast_frames--;
	const float a = toast_frames < 20 ? toast_frames / 20.0f : 1, w = ui_width(UI_BOLD, toast_text) + 52, x = 640 - w / 2, y = 64;
	ui_shadow(x, y + 6, w, 50, 25, 24, fade(0x90000000, a));
	ui_round(x, y, w, 50, 25, fade(0xF0101418, a), fade(0xF0101418, a));
	ui_border(x, y, w, 50, 25, 1, fade(0x50FFFFFF, a));
	centered(640, y + 14, UI_BOLD, fade(WHITE, a), 0, toast_text);
}

// ---- quem está jogando ----

static int who_sel = -1; // -1: ainda não apontou para ninguém
static float who_scroll;

// Os perfis que aparecem na tela; o último lugar é o "sem perfil".
static int who_list(int out[MAX_PROFILES + 1])
{
	int n = 0;
	for (int i = 0; i < profile_count; i++)
		if (!profiles[i].hidden)
			out[n++] = i;
	out[n] = -1;
	return n + 1;
}

static void draw_face(const Profile *p, float x, float y, float size, float radius)
{
	const Cover *c = p && p->face ? picture_get(p->key, p->face, p->face_size) : NULL;
	if (c)
		ui_image(&c->texture, x, y, size, size, 0, 0, 1, 1, radius, WHITE);
	else if (p)
		plain_avatar(x, y, size, radius);
	else {
		ui_round(x, y, size, size, radius, fade(TEXT, 0.16f), fade(TEXT, 0.16f));
		ui_icon(ICON_USER, x + size * 0.27f, y + size * 0.27f, size * 0.46f, TEXT);
	}
}

static void draw_who(void)
{
	int list[MAX_PROFILES + 1];
	const int n = who_list(list);
	if (STYLE == STYLE_TAHOE) {
		wallpaper();
		menu_bar("Perfis");
	} else if (STYLE == STYLE_PS5) {
		ps5_blue();
	} else {
		ui_rect(0, 0, 1280, 720, BG);
		if (STYLE != STYLE_SWITCH)
			ui_glow(640, 0, 900, 460, fade(ACCENT, 0.35f));
	}
	if (STYLE != STYLE_TAHOE)
		right_text(1224, 40, UI_NAME, TEXT, clock_text());
	if (STYLE == STYLE_TAHOE)
		ui_glass(96, 96, 1088, 500, 36);
	centered(640, 142, UI_LIGHT, TEXT, 0, "Quem está jogando?");
	char line[96];
	if (!profiles_ready)
		snprintf(line, sizeof line, "Procurando os perfis...");
	else if (sign_step != SIGN_IDLE)
		snprintf(line, sizeof line, sign_step == SIGN_OUT ? "Saindo do perfil..." : "Entrando...");
	else
		snprintf(line, sizeof line, n > 1 ? "As conquistas e os jogos salvos ficam no perfil escolhido" : "Nenhum perfil neste Xbox");
	centered(640, 198, UI_BODY, DIM, 0, line);
	if (!profiles_ready || who_sel < 0)
		return;

	const float step = 190, size = 140, y = 290;
	// a fileira fica no meio; quando não cabe, ela corre junto com o escolhido
	const float whole = n * step, room = 1000;
	float want = whole <= room ? -(room - whole) / 2 : who_sel * step - (room - step) / 2;
	if (whole > room)
		want = want < 0 ? 0 : want > whole - room ? whole - room : want;
	who_scroll += (want - who_scroll) * 0.25f;
	ui_clip(110, 240, 1060, 330);
	for (int i = 0; i < n; i++) {
		const Profile *p = list[i] < 0 ? NULL : &profiles[list[i]];
		const bool lit = i == who_sel;
		const float s = lit ? size + 20 : size, cx = 140 + (i + 0.5f) * step - who_scroll, x = cx - s / 2, top = y + (size - s) / 2;
		const float radius = STYLE == STYLE_STEAM ? 8 : s / 2;
		if (cx < 0 || cx > 1280)
			continue;
		ui_shadow(x, top + 8, s, s, radius, 24, STYLE == STYLE_SWITCH || STYLE == STYLE_TAHOE ? 0x40042548 : 0x90000000);
		draw_face(p, x, top, s, radius);
		if (lit)
			ui_ring(x, top, s, s, radius, 4, 5, STYLE == STYLE_PS5 || STYLE == STYLE_STEAM || STYLE == STYLE_XBOX ? WHITE : ACCENT);
		const bool in = p ? p->xuid == signed_xuid : !signed_xuid;
		centered(cx, y + size + 32, lit ? UI_BOLD : UI_BODY, lit ? TEXT : DIM, step - 14, p ? p->name : "Sem perfil");
		if (in) {
			const uint32_t good = STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH ? 0xFF137A3D : 0xFF7FD87F;
			const float w = ui_width(UI_SMALL, "Em uso");
			ui_icon(ICON_CHECK_FULL, cx - w / 2 - 13, y + size + 60, 18, good);
			ui_text(cx - w / 2 + 10, y + size + 60, UI_SMALL, good, 0, "Em uso");
		}
	}
	ui_noclip();
	if (STYLE == STYLE_STEAM)
		hints((const Hint[]){ { "A", "ENTRAR" }, { "B", "CONTINUAR ASSIM" } }, 2, NULL);
	else
		hints((const Hint[]){ { "A", "Entrar" }, { "B", "Continuar assim" } }, 2, NULL);
}

// ---- teclado ----

static const char *keys_title = "Nome do jogo";

static void draw_keys(void)
{
	const float kw = 72, kh = 50, gap = 8, w = 11 * kw + 10 * gap + 64, h = 512, x = (1280 - w) / 2, y = 96;
	const float open = 1 - menu_slide;
	const float r = STYLE == STYLE_STEAM ? 8 : STYLE == STYLE_XBOX ? 10 : 28;
	ui_rect(0, 0, 1280, 720, fade(STYLE == STYLE_TAHOE ? 0x70042548 : 0xB0000000, open));
	if (STYLE == STYLE_TAHOE) {
		ui_glass(x, y, w, h, 30);
		ui_round(x, y, w, h, 30, 0x90FFFFFF, 0x90FFFFFF);
	} else {
		ui_shadow(x, y + 10, w, h, r, 60, 0xD0000000);
		ui_round(x, y, w, h, r, PANEL, PANEL);
	}
	ui_text(x + 32, y + 24, UI_HEAD, TEXT, 0, keys_title);
	const float field = y + 68, fw = w - 64;
	ui_round(x + 32, field, fw, 56, 12, fade(TEXT, 0.10f), fade(TEXT, 0.10f));
	ui_border(x + 32, field, fw, 56, 12, 2, ACCENT);
	// nome comprido: mostra o fim, onde está o cursor
	const char *from = typed;
	while (*from && ui_width(UI_NAME, from) > fw - 44)
		from += (uint8_t)*from >= 0xC0 ? 2 : 1;
	const float end = ui_text(x + 50, field + 15, UI_NAME, TEXT, 0, from);
	static int blink;
	if (blink++ % 60 < 36)
		ui_rect(x + 52 + end, field + 13, 2, 30, ACCENT);
	for (int row = 0; row < KEY_ROWS; row++)
		for (int c = 0; c < KEY_COLUMNS; c++) {
			const bool lit = row == key_y && c == key_x;
			const float kx = x + 32 + c * (kw + gap), ky = field + 76 + row * (kh + gap);
			const uint32_t back = !lit ? fade(TEXT, 0.09f) : STYLE == STYLE_STEAM || STYLE == STYLE_PS5 ? WHITE : ACCENT;
			ui_round(kx, ky, kw, kh, STYLE == STYLE_STEAM ? 5 : 11, back, back);
			centered(kx + kw / 2, ky + 12, UI_NAME, !lit ? TEXT : back == WHITE ? 0xFF10131A : WHITE, 0, key_text(row, c));
		}
	static const Hint help[] = { { "X", "Apagar" }, { "Y", "Espaço" }, { "LB", "Maiúscula" }, { "START", "Pronto" }, { "B", "Cancelar" } };
	float hx = x + 32;
	const float hy = y + h - 40;
	for (int i = 0; i < 5; i++) {
		const float b = ui_width(UI_SMALLB, help[i].button) + 18;
		ui_round(hx, hy, b, 26, 13, TEXT, TEXT);
		centered(hx + b / 2, hy + 4, UI_SMALLB, STYLE == STYLE_TAHOE || STYLE == STYLE_SWITCH ? WHITE : 0xFF000000, 0, help[i].button);
		hx += b + 9;
		hx += ui_text(hx, hy + 4, UI_SMALL, TEXT, 0, help[i].text) + 26;
	}
}
