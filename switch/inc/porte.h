// O pedaço do xsdk que a dash usa, refeito para o Switch (tela_switch.c, sistema_switch.c) e para o PC (testes/).
// Assim os arquivos de ../nossa-dash compilam sem mudar.
#ifndef PORTE_H
#define PORTE_H
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// ---- o que é do sistema do Xbox ----

typedef int32_t NTSTATUS;
typedef uintptr_t HANDLE;
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define PORTE_FALHOU ((NTSTATUS)0xC0000001)
enum { ERROR_SUCCESS = 0, ERROR_IO_INCOMPLETE = 996, ERROR_IO_PENDING = 997, ERROR_NOT_FOUND = 1168 };

typedef struct {
	uint16_t length, maximum_length;
	const char *buffer;
} ANSI_STRING;

typedef struct {
	HANDLE event;
	uint32_t extended_error;
} XAM_OVERLAPPED;

typedef struct {
	uint64_t xuid;
	char name[16];
} USER_SIGNIN_INFO;

enum {
	INPUT_GAMEPAD_DPAD_UP = 0x0001, INPUT_GAMEPAD_DPAD_DOWN = 0x0002, INPUT_GAMEPAD_DPAD_LEFT = 0x0004, INPUT_GAMEPAD_DPAD_RIGHT = 0x0008,
	INPUT_GAMEPAD_START = 0x0010, INPUT_GAMEPAD_BACK = 0x0020, INPUT_GAMEPAD_LEFT_SHOULDER = 0x0100, INPUT_GAMEPAD_RIGHT_SHOULDER = 0x0200,
	INPUT_GAMEPAD_A = 0x1000, INPUT_GAMEPAD_B = 0x2000, INPUT_GAMEPAD_X = 0x4000, INPUT_GAMEPAD_Y = 0x8000,
};
typedef struct {
	struct {
		uint16_t buttons;
		int16_t thumb_lx, thumb_ly;
	} gamepad;
} INPUT_STATE;
uint32_t XamInputGetState(uint32_t user, uint32_t flags, INPUT_STATE *state);

// Não existem fora do Xbox: respondem "não tem", e a dash segue sem.
static inline NTSTATUS ObCreateSymbolicLink(const ANSI_STRING *link, const ANSI_STRING *target) { (void)link; (void)target; return PORTE_FALHOU; }
static inline uint32_t XexGetModuleHandle(const char *name, HANDLE *out) { (void)name; *out = 0; return ERROR_NOT_FOUND; }
static inline NTSTATUS XexGetProcedureAddress(HANDLE module, uint32_t ordinal, void **out) { (void)module; (void)ordinal; *out = NULL; return PORTE_FALHOU; }
static inline uint32_t XamUserGetSigninState(uint32_t user) { (void)user; return 0; }
static inline uint32_t XamUserGetSigninInfo(uint32_t user, uint32_t flags, USER_SIGNIN_INFO *info) { (void)user; (void)flags; (void)info; return ERROR_NOT_FOUND; }
static inline uint32_t XamShowSigninUI(uint32_t panes, uint32_t flags) { (void)panes; (void)flags; return ERROR_NOT_FOUND; }
static inline uint32_t XamContentClose(const char *root, XAM_OVERLAPPED *o) { (void)root; (void)o; return ERROR_NOT_FOUND; }
uint32_t XamContentOpenFile(uint32_t user, const char *root, const char *path, uint32_t flags, uint32_t a, uint32_t b, uint32_t *c);
static inline void xsdk_xam_prepare(XAM_OVERLAPPED *o) { memset(o, 0, sizeof *o); }
static inline uint32_t xsdk_xam_returned(XAM_OVERLAPPED *o, uint32_t r) { (void)o; return r; }
static inline uint32_t xsdk_xam_wait(XAM_OVERLAPPED *o, uint32_t ms, uint32_t *r) { (void)o; (void)ms; (void)r; return ERROR_SUCCESS; }

// ---- xsdk ----

void xsdk_log_write(const char *format, ...) __attribute__((format(printf, 1, 2)));
void xsdk_thread_move(uint32_t core);
struct in_addr;
typedef struct {
	uint16_t receive_kb, send_kb;
} XsdkNetworkLimits; // só o Xbox usa
int xsdk_net_address(struct in_addr *address); // 0 = há rede
// Só volta se não conseguir abrir.
void xsdk_launch(const char *path, const void *data, uint32_t size);

typedef enum { XSDK_FORMAT_R8, XSDK_FORMAT_A8R8G8B8, XSDK_FORMAT_DXT1 } XsdkFormat;
typedef struct {
	uint32_t address, size_bytes;
	struct PorteImagem *imagem; // de quem desenha: tela_switch.c ou testes/tela_pc.c
} XsdkTexture;

enum { XSDK_CHANNEL_RED, XSDK_CHANNEL_GREEN, XSDK_CHANNEL_BLUE, XSDK_CHANNEL_ALPHA, XSDK_CHANNEL_ZERO, XSDK_CHANNEL_ONE };
NTSTATUS xsdk_texture_create(XsdkTexture *t, XsdkFormat format, uint32_t w, uint32_t h, uint32_t levels, bool tiled);
void xsdk_texture_upload(XsdkTexture *t, uint32_t level, const void *data, uint32_t pitch);
void xsdk_texture_swizzle(XsdkTexture *t, const uint32_t channel[4]);
void xsdk_texture_free(XsdkTexture *t);

// Estados fixos: a dash usa um só de cada, e quem desenha já sabe quais são.
enum { XSDK_FILTER_LINEAR, XSDK_ADDRESS_CLAMP };
typedef struct {
	int mag_filter, min_filter, mip_filter, address_u, address_v;
} XsdkSampler;
typedef XsdkSampler XsdkSamplerState;
static inline void xsdk_texture_sampler_state(XsdkSamplerState *out, const XsdkSampler *in) { *out = *in; }
enum { XSDK_BLEND_ONE, XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD, XSDK_WRITE_ALL = 15 };
typedef struct {
	int color_source, color_dest, color_op, alpha_source, alpha_dest, alpha_op, write_mask;
} XsdkBlend;
typedef XsdkBlend XsdkBlendState;
static inline void xsdk_gpu_blend_state(XsdkBlendState *out, const XsdkBlend *in) { *out = *in; }
static inline void xsdk_gpu_set_blend(const XsdkBlendState *b) { (void)b; }

enum { XSDK_USAGE_POSITION, XSDK_USAGE_COLOR, XSDK_USAGE_TEXCOORD };
enum { XSDK_VERTEX_FLOAT2, XSDK_VERTEX_FLOAT4 };
typedef struct {
	int usage, usage_index, format, offset_bytes;
} XsdkVertexElement;
typedef struct {
	int which;
} XsdkShader;
typedef struct {
	const void *container;
	uint32_t container_bytes;
} PorteShader;
static inline NTSTATUS xsdk_shader_load(XsdkShader *s, const void *data, uint32_t size) { (void)s; (void)data; (void)size; return 0; }
static inline NTSTATUS xsdk_shader_set_vertex_layout(XsdkShader *s, const XsdkVertexElement *e, int n, const uint32_t *stride) { (void)s; (void)e; (void)n; (void)stride; return 0; }
static inline void xsdk_gpu_set_shaders(const XsdkShader *v, const XsdkShader *p) { (void)v; (void)p; }
static inline void xsdk_built_shader_set_literals(const PorteShader *s) { (void)s; }

NTSTATUS xsdk_gpu_open(void);
void xsdk_gpu_close(void);
void *xsdk_gpu_alloc(uint32_t size);           // memória de vértices
uint32_t xsdk_gpu_address(const volatile void *p);
static inline void xsdk_gpu_invalidate(uint32_t address, uint32_t size) { (void)address; (void)size; }
void xsdk_gpu_set_target(uint32_t w, uint32_t h);
void xsdk_gpu_set_scissor(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void xsdk_gpu_set_texture(uint32_t slot, const XsdkTexture *t, const XsdkSamplerState *s);
void xsdk_gpu_set_vertices(uint32_t stream, uint32_t address, uint32_t size);
enum { XSDK_PRIMITIVE_TRIANGLE_LIST };
void xsdk_gpu_draw(int primitive, uint32_t count);
// No Xbox copia o quadro e limpa para o próximo; aqui só guarda a cor com que o próximo começa.
void xsdk_gpu_resolve(uint32_t address, uint32_t w, uint32_t h, uint32_t clear);

enum { XSDK_DISPLAY_720P };
NTSTATUS xsdk_present_open(int mode, uint32_t buffers, uint32_t interval, uint32_t *w, uint32_t *h);
NTSTATUS xsdk_present_begin(uint32_t *address, uint32_t wait_ms); // falha quando é hora de sair
void xsdk_present_end(void);
void xsdk_present_close(void);

// A foto da tela, pedida pelo FTP, ainda não existe aqui: responde que não deu.
static inline uint32_t xsdk_gpu_fence(void) { return 0; }
static inline NTSTATUS xsdk_gpu_wait(uint32_t fence, uint32_t ms) { (void)fence; (void)ms; return PORTE_FALHOU; }
static inline NTSTATUS xsdk_texture_init(XsdkTexture *t, XsdkFormat f, uint32_t w, uint32_t h, uint32_t l, bool tiled) { (void)t; (void)f; (void)w; (void)h; (void)l; (void)tiled; return PORTE_FALHOU; }
static inline void *xsdk_present_pixels(uint32_t address) { (void)address; return NULL; }
static inline void xsdk_texture_attach(XsdkTexture *t, void *p) { (void)t; (void)p; }
static inline void xsdk_texture_download_rows(const XsdkTexture *t, uint32_t l, uint32_t y, uint32_t n, void *out, uint32_t pitch) { (void)t; (void)l; (void)y; (void)n; (void)out; (void)pitch; }

// ---- avisos e versão ----

const char *porte_aviso(void);    // uma frase para mostrar agora, ou NULL
bool porte_inicio(void);          // apertaram HOME sem jogo aberto: hora de voltar ao começo da dash
const char *porte_programa(void); // o arquivo desta dash
void porte_sorteia(void *out, size_t size); // números que ninguém adivinha
#ifndef NOSSA_VERSAO
#define NOSSA_VERSAO "0.0" // o GitHub põe o número de verdade
#endif

// ---- jogos ----

// Entrega cada jogo e programa do console; id vira a pasta "nx:\<id>", onde fica cover.jpg.
typedef void (*PorteAchou)(const char *path, const char *name, bool game);
void porte_jogos(PorteAchou achou);

// Os textos que falam do Xbox, trocados na hora de desenhar.
const char *porte_texto(const char *s);
#endif
