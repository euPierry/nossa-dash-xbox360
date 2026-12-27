// Os estilos, os que estão liberados nesta dash e o que está em uso. Incluído por main.c.

enum { STYLE_TAHOE, STYLE_STEAM, STYLE_PS5, STYLE_XBOX, STYLE_SWITCH, STYLE_CATALOG, STYLE_BLOCKS, STYLE_PANELS, STYLE_SHELF, THEMES };

typedef struct {
	const char *name;
	uint32_t bg, text, dim, card, line, accent, panel;
} Theme;

static const Theme themes[THEMES] = {
	{ "Tahoe", 0xFF4FA9E8, 0xFF10243A, 0xFF2F4A66, 0x66FFFFFF, 0x1A102438, 0xFF0A78FF, 0xFFE4F2FC },
	{ "SteamOS", 0xFF0E141B, 0xFFFFFFFF, 0xFFB8BCBF, 0xFF23262E, 0x14FFFFFF, 0xFF1A9FFF, 0xFF171D25 },
	{ "PS5", 0xFF070A12, 0xFFFFFFFF, 0xB0FFFFFF, 0x24FFFFFF, 0x26FFFFFF, 0xFF2F7BFF, 0xFF141A28 },
	{ "Xbox Series", 0xFF101010, 0xFFFFFFFF, 0xB0FFFFFF, 0xFF2B2B2B, 0x1FFFFFFF, 0xFF107C10, 0xFF1A1A1A },
	{ "Switch 2", 0xFFECECEE, 0xFF2D2D30, 0xFF6D7075, 0xFFFFFFFF, 0x402D2D30, 0xFF00A5C8, 0xFFF7F7F8 },
	{ "Catálogo", 0xFF0E141B, 0xFFFFFFFF, 0xFFB8BCBF, 0xFF23262E, 0x14FFFFFF, 0xFF1A9FFF, 0xFF171D25 },
	{ "Xbox 360", 0xFF1C2124, 0xFFFFFFFF, 0xFFC3C9CC, 0xFF30383C, 0x1AFFFFFF, 0xFF1FA32A, 0xFF242A2E },
	{ "Painéis", 0xFF101216, 0xFFFFFFFF, 0xFFC2C5CB, 0xFF22252B, 0x1AFFFFFF, 0xFF3D8BFF, 0xFF181B20 },
	{ "Estante", 0xFF23292E, 0xFFFFFFFF, 0xFFC9CED2, 0xFF3A4248, 0x1FFFFFFF, 0xFFC3126F, 0xFF2D343A },
};

// Os estilos moram na dash.xex; instalar pela loja libera na lista, e remover tira. BUILT_IN é o que toda dash já tem e não
// sai: para uma instalação nova começar com outros, é só mudar aqui.
#define BIT(style) (1u << (style))
#define BUILT_IN BIT(STYLE_STEAM)
#define EVERY_STYLE (BIT(THEMES) - 1)
// os que a versão 0.2 tinha
#define FIRST_STYLES (BIT(STYLE_TAHOE) | BIT(STYLE_STEAM) | BIT(STYLE_PS5) | BIT(STYLE_XBOX) | BIT(STYLE_SWITCH))

// nomes dos estilos em temas/lista.txt, na ordem dos números; não mudar os que já existem
static const char *const style_keys[THEMES] = { "tahoe", "steamos", "ps5", "xbox-series", "switch-2", "catalogo", "xbox-360", "paineis", "estante" };

static int theme = STYLE_STEAM; // o estilo; com um tema da comunidade, o de base dele
static uint32_t owned = BUILT_IN;
static char skin[32];           // o tema da comunidade em uso, ou ""
static char paper[64];          // o papel de parede dele, ou ""
static Theme wearing;           // as cores de agora

static bool owns(int style) { return owned >> style & 1; }

// Troca o que a tela usa, sem guardar. skin_look: NULL para o estilo como ele é.
static void wear(int style, const Look *skin_look)
{
	theme = style;
	wearing = themes[style];
	snprintf(skin, sizeof skin, "%s", skin_look ? skin_look->id : "");
	snprintf(paper, sizeof paper, "%s", skin_look ? looks_paper(skin_look) : "");
	if (!skin_look)
		return;
	const uint32_t *c = skin_look->colours;
	// o nome fica o do estilo: o da comunidade sai da memória quando o tema é removido
	wearing = (Theme){ themes[style].name, c[0], c[1], c[2], c[3], c[4], c[5], c[6] };
}

// Depois de ler os ajustes. had_store: eles já falam do que está instalado; os de antes ficam com todos os que tinham.
static void open_styles(bool had_store, bool first_version)
{
	if (!had_store)
		owned |= first_version ? FIRST_STYLES : EVERY_STYLE;
	owned = (owned & EVERY_STYLE) | BUILT_IN;
	if (!skin[0])
		owned |= BIT(theme);
}
