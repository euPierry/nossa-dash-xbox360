// Forza Horizon mais nítido e com o limite de 30 quadros por segundo desligado.
// Intercepta a chamada do jogo a VdSwap e passa o quadro pronto pelo filtro (nitidez RCAS do FSR 1, da AMD, bordas e cor)
// na própria placa de vídeo. BACK + LB liga e desliga o filtro.
// Só age quando reconhece o código do Forza Horizon; em qualquer outro programa fica parado. Nada é gravado na flash nem
// no launch.ini: reiniciar o console desfaz tudo.
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/kernel.h"
#include "xsdk/plugin.h"

#define LOG "\\Device\\Harddisk0\\Partition1\\NossaDash\\fsr-forza.log"

volatile uint32_t frame_count;
uint32_t real_swap;
void frame_hook(void);

// Guarda o retorno e os argumentos, chama o VdSwap verdadeiro sem criar pilha (os argumentos
// que vão na pilha ficam no lugar) e desenha depois que ele voltou. Só uma thread apresenta quadros.
struct { uint32_t lr, ring, fetch, front, r31; } swap_save;
// Posição do pixel numa superfície "tiled" de 32 bits (Tiled2D do Xenia); cols = blocos de 32 por linha
static uint32_t tiled(uint32_t x, uint32_t y, uint32_t cols)
{
	const uint32_t outer = ((y >> 5) * cols + (x >> 5)) << 6;
	const uint32_t inner = (((y >> 1) & 7) << 3) | (x & 7);
	const uint32_t oib = (outer | inner) << 2, bank = (y >> 4) & 1;
	const uint32_t pipe = ((x >> 3) & 3) ^ (((y >> 3) & 1) << 1);
	return ((y & 1) << 4) | (pipe << 6) | (bank << 11) | (oib & 15) | (((oib >> 4) & 1) << 5)
		| (((oib >> 5) & 7) << 8) | ((oib >> 8) << 12);
}

void draw_overlay(void);

__asm__(".globl frame_hook\n"
	"frame_hook:\n"
	" lis 11,swap_save@ha\n"
	" addi 11,11,swap_save@l\n"
	" mflr 12\n"
	" stw 12,0(11)\n"
	" stw 3,4(11)\n"
	" stw 4,8(11)\n"
	" stw 8,12(11)\n"
	" stw 31,16(11)\n"
	" lis 11,frame_count@ha\n"
	" lwz 12,frame_count@l(11)\n"
	" addi 12,12,1\n"
	" stw 12,frame_count@l(11)\n"
	" lis 12,frame_back@ha\n"
	" addi 12,12,frame_back@l\n"
	" mtlr 12\n"
	" lis 11,real_swap@ha\n"
	" lwz 11,real_swap@l(11)\n"
	" mtctr 11\n"
	" bctr\n"
	"frame_back:\n"
	" stwu 1,-128(1)\n"
	" std 3,96(1)\n"
	" bl draw_overlay\n"
	" ld 3,96(1)\n"
	" addi 1,1,128\n"
	" lis 11,swap_save@ha\n"
	" lwz 12,swap_save@l(11)\n"
	" mtlr 12\n"
	" blr\n");

// ======== Quadrado de teste ========
// A própria placa pinta um quadrado verde de 64x64 no quadro pronto: dois "resolves" (o primeiro limpa
// um pedaço da memória de desenho com a cor, o segundo copia a cor para o quadro). Pacotes como os do
// kit (gpu_resolve.c, vindos do libxenon). Depois marca no Direct3D do jogo "reenviar tudo".
#define BUFFERS 4
#define STREAM_DWORDS 2048
#define SIDE 64u
#define CORNER 64u
#include <stddef.h>
#include "filtro.h"
#include "posicao.h"

static uint32_t *streams; // BUFFERS listas de comandos e, depois delas, os três cantos do retângulo
volatile uint32_t square_on, drawn, bad_frame, bad_ring, unknown_game, seen_device, word_a, word_b;
static struct { uint32_t fb, key, dwords; } cache[BUFFERS];
// teste automático: o PC grava 1 a 4 em test_mode (SITE POKE) e o plugin faz o resto
//   1 = só contar quadros; 2 = só a marca "reenviar tudo"; 3 = só o desenho; 4 = desenho e marca
volatile uint32_t auto_on = 1, user_off, test_mode, active, calls, verde, primeiro_px, ultimo_px;
static volatile uint32_t *out; // volatile: memória write-combined não aceita std desalinhado

static uint32_t physical(uint32_t va)
{
	if (va >= 0xA0000000u && va < 0xE0000000u)
		return va & 0x1FFFFFFFu;
	return va >= 0xE0000000u ? (va & 0x1FFFFFFFu) + 0x1000u : 0;
}

static void put(uint32_t v) { *out++ = v; }
static void t3(uint32_t opcode, uint32_t n) { put(0xC0000000u | (n - 1) << 16 | opcode << 8); }
static void regs(uint32_t index, const uint32_t *v, uint32_t n)
{
	put((n - 1) << 16 | index);
	while (n--)
		put(*v++);
}
static void reg(uint32_t index, uint32_t v) { regs(index, &v, 1); }

static void coherency(uint32_t actions, uint32_t base, uint32_t bytes)
{
	const uint32_t first = base & ~0xFFFu;
	const uint32_t range[2] = { ((base + bytes + 0xFFFu) & ~0xFFFu) - first, first };
	reg(0x0A31, actions);
	regs(0x0A2F, range, 2);
	t3(0x3C, 5); // WAIT_REG_MEM
	put(3); put(0x0A31); put(0); put(0x80000000u); put(8);
}

// Registradores que o Direct3D do jogo talvez não reenvie: lidos antes e devolvidos no fim.
static const uint32_t keep_regs[] = { 0x0D00, 0x2307, 0x2308, 0x2302, 0x200E, 0x200F };
#define KEPT (sizeof keep_regs / sizeof keep_regs[0])
volatile uint32_t kept[KEPT];
static volatile uint32_t *const gpu_mmio = (volatile uint32_t *)0x7FC80000;

static void shader_load(uint32_t type, const uint32_t *code, uint32_t n)
{
	t3(0x2B, 2 + n); // IM_LOAD_IMMEDIATE
	put(type);
	put(n);
	for (uint32_t i = 0; i < n; i++)
		put(code[i]);
}

// Passo 1: desenha a tela inteira na memória de desenho, lendo o quadro pronto pelo filtro de nitidez.
// descritor da textura: formato (0 = o do jogo) e dimensão (0xFF = a do jogo; 1 = 2D)
volatile uint32_t fetch_fmt = 7, fetch_dim = 1, seen_d4, seen_d5;
volatile uint32_t skip_mask; // bit n = pula o grupo n de ajustes (busca do travamento)

static void sharpen_pass(uint32_t source_bytes, uint32_t fb_physical, const volatile uint32_t *d)
{
	reg(0x05C8, 1 << 17);
	if (!(skip_mask & (1u << 0))) {
	coherency(3u << 24, fb_physical, source_bytes); // a placa relê o quadro, sem cache velho
	}	if (!(skip_mask & (1u << 1))) {
	if (active != 12 && active != 13 && active != 14) // modo 12: não mexe na divisão de registradores do jogo (16 de vértice, 112 de pixel)
		reg(0x0D00, 0x40u << 12 | 0x40u << 4);          // 64 registradores para cada estágio
	}	const uint32_t consts[2] = { 0 | 255u << 12, 256 | 255u << 12 };
	if (!(skip_mask & (1u << 2))) {
	regs(0x2307, consts, 2);
	}	const uint32_t window[3] = { 0, 0, 1280 | 720u << 16 }, screen[2] = { 0, 8192 | 8192u << 16 };
	if (!(skip_mask & (1u << 3))) {
	regs(0x2080, window, 3);
	regs(0x200E, screen, 2);
	}	// alvo 1280x720 em 10 bits por cor, sem profundidade
	const uint32_t surface[3] = { 1280 | 1280u << 18, 2u << 16, 720 };
	if (!(skip_mask & (1u << 4))) {
	regs(0x2000, surface, 3);
	}	if (!(skip_mask & (1u << 5))) {
	reg(0x2301, 0);
	reg(0x2312, 0xFFFF);
	}	const uint32_t control[9] = { 0, 0x00010001, 0x87000007u, 0, 1 << 16, 0x00010000, 0x43F, 0, 4 };
	if (!(skip_mask & (1u << 6))) {
	regs(0x2200, control, 9);
	}	if (!(skip_mask & (1u << 7))) {
	reg(0x2302, 4);
	}	const uint32_t indices[3] = { 0x00FFFFFF, 0, 0 };
	if (!(skip_mask & (1u << 8))) {
	regs(0x2100, indices, 3);
	reg(0x2104, 0xF);
	}	// escala 640, -360 e deslocamento 640, 360
	const uint32_t viewport[6] = { 0x44200000, 0x44200000, 0xC3B40000, 0x43B40000, 0x3F800000, 0 };
	if (!(skip_mask & (1u << 9))) {
	regs(0x210F, viewport, 6);
	}	if (!(skip_mask & (1u << 10))) {
	reg(0x200D, 0);
	reg(0x2007, 0);
	}	if (!(skip_mask & (1u << 11))) {
	t3(0x3B, 1); put(3 << 8);
	}	if (!(skip_mask & (1u << 12))) {
	shader_load(1, ps_code, sizeof ps_code / 4);
	shader_load(0, vs_code, sizeof vs_code / 4);
	}	const uint32_t program[3] = { VS_PROGRAM | PS_PROGRAM, ((VS_CONTEXT | PS_CONTEXT) & ~(3u << 2)) | 1u << 2,
		0xFFFFFFFFu };
	if (!(skip_mask & (1u << 13))) {
	regs(0x2180, program, 3);
	}	static const uint32_t zero[4] = { 0, 0, 0, 0 }, frag[4] = { 0x3F000000, 0x3F000000, 0, 0 };
	if (!(skip_mask & (1u << 14))) {
	// A placa trava com uma constante sozinha: vão em grupos de 4, a partir de um múltiplo de 4 (docs/HARDWARE.md).
	static uint32_t cvs[256 * 4], cps[256 * 4];
	static uint8_t gvs[64], gps[64];
	for (uint32_t i = 0; i < 256 * 4; i++)
		cvs[i] = cps[i] = 0;
	for (uint32_t i = 0; i < 64; i++)
		gvs[i] = gps[i] = 0;
	gvs[0] = 1;
	for (uint32_t i = 0; i < sizeof vs_lit / sizeof vs_lit[0]; i++) {
		for (int k = 0; k < 4; k++)
			cvs[vs_lit[i].reg * 4 + k] = vs_lit[i].v[k];
		gvs[vs_lit[i].reg / 4] = 1;
	}
	for (uint32_t i = 0; i < sizeof ps_lit / sizeof ps_lit[0]; i++) {
		for (int k = 0; k < 4; k++)
			cps[ps_lit[i].reg * 4 + k] = ps_lit[i].v[k];
		gps[ps_lit[i].reg / 4] = 1;
	}
	for (int k = 0; k < 4; k++)
		cps[255 * 4 + k] = frag[k];
	gps[255 / 4] = 1;
	for (uint32_t g = 0; g < 64; g++) {
		if (gvs[g])
			regs(0x4000 + g * 16, &cvs[g * 16], 16);
		if (gps[g])
			regs(0x4400 + g * 16, &cps[g * 16], 16);
	}
	}	// textura 0 = o quadro do jogo: sem gama, sem troca de cores, ponto a ponto, bordas presas
	const uint32_t fetch[6] = { (d[0] & ~(0xFFu << 2 | 0x1FFu << 10)) | 2u << 10 | 2u << 13 | 2u << 16,
		(fetch_fmt ? (d[1] & 0xFC0u) | fetch_fmt : d[1] & 0xFFFu) | fb_physical, d[2],
		0x688u << 1, 0, fetch_dim == 0xFF ? d[5] & (3u << 9) : fetch_dim << 9 };
	seen_d4 = d[4];
	seen_d5 = d[5];
	if (!(skip_mask & (1u << 15))) {
	regs(0x4800, fetch, 6);
	}	const uint32_t flush[3] = { 0, 0, 0 };
	if (!(skip_mask & (1u << 16))) {
	regs(0x5000, flush, 3);
	}	if (active != 8 && active != 10) { // modos 8 e 10: só prepara o estado, sem desenhar
		t3(0x36, 1); put(8 | 2 << 6 | 3 << 16);
	}
	reg(0x05C8, 1 << 17);
}

// Modo 14: pinta a posição de cada pixel (vermelho = coluna, verde = linha), sem ler textura
static void position_pass(uint32_t source_bytes, uint32_t fb_physical, const volatile uint32_t *d)
{
	reg(0x05C8, 1 << 17);
	if (!(skip_mask & (1u << 0))) {
	coherency(3u << 24, fb_physical, source_bytes); // a placa relê o quadro, sem cache velho
	}	if (!(skip_mask & (1u << 1))) {
	if (active != 12 && active != 13 && active != 14) // modo 12: não mexe na divisão de registradores do jogo (16 de vértice, 112 de pixel)
		reg(0x0D00, 0x40u << 12 | 0x40u << 4);          // 64 registradores para cada estágio
	}	const uint32_t consts[2] = { 0 | 255u << 12, 256 | 255u << 12 };
	if (!(skip_mask & (1u << 2))) {
	regs(0x2307, consts, 2);
	}	const uint32_t window[3] = { 0, 0, 1280 | 720u << 16 }, screen[2] = { 0, 8192 | 8192u << 16 };
	if (!(skip_mask & (1u << 3))) {
	regs(0x2080, window, 3);
	regs(0x200E, screen, 2);
	}	// alvo 1280x720 em 10 bits por cor, sem profundidade
	const uint32_t surface[3] = { 1280 | 1280u << 18, 2u << 16, 720 };
	if (!(skip_mask & (1u << 4))) {
	regs(0x2000, surface, 3);
	}	if (!(skip_mask & (1u << 5))) {
	reg(0x2301, 0);
	reg(0x2312, 0xFFFF);
	}	const uint32_t control[9] = { 0, 0x00010001, 0x87000007u, 0, 1 << 16, 0x00010000, 0x43F, 0, 4 };
	if (!(skip_mask & (1u << 6))) {
	regs(0x2200, control, 9);
	}	if (!(skip_mask & (1u << 7))) {
	reg(0x2302, 4);
	}	const uint32_t indices[3] = { 0x00FFFFFF, 0, 0 };
	if (!(skip_mask & (1u << 8))) {
	regs(0x2100, indices, 3);
	reg(0x2104, 0xF);
	}	// escala 640, -360 e deslocamento 640, 360
	const uint32_t viewport[6] = { 0x44200000, 0x44200000, 0xC3B40000, 0x43B40000, 0x3F800000, 0 };
	if (!(skip_mask & (1u << 9))) {
	regs(0x210F, viewport, 6);
	}	if (!(skip_mask & (1u << 10))) {
	reg(0x200D, 0);
	reg(0x2007, 0);
	}	if (!(skip_mask & (1u << 11))) {
	t3(0x3B, 1); put(3 << 8);
	}	if (!(skip_mask & (1u << 12))) {
	shader_load(1, p_ps_code, sizeof p_ps_code / 4);
	shader_load(0, p_vs_code, sizeof p_vs_code / 4);
	}	const uint32_t program[3] = { PVS_PROGRAM | PPS_PROGRAM, ((PVS_CONTEXT | PPS_CONTEXT) & ~(3u << 2)) | 1u << 2,
		0xFFFFFFFFu };
	if (!(skip_mask & (1u << 13))) {
	regs(0x2180, program, 3);
	}	static const uint32_t zero[4] = { 0, 0, 0, 0 }, frag[4] = { 0x3F000000, 0x3F000000, 0, 0 };
	if (!(skip_mask & (1u << 14))) {
	// A placa trava com uma constante sozinha: vão em grupos de 4, a partir de um múltiplo de 4 (docs/HARDWARE.md).
	static uint32_t cvs[256 * 4], cps[256 * 4];
	static uint8_t gvs[64], gps[64];
	for (uint32_t i = 0; i < 256 * 4; i++)
		cvs[i] = cps[i] = 0;
	for (uint32_t i = 0; i < 64; i++)
		gvs[i] = gps[i] = 0;
	gvs[0] = 1;
	for (uint32_t i = 0; i < sizeof p_vs_lit / sizeof p_vs_lit[0]; i++) {
		for (int k = 0; k < 4; k++)
			cvs[p_vs_lit[i].reg * 4 + k] = p_vs_lit[i].v[k];
		gvs[p_vs_lit[i].reg / 4] = 1;
	}
	for (uint32_t i = 0; i < sizeof p_ps_lit / sizeof p_ps_lit[0]; i++) {
		for (int k = 0; k < 4; k++)
			cps[p_ps_lit[i].reg * 4 + k] = p_ps_lit[i].v[k];
		gps[p_ps_lit[i].reg / 4] = 1;
	}
	for (int k = 0; k < 4; k++)
		cps[255 * 4 + k] = frag[k];
	gps[255 / 4] = 1;
	for (uint32_t g = 0; g < 64; g++) {
		if (gvs[g])
			regs(0x4000 + g * 16, &cvs[g * 16], 16);
		if (gps[g])
			regs(0x4400 + g * 16, &cps[g * 16], 16);
	}
	}	// textura 0 = o quadro do jogo: sem gama, sem troca de cores, ponto a ponto, bordas presas
	const uint32_t fetch[6] = { (d[0] & ~(0xFFu << 2 | 0x1FFu << 10)) | 2u << 10 | 2u << 13 | 2u << 16,
		(fetch_fmt ? (d[1] & 0xFC0u) | fetch_fmt : d[1] & 0xFFFu) | fb_physical, d[2],
		0x688u << 1, 0, fetch_dim == 0xFF ? d[5] & (3u << 9) : fetch_dim << 9 };
	seen_d4 = d[4];
	seen_d5 = d[5];
	if (!(skip_mask & (1u << 15))) {
	regs(0x4800, fetch, 6);
	}	const uint32_t flush[3] = { 0, 0, 0 };
	if (!(skip_mask & (1u << 16))) {
	regs(0x5000, flush, 3);
	}	if (active != 8 && active != 10) { // modos 8 e 10: só prepara o estado, sem desenhar
		t3(0x36, 1); put(8 | 2 << 6 | 3 << 16);
	}
	reg(0x05C8, 1 << 17);
}

// Passo 2: copia a memória de desenho de volta para o quadro (um "resolve", como o do kit).
static void resolve_pass(uint32_t dest, uint32_t dest_info, uint32_t dest_bytes)
{
	static const uint32_t shader[15] = { 0x10011002, 0x00001200, 0xC4000000, 0x00000000, 0x1003C200, 0x22000000,
		0x00080000, 0x00253B48, 0x00000002, 0xC80F803E, 0x00000000, 0xC2000000 };
	const uint32_t vertices = MmGetPhysicalAddress(streams + BUFFERS * STREAM_DWORDS);
	const uint32_t copy[4] = { 1u << 20, dest, 1280 | 720u << 16, dest_info };
	const uint32_t program[2] = { 2 | 1 << 16, 0 };
	const uint32_t clip[3] = { 1 << 16, 1 << 16, 0x300 };
	const uint32_t fetch[6] = { vertices | 3, 1u << 28 | 6 << 2 | 2, 0, 0, 0, 0 };
	const uint32_t flush[3] = { 0, 0, 0 };

	coherency(1u << 24, vertices, 12000 + 0x1000);
	regs(0x2318, copy, 4);
	reg(0x2208, 6); // modo cópia
	reg(0x2208, 6);
	reg(0x2200, 0x8777);
	reg(0x05C8, 1 << 17);
	t3(0x3B, 1); put(1 << 8);
	shader_load(0, shader, 15);
	regs(0x2180, program, 2);
	regs(0x2204, clip, 3);
	reg(0x200D, 0);
	regs(0x4800, fetch, 6);
	regs(0x5000, flush, 3);
	t3(0x36, 1); put(8 | 2 << 6 | 3 << 16); // lista de retângulos, 3 vértices
	t3(0x46, 1); put(6);                    // descarrega o cache
	reg(0x2007, 0);
	coherency(0x03000100u, dest, dest_bytes);
	reg(0x2318, 0);
	reg(0x231B, 0);
	reg(0x2208, 4);
	reg(0x05C8, 1 << 17);
}

// foto de um quadro: o jogo espera enquanto a thread do plugin grava o arquivo
volatile uint32_t dump_fb, dump_done, dump_info[4];

#define HUD_X 40
#define HUD_Y 30
#define HUD_W 92
#define HUD_H 44
#define HUD_DWORDS (HUD_W * HUD_H * 3)
static uint32_t *hud; // BUFFERS x 2 listas
volatile uint32_t shown_fps;
static struct { uint32_t fb, value, parity; } hud_cache[BUFFERS];

static uint32_t tiled32(uint32_t x, uint32_t y, uint32_t cols)
{
	const uint32_t outer = ((y >> 5) * cols + (x >> 5)) << 6;
	const uint32_t inner = (((y >> 1) & 7) << 3) | (x & 7);
	const uint32_t oib = (outer | inner) << 2, bank = (y >> 4) & 1;
	const uint32_t pipe = ((x >> 3) & 3) ^ (((y >> 3) & 1) << 1);
	return ((y & 1) << 4) | (pipe << 6) | (bank << 11) | (oib & 15) | (((oib >> 4) & 1) << 5)
		| (((oib >> 5) & 7) << 8) | ((oib >> 8) << 12);
}

// letras 3x5: 0-9, F, S, R, O, N, P, espaço
static const uint16_t font[17] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
	0x79A4, 0x79CF, 0x6BAD, 0x7B6F, 0x6B6D, 0x6BA4, 0 };
enum { L_F = 10, L_S, L_R, L_O, L_N, L_P, L_SP };

// ponto aceso? linha 1 "FSR ON", linha 2 "NN FPS"; letras ampliadas 3 vezes, 12 px por letra
static bool hud_lit(uint32_t fps, uint32_t x, uint32_t y)
{
	if (x < 4 || x >= 4 + 7 * 12)
		return false;
	uint32_t line, row;
	if (y >= 4 && y < 19) {
		line = 0;
		row = (y - 4) / 3;
	} else if (y >= 25 && y < 40) {
		line = 1;
		row = (y - 25) / 3;
	} else
		return false;
	const uint32_t place = (x - 4) / 12, column = (x - 4) % 12 / 3;
	if (column > 2)
		return false;
	static const uint8_t top[7] = { L_F, L_S, L_R, L_SP, L_O, L_N, L_SP };
	uint8_t bottom[7] = { L_SP, L_SP, L_SP, L_SP, L_F, L_P, L_S };
	const uint32_t v = fps > 999 ? 999 : fps;
	if (v >= 100) {
		bottom[0] = (uint8_t)(v / 100);
		bottom[1] = (uint8_t)(v / 10 % 10);
		bottom[2] = (uint8_t)(v % 10);
	} else {
		bottom[0] = v >= 10 ? (uint8_t)(v / 10) : L_SP;
		bottom[1] = (uint8_t)(v % 10);
		for (int i = 6; i >= 4; i--)
			bottom[i - 1] = bottom[i];
		bottom[6] = L_SP;
	}
	const uint8_t c = line ? bottom[place] : top[place];
	return (font[c] >> (14 - (row * 3 + column))) & 1;
}

// devolve a lista do mostrador para este quadro (e quantas palavras)
static uint32_t hud_list(uint32_t fb, uint32_t endian, uint32_t *dwords)
{
	uint32_t i = 0;
	while (i < BUFFERS && hud_cache[i].fb != fb)
		i++;
	const uint32_t value = shown_fps;
	if (i == BUFFERS) {
		static uint32_t next;
		i = next++ % BUFFERS;
		hud_cache[i].fb = fb;
		hud_cache[i].value = ~value;
	}
	if (hud_cache[i].value != value) {
		hud_cache[i].parity ^= 1; // a outra metade: a anterior pode estar na fila da placa
		hud_cache[i].value = value;
		volatile uint32_t *q = hud + (i * 2 + hud_cache[i].parity) * HUD_DWORDS;
		const uint32_t base = physical(fb);
		for (uint32_t y = 0; y < HUD_H; y++)
			for (uint32_t x = 0; x < HUD_W; x++) {
				*q++ = 0xC0013D00u; // MEM_WRITE de uma palavra
				*q++ = (base + tiled32(HUD_X + x, HUD_Y + y, 40)) | endian;
				// 2_10_10_10: verde aceso, fundo preto
				*q++ = hud_lit(value, x, y) ? (y < 20 ? 0xC00FFC00u : 0xFFFFFFFFu) : 0xC0000000u;
			}
	}
	*dwords = HUD_DWORDS;
	return MmGetPhysicalAddress(hud + (i * 2 + hud_cache[i].parity) * HUD_DWORDS);
}

void draw_overlay(void)
{
	const uint32_t ring = swap_save.ring, fetch = swap_save.fetch, front = swap_save.front;
	const uint32_t back = swap_save.lr, device = swap_save.r31;
	if (!streams || !MmIsAddressValid((const void *)(uintptr_t)back))
		return;
	// Só o Direct3D lido no Forza: depois de VdSwap ele faz "addi r11,r29,256" e "stw r11,48(r31)".
	const volatile uint32_t *code = (const volatile uint32_t *)(uintptr_t)back;
	word_a = code[0];
	word_b = code[1];
	if (word_a != 0x397D0100u || word_b != 0x917F0030u || (device & 7)
		|| !MmIsAddressValid((const void *)(uintptr_t)device)
		|| !MmIsAddressValid((const void *)(uintptr_t)(device + 12248))) {
		unknown_game++;
		return;
	}
	seen_device = device;
	calls++;
	const uint32_t mode = active;
	if (mode < 5)
		return;
	if (!MmIsAddressValid((const void *)(uintptr_t)fetch) || !MmIsAddressValid((const void *)(uintptr_t)front)
		|| (ring & 3) || ring < 0xA0000000u)
		return;
	const volatile uint32_t *d = (const volatile uint32_t *)(uintptr_t)fetch;
	const uint32_t fb = *(const volatile uint32_t *)(uintptr_t)front;
	const uint32_t d0 = d[0], d1 = d[1], d2 = d[2];
	const uint32_t pitch = ((d0 >> 22) & 0x1FF) * 32, format = d1 & 0x3F;
	const uint32_t width = (d2 & 0x1FFF) + 1, height = ((d2 >> 13) & 0x1FFF) + 1;
	dump_info[0] = d0;
	dump_info[1] = d1;
	dump_info[2] = d2;
	dump_info[3] = d[3];
	// o filtro foi compilado para 1280x720 em 10 bits por cor
	if ((d0 >> 31) != 1 || (format != 7 && format != 54) || width != 1280 || height != 720 || pitch != 1280
		|| fb < 0xA0000000u || (fb & 0xFFF) || fb != (d1 & 0xFFFFF000u)) {
		bad_frame++;
		return;
	}
	static uint32_t prev_fb;
	// depois de 100 quadros, fotografa o anterior, já filtrado pela placa
	if ((mode == 5 || mode == 13 || mode == 14) && drawn == 100 && prev_fb && prev_fb != fb && !dump_done) {
		const int64_t wait = -2000000, step = -100000; // 200 ms e 10 ms
		KeDelayExecutionThread(0, 0, &wait);
		dump_fb = prev_fb;
		for (int i = 0; i < 1000 && !dump_done; i++)
			KeDelayExecutionThread(0, 0, &step);
	}
	prev_fb = fb;
	volatile uint32_t *rb = (volatile uint32_t *)(uintptr_t)ring;
	uint32_t k;
	if (rb[0] == 0xC0025800u && rb[4] == 0xC03A1000u)
		k = 0;
	else if (rb[7] == 0xC0013F00u && rb[10] == 0xC0025800u && rb[14] == 0xC0301000u)
		k = 10;
	else {
		bad_ring++;
		return;
	}
	const uint32_t key = d0 ^ d1 << 1 ^ d2 << 2;
	uint32_t i = 0;
	while (i < BUFFERS && (cache[i].fb != fb || cache[i].key != key))
		i++;
	if (i == BUFFERS) {
		static uint32_t next;
		i = next++ % BUFFERS;
		cache[i].fb = fb;
		cache[i].key = key;
		const uint32_t bytes = 1280 * 736 * 4, endian = (d1 >> 6) & 3;
		for (uint32_t n = 0; n < KEPT; n++)
			kept[n] = gpu_mmio[keep_regs[n]];
		out = streams + i * STREAM_DWORDS;
		if (active == 14) { // medição: o quadro vira o degradê de posição e depois é lido de volta pelo filtro
			position_pass(bytes, physical(fb), d);
			resolve_pass(physical(fb), 7u << 7 | endian, bytes);
		}
		if (active != 11) // modo 11: sem o passo de preparação/desenho, só a cópia de volta
			sharpen_pass(bytes, physical(fb), d);
		resolve_pass(physical(fb), 7u << 7 | endian, bytes);
		if (active != 10 && active != 11 && active != 12 && active != 13 && active != 14) // modos 10 e 11: sem devolver os registradores lidos do MMIO
			for (uint32_t n = 0; n < KEPT; n++)
				reg(keep_regs[n], kept[n]);
		cache[i].dwords = (uint32_t)(out - (streams + i * STREAM_DWORDS));
		__asm__ volatile("sync" : : : "memory");
	}
	volatile uint32_t *q = rb + k;
	q[4] = 0xC0013F00u; // INDIRECT_BUFFER
	q[5] = MmGetPhysicalAddress(streams + i * STREAM_DWORDS);
	q[6] = cache[i].dwords;
	if (hud) {
		uint32_t n;
		q[8] = hud_list(fb, (d1 >> 6) & 3, &n);
		q[7] = 0xC0013F00u;
		q[9] = n;
		q[10] = 0xC0001000u | ((62 - k - 10) << 16);
	} else
		q[7] = 0xC0001000u | ((62 - k - 7) << 16);
	// "Reenviar tudo": as máscaras de estado pendente do Direct3D, como a rotina 82a008a0 do jogo faz.
	volatile uint32_t *dirty = (volatile uint32_t *)(uintptr_t)device;
	for (int m = 0; m < 10; m++)
		dirty[m] = 0xFFFFFFFFu;
	*(volatile uint64_t *)(uintptr_t)(device + 12248) = 0xFFFFFFFFull;
	__asm__ volatile("sync" : : : "memory");
	drawn++;
}

static uint32_t timebase(void)
{
	uint32_t now;
	__asm__ volatile("mftb %0" : "=r"(now));
	return now;
}

static bool exists(const char *path)
{
	uint16_t n = 0;
	while (path[n])
		n++;
	const ANSI_STRING name = { n, (uint16_t)(n + 1), path };
	const OBJECT_ATTRIBUTES attributes = { .name = &name };
	FILE_NETWORK_OPEN_INFORMATION info;
	return NT_SUCCESS(NtQueryFullAttributesFile(&attributes, &info));
}

// O trecho de importação é: lis r11,hi / addi r11,r11,lo / mtctr r11 / bctr
static uint32_t thunk_target(const volatile uint32_t *p)
{
	if (p[2] != 0x7D6903A6 || p[3] != 0x4E800420 || (p[0] >> 16) != 0x3D60 || (p[1] >> 16) != 0x396B)
		return 0;
	return (p[0] << 16) + (uint32_t)(int16_t)(p[1] & 0xFFFF);
}

static volatile uint32_t *find_thunk(uint32_t base, uint32_t size, uint32_t target)
{
	for (uint32_t page = base; page < base + size; page += 0x1000) {
		if (!MmIsAddressValid((const void *)(uintptr_t)page))
			continue;
		for (uint32_t a = page; a < page + 0x1000; a += 4) {
			// o trecho tem 16 bytes e pode passar para a página seguinte
			if (a + 12 >= page + 0x1000 && !MmIsAddressValid((const void *)(uintptr_t)(a + 12)))
				continue;
			const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)a;
			const uint32_t to = thunk_target(p);
			if (to == target || (to && to == (uint32_t)(uintptr_t)frame_hook))
				return (volatile uint32_t *)(uintptr_t)a;
		}
	}
	return 0;
}

// Troca as duas primeiras instruções numa única escrita de 8 bytes, para o jogo nunca ver metade.
static void redirect(volatile uint32_t *thunk, uint32_t to)
{
	const uint32_t address = (uint32_t)(uintptr_t)thunk;
	void *page = (void *)(uintptr_t)(address & ~0xFFFu);
	const uint32_t protect = MmQueryAddressProtect(address);
	MmSetAddressProtect(page, 0x1000, 0x40);
	const uint32_t high = 0x3D600000u | ((to + 0x8000u) >> 16);
	uint32_t low = 0x396B0000u | (to & 0xFFFFu);
	if (address & 7) {
		// sem alinhamento de 8 não há escrita única: troca as duas instruções em sequência
		thunk[1] = low;
		thunk[0] = high;
	} else {
		__asm__ volatile("rldimi %0,%1,32,0\n std %0,0(%2)\n" : "+r"(low) : "r"(high), "b"(address) : "memory");
	}
	__asm__ volatile("dcbst 0,%0\n sync\n icbi 0,%0\n sync\n isync" : : "r"(address) : "memory");
	if (protect && protect != 0x40)
		MmSetAddressProtect(page, 0x1000, protect);
}

// Limitador do Forza (TU4): o retorno de vblank lê a opção mainthread30fps (+0x95B) e só libera o
// quadro a cada 2 vblanks. Troca o lbz por li r11,0: libera a cada vblank (60 Hz).
static uint32_t fps_state; // 0 nada, 1 trocado, 2 código diferente
static void unlock_one(uint32_t FPS_AT)
{
	volatile uint32_t *p = (volatile uint32_t *)(uintptr_t)FPS_AT;
	if (!MmIsAddressValid((const void *)p))
		return;
	if (*p == 0x39600000u)
		return;
	if (*p != 0x8963095Bu || (p[1] & 0xFF7FFFFFu) != 0x280B0000u) {
		fps_state = 2;
		return;
	}
	void *page = (void *)(uintptr_t)(FPS_AT & ~0xFFFu);
	const uint32_t protect = MmQueryAddressProtect(FPS_AT);
	MmSetAddressProtect(page, 0x1000, 0x40);
	*p = 0x39600000u;
	__asm__ volatile("dcbst 0,%0\n sync\n icbi 0,%0\n sync\n isync" : : "r"(p) : "memory");
	if (protect && protect != 0x40)
		MmSetAddressProtect(page, 0x1000, protect);
}
// 0x824ABBFC: retorno de vblank; 0x8261699C: espera do laço do jogo (2 vblanks com a opção, 1 sem)
static void unlock_fps(void)
{
	fps_state = 1;
	unlock_one(0x824ABBFCu);
	unlock_one(0x8261699Cu);
}

// O console avisa antes de desmontar o programa. A partir daqui ninguém mais lê a memória dele.
static volatile uint32_t closing, reading;

static void on_terminate(void)
{
	__atomic_store_n(&closing, 1, __ATOMIC_SEQ_CST);
	const int64_t tick = -10000; // 1 ms
	while (__atomic_load_n(&reading, __ATOMIC_SEQ_CST))
		KeDelayExecutionThread(0, 0, &tick);
}

static EX_TITLE_TERMINATE_REGISTRATION terminate_registration = { .notification_routine = on_terminate };

static void rumble(uint32_t user, int times)
{
	const int64_t on = -3000000, off = -2000000; // 300 ms e 200 ms
	const INPUT_VIBRATION strong = { 40000, 40000 }, none = { 0, 0 };
	for (int i = 0; i < times; i++) {
		XamInputSetState(user, 0, &strong);
		KeDelayExecutionThread(0, 0, &on);
		XamInputSetState(user, 0, &none);
		KeDelayExecutionThread(0, 0, &off);
	}
}

// Devolve o controle em que BACK + LB acabaram de ser apertados juntos, ou -1.
static int combo_pressed(void)
{
	static bool held[4];
	const uint16_t both = INPUT_GAMEPAD_BACK | INPUT_GAMEPAD_LEFT_SHOULDER;
	int pressed = -1;
	for (uint32_t u = 0; u < 4; u++) {
		INPUT_STATE state;
		const bool now = XamInputGetState(u, 0, &state) == 0 && (state.gamepad.buttons & both) == both;
		if (now && !held[u])
			pressed = (int)u;
		held[u] = now;
	}
	return pressed;
}

static ANSI_STRING text(const char *t)
{
	uint16_t n = 0;
	while (t[n])
		n++;
	return (ANSI_STRING){ n, (uint16_t)(n + 1), t };
}

// Aponta "launch:" para a pasta e pede ao console para abrir o programa (o XLaunchNewImage dos plugins).
static void launch_xex(const char *folder, const char *path)
{
	const ANSI_STRING link = text("\\System??\\launch:"), target = text(folder);
	(void)ObDeleteSymbolicLink(&link);
	const NTSTATUS status = ObCreateSymbolicLink(&link, &target);
	xsdk_plugin_log("abrir %s: link %08X", path, (unsigned)status);
	XamLoaderLaunchTitle(path, 0);
}

static uint32_t chunk[16 * 1024];

static void write_dump(uint32_t fb)
{
	const ANSI_STRING name = text("\\Device\\Harddisk0\\Partition1\\NossaDash\\quadro.bin");
	const OBJECT_ATTRIBUTES attributes = { .name = &name };
	IO_STATUS_BLOCK io;
	HANDLE file;
	NTSTATUS status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, NULL, FILE_ATTRIBUTE_NORMAL,
		FILE_SHARE_READ, 5 /* cria ou substitui */, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
	if (NT_SUCCESS(status)) {
		const volatile uint32_t *from = (const volatile uint32_t *)(uintptr_t)fb;
		for (uint32_t done = 0; done < 1280 * 736 * 4 && NT_SUCCESS(status); done += sizeof chunk) {
			uint32_t n = 1280 * 736 * 4 - done;
			if (n > sizeof chunk)
				n = sizeof chunk;
			for (uint32_t i = 0; i < n / 4; i++)
				chunk[i] = from[done / 4 + i];
			status = NtWriteFile(file, 0, NULL, NULL, &io, chunk, n, NULL);
		}
		NtClose(file);
	}
	xsdk_plugin_log("foto do quadro %08X: %08X fetch %08X %08X %08X %08X", (unsigned)fb, (unsigned)status,
		(unsigned)dump_info[0], (unsigned)dump_info[1], (unsigned)dump_info[2], (unsigned)dump_info[3]);
}

void plugin_main(HANDLE module)
{
	(void)module;
	xsdk_plugin_log_open(LOG);
	xsdk_plugin_log("inicio");
	HANDLE kernel;
	void *swap = 0;
	if (XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0 || !NT_SUCCESS(XexGetProcedureAddress(kernel, 0x25B, &swap))) {
		xsdk_plugin_log("VdSwap nao encontrado");
		return;
	}
	real_swap = (uint32_t)(uintptr_t)swap;
	streams = MmAllocatePhysicalMemoryEx(0, (BUFFERS * STREAM_DWORDS + 6) * 4, PAGE_READWRITE | PAGE_WRITECOMBINE,
		0, 0xFFFFFFFFu, 0);
	xsdk_plugin_log("memoria do quadrado em %08X", (unsigned)(uintptr_t)streams);
	hud = MmAllocatePhysicalMemoryEx(0, BUFFERS * 2 * HUD_DWORDS * 4, PAGE_READWRITE | PAGE_WRITECOMBINE, 0, 0xFFFFFFFFu, 0);
	xsdk_plugin_log("mostrador em %08X", (unsigned)(uintptr_t)hud);
	if (!streams)
		return;
	// a tela inteira (1280x720), como o quadrado de antes mas de -0,5 até 1279,5 e 719,5
	static const uint32_t corners[6] = { 0xBF000000, 0xBF000000, 0x449FF000, 0x00000000, 0x449FF000, 0x4433E000 };
	for (int i = 0; i < 6; i++)
		streams[BUFFERS * STREAM_DWORDS + i] = corners[i];
	xsdk_plugin_log("quadrado v1");
	xsdk_plugin_log("carregado, VdSwap em %08X, gancho em %08X", (unsigned)real_swap,
		(unsigned)(uintptr_t)frame_hook);
	const int64_t tick = -1000000, settle = -50000000; // 100 ms e 5 s
	volatile uint32_t *thunk = 0;
	uint32_t tries = 0, mode = 0, phase = 0, wait = 0, start = 0;
	static uint32_t seen_base, seen_size;
	bool game = false, want = false;
	ExRegisterTitleTerminateNotification(&terminate_registration, 1);
	for (;;) {
		KeDelayExecutionThread(0, 0, &tick);
		if (dump_fb && !dump_done) {
			write_dump(dump_fb);
			dump_done = 1;
		}
		if (__atomic_load_n(&closing, __ATOMIC_SEQ_CST)) {
			active = 0;
			thunk = 0;
			tries = 0;
			if (!phase) {
				want = false;
				calls = drawn = 0;
				for (uint32_t i = 0; i < BUFFERS; i++)
					cache[i].fb = 0;
			}
			if (phase == 2 || phase == 3) {
				xsdk_plugin_log("JOGO FECHOU na fase %u: chamadas %u desenhados %u verde %u px %08X %08X",
					(unsigned)phase, (unsigned)calls, (unsigned)drawn, (unsigned)verde,
					(unsigned)primeiro_px, (unsigned)ultimo_px);
				phase = 0;
				want = false;
			}
			KeDelayExecutionThread(0, 0, &settle);
			ExRegisterTitleTerminateNotification(&terminate_registration, 0);
			ExRegisterTitleTerminateNotification(&terminate_registration, 1);
			__atomic_store_n(&closing, 0, __ATOMIC_SEQ_CST);
			continue;
		}
		if (phase == 0 && test_mode) {
			mode = test_mode;
			test_mode = 0;
			calls = drawn = dump_fb = dump_done = 0;
			for (uint32_t i = 0; i < BUFFERS; i++)
				cache[i].fb = 0;
			xsdk_plugin_log("teste %u: abrindo o jogo", (unsigned)mode);
			launch_xex("\\Device\\Harddisk0\\Partition1\\Games\\Forza_Horizon_1", "launch:\\default.xex");
			phase = 1;
			want = true;
			wait = 0;
		}
		__atomic_store_n(&reading, 1, __ATOMIC_SEQ_CST);
		if (__atomic_load_n(&closing, __ATOMIC_SEQ_CST)) {
			__atomic_store_n(&reading, 0, __ATOMIC_SEQ_CST);
			continue;
		}
		const HANDLE title = *XexExecutableModuleHandle;
		if (title && MmIsAddressValid((const void *)(uintptr_t)title)) {
			const LDR_DATA_TABLE_ENTRY *entry = (const LDR_DATA_TABLE_ENTRY *)(uintptr_t)title;
			if (entry->image_base != seen_base || entry->full_image_size != seen_size) {
				seen_base = entry->image_base;
				seen_size = entry->full_image_size;
				thunk = 0;
				tries = 0;
				xsdk_plugin_log("programa aberto: %08X tam %08X", (unsigned)seen_base, (unsigned)seen_size);
			}
			game = entry->full_image_size == 0x01730000u;
			if (want && game && !thunk && tries < 200) {
				thunk = find_thunk(entry->image_base, entry->full_image_size, real_swap);
				tries++;
				if (thunk)
					xsdk_plugin_log("chamada em %08X", (unsigned)(uintptr_t)thunk);
			}
		}
		bool hooked_now = false;
		if (thunk && MmIsAddressValid((const void *)thunk)) {
			const uint32_t to = thunk_target(thunk);
			if (want && game && to == real_swap) {
				redirect(thunk, (uint32_t)(uintptr_t)frame_hook);
				hooked_now = true;
				unlock_fps();
			} else if (!want && to == (uint32_t)(uintptr_t)frame_hook) {
				redirect(thunk, real_swap);
			}
		}
		__atomic_store_n(&reading, 0, __ATOMIC_SEQ_CST);
		if (hooked_now)
			xsdk_plugin_log("desviado; limite de fps: %s", fps_state == 1 ? "liberado" : fps_state == 2 ? "codigo diferente, nao mexi" : "nao achei");
		if (!phase && auto_on) {
			if (game && !want) {
				want = true;
				calls = drawn = 0;
				dump_done = 1; // sem foto
				xsdk_plugin_log("Forza aberto: nitidez em espera");
			}
			if (want && game) {
				static uint32_t last, before;
				uint32_t now;
				__asm__ volatile("mftb %0" : "=r"(now));
				if (now - last > 49875000u) {
					const uint32_t frames = frame_count;
					if (last)
						shown_fps = (uint32_t)(((uint64_t)(frames - before) * 49875000u + (now - last) / 2) / (now - last));
					before = frames;
					last = now;
				}
				const int pad = combo_pressed();
				if (pad >= 0) {
					user_off = !user_off;
					rumble((uint32_t)pad, user_off ? 1 : 2);
					xsdk_plugin_log("nitidez %s pelo controle", user_off ? "desligada" : "ligada");
				}
				const uint32_t on = !user_off && calls >= 450 ? 13u : 0u;
				if (active != on) {
					active = on;
					for (uint32_t i = 0; i < BUFFERS; i++)
						cache[i].fb = 0;
					if (on)
						xsdk_plugin_log("nitidez ativa no quadro %u", (unsigned)calls);
				}
			}
		}
		if (!phase)
			continue;
		wait++;
		if (wait % 10 == 0)
			xsdk_plugin_log("fase %u: chamadas %u desenhados %u verde %u px %08X %08X recusas %u/%u outro %u",
				(unsigned)phase, (unsigned)calls, (unsigned)drawn, (unsigned)verde, (unsigned)primeiro_px,
				(unsigned)ultimo_px, (unsigned)bad_frame, (unsigned)bad_ring, (unsigned)unknown_game);
		// fase 1: esperar 450 quadros do jogo; fase 2: 300 quadros testando; fase 3: 3 s parado
		if (phase == 1 && calls >= 450) {
			xsdk_plugin_log("ATIVANDO teste %u no quadro %u", (unsigned)mode, (unsigned)calls);
			start = calls;
			phase = 2;
			active = mode;
		} else if (phase == 2 && calls - start >= (mode == 7 ? 1800u : 300u)) {
			active = 0;
			xsdk_plugin_log("SOBREVIVEU: desenhados %u verde %u px %08X %08X", (unsigned)drawn, (unsigned)verde,
				(unsigned)primeiro_px, (unsigned)ultimo_px);
			xsdk_plugin_log("descritor: fmt %u dim %u, jogo d4 %08X d5 %08X", (unsigned)fetch_fmt, (unsigned)fetch_dim,
				(unsigned)seen_d4, (unsigned)seen_d5);
			xsdk_plugin_log("registros do jogo: %08X %08X %08X %08X %08X %08X", (unsigned)kept[0], (unsigned)kept[1],
				(unsigned)kept[2], (unsigned)kept[3], (unsigned)kept[4], (unsigned)kept[5]);
			phase = 3;
			start = wait;
		}
		if ((phase == 3 && wait - start >= 30) || wait > 2000) {
			active = 0;
			want = false;
			phase = 0;
			xsdk_plugin_log("voltando para a dash (chamadas %u)", (unsigned)calls);
			launch_xex("\\Device\\Harddisk0\\Partition1\\NossaDash", "launch:\\dash.xex");
		}
	}
}
