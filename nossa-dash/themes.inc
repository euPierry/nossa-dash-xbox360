// Os temas da Loja: os estilos da Nossa Dash e os temas da comunidade. Instalar, usar, remover e experimentar; quem
// desenha a tela é shop.inc. Incluído por main.c.

typedef struct {
	int style;        // o estilo, ou o de base de um tema da comunidade
	const Look *look; // NULL para os estilos da dash
	bool have;        // instalado
	bool newer;       // instalado, mas a loja tem outra versão
} ThemeItem;

static const struct {
	int style;
	const char *about;
} theme_styles[] = {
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
enum { THEME_STYLES = sizeof theme_styles / sizeof theme_styles[0], THEME_ITEMS = THEME_STYLES + 2 * LOOKS_MAX };
_Static_assert((int)THEME_STYLES == (int)THEMES, "todo estilo precisa aparecer na loja");

static bool theme_then_use; // usar assim que terminar de instalar
static char theme_wanted[32]; // o tema da comunidade que está sendo instalado

// Experimentando: a tela inicial com o tema, sem guardar nada. before_*: o que estava em uso.
static bool trying;
static ThemeItem trial;
static Look trial_look; // cópia: a lista pode mudar enquanto a pessoa olha
static int before_style;
static char before_skin[32];

// ---- o que há ----

static bool same_look(const Look *a, const Look *b)
{
	return a->base == b->base && !strcmp(a->paper.hash, b->paper.hash) && !memcmp(a->colours, b->colours, sizeof a->colours);
}

static int theme_list(ThemeItem *out)
{
	int n = 0;
	for (int i = 0; i < THEME_STYLES; i++)
		out[n++] = (ThemeItem){ .style = theme_styles[i].style, .have = owns(theme_styles[i].style) };
	const Look *there, *mine;
	const int listed_now = looks_listed(&there), have = looks_installed(&mine);
	for (int i = 0; i < listed_now; i++) {
		const Look *own = looks_find(there[i].id);
		out[n++] = (ThemeItem){ .style = there[i].base, .look = &there[i], .have = own, .newer = own && !same_look(own, &there[i]) };
	}
	// os instalados que saíram da lista continuam aqui, para poder remover
	for (int i = 0; i < have; i++) {
		bool twice = false;
		for (int k = 0; k < listed_now; k++)
			twice |= !strcmp(there[k].id, mine[i].id);
		if (!twice)
			out[n++] = (ThemeItem){ .style = mine[i].base, .look = &mine[i], .have = true };
	}
	return n;
}

static const char *theme_name(const ThemeItem *s) { return s->look ? s->look->name : themes[s->style].name; }

static bool theme_in_use(const ThemeItem *s)
{
	return s->look ? !strcmp(s->look->id, skin) : !skin[0] && s->style == theme;
}

static bool theme_loading(const ThemeItem *s) { return s->look && !strcmp(s->look->id, looks_installing()); }
static bool theme_fixed(const ThemeItem *s) { return !s->look && BUILT_IN >> s->style & 1; }

static const char *theme_about(const ThemeItem *s)
{
	if (s->look)
		return s->look->about;
	for (int i = 0; i < THEME_STYLES; i++)
		if (theme_styles[i].style == s->style)
			return theme_styles[i].about;
	return "";
}

// A arte do tema: a prévia dele, senão o papel de parede, senão a do estilo de base. tall: para uma capa em pé.
static const Cover *theme_art(const ThemeItem *s, bool tall)
{
	const Cover *c = NULL;
	if (s->look && looks_preview(s->look)[0])
		c = banner_get(looks_preview(s->look));
	if (!c && s->look && s->have && looks_paper(s->look)[0])
		c = banner_get(looks_paper(s->look));
	return c ? c : look_get(s->style, tall);
}

static const char *theme_verb(const ThemeItem *s)
{
	return theme_loading(s) ? "Baixando" : s->newer ? "Atualizar" : theme_in_use(s) ? "Em uso" : s->have ? "Usar" : s->look ? "Baixar" : "Instalar";
}

static UiIcon theme_icon(const ThemeItem *s)
{
	return theme_loading(s) || !s->have ? ICON_DOWNLOAD : s->newer ? ICON_REFRESH : ICON_CHECK;
}

static unsigned theme_kb(const Look *l)
{
	return (unsigned)((l->paper.size + l->preview.size + 1023) / 1024);
}

static void theme_status(const ThemeItem *s, char *out, size_t size)
{
	if (theme_in_use(s))
		snprintf(out, size, "É o que você está vendo agora");
	else if (s->newer)
		snprintf(out, size, "Tem uma versão nova");
	else if (s->have)
		snprintf(out, size, "Pronto para usar");
	else if (!s->look)
		snprintf(out, size, "Já vem na dash, instala na hora");
	else if (theme_kb(s->look))
		snprintf(out, size, "%u KB, feito por %s", theme_kb(s->look), s->look->author);
	else
		snprintf(out, size, "Feito por %s", s->look->author);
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

static void theme_use(const ThemeItem *s)
{
	// da comunidade, vale a cópia instalada: é dela o papel de parede que está no HD
	const Look *own = s->look ? looks_find(s->look->id) : NULL;
	if (s->look && !own)
		return;
	set_look(own ? own->base : s->style, own);
	save_data();
	char line[64];
	snprintf(line, sizeof line, "Agora o tema é %s", theme_name(s));
	toast(line);
}

static void theme_get(const ThemeItem *s, bool then_use)
{
	if (s->look) {
		if (looks_installing()[0]) {
			toast("Espere o outro tema terminar");
			return;
		}
		theme_then_use = then_use;
		snprintf(theme_wanted, sizeof theme_wanted, "%s", s->look->id);
		looks_install(s->look);
		return;
	}
	owned |= BIT(s->style);
	if (then_use) {
		theme_use(s);
		return;
	}
	save_data();
	char line[64];
	snprintf(line, sizeof line, "%s instalado", theme_name(s));
	toast(line);
}

static void theme_drop(const ThemeItem *s)
{
	char line[64];
	snprintf(line, sizeof line, "%s removido", theme_name(s));
	const bool used = theme_in_use(s);
	if (s->look)
		looks_remove(s->look->id);
	else
		owned &= ~BIT(s->style);
	if (used)
		set_theme(STYLE_STEAM);
	save_data();
	toast(line);
}

static void start_trial(const ThemeItem *s)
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
	view = under = SHOP;
}

static void input_trial(uint16_t pressed, int dx, int dy)
{
	if (pressed & INPUT_GAMEPAD_B) {
		end_trial();
	} else if (pressed & INPUT_GAMEPAD_A) {
		end_trial();
		theme_get(&trial, true);
	} else if (dx || dy) {
		// só passeia pela tela inicial: nada abre nem é guardado
		input_home(0, dx, dy);
	}
}

// Uma vez por quadro: uma instalação que terminou.
static void themes_frame(void)
{
	const int result = looks_frame();
	if (result == LOOK_FAILED)
		toast(looks_error());
	if (result != LOOK_INSTALLED)
		return;
	const Look *l = looks_find(theme_wanted);
	if (!l)
		return;
	const ThemeItem got = { .style = l->base, .look = l, .have = true };
	if (theme_then_use && !trying) {
		theme_use(&got);
		return;
	}
	if (!strcmp(skin, l->id) && !trying)
		set_look(l->base, l); // a versão nova do tema em uso
	char line[64];
	snprintf(line, sizeof line, "%s instalado", l->name);
	toast(line);
}
