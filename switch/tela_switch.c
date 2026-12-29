// O desenho na placa de vídeo do Switch, com o deko3d. Tudo aqui é chamado só pela thread da tela.
#include "porte.h"
#include "sistema_switch.h"

#include <deko3d.h>
#include <malloc.h>
#include <stdlib.h>
#include <switch.h>

enum { W = 1280, H = 720, BUFFERS = 2, MAX_IMAGES = 2600, CODE_BYTES = 64 * 1024, COMMAND_BYTES = 1024 * 1024, STRIDE = 64, MAX_VERTEX_BLOCKS = 8 };

struct PorteImagem {
	DkMemBlock memory;
	DkImage image;
	DkImageFormat format;
	DkImageSwizzle swizzle[4];
	uint32_t w, h, levels, slot;
};

static DkDevice device;
static DkQueue queue;
static DkMemBlock screen_memory, code_memory, command_memory[BUFFERS], upload_command_memory, descriptor_memory;
static DkImage screens[BUFFERS];
static DkSwapchain swapchain;
static DkCmdBuf commands, upload_commands;
static DkFence done[BUFFERS];
static DkShader vertex_shader, fragment_shader;
static int turn, screen_now;
static uint32_t clear_colour = 0xFF000000;
static struct PorteImagem *slots[MAX_IMAGES];
static struct {
	DkMemBlock memory;
	uint8_t *start;
	uint32_t size;
} vertex_blocks[MAX_VERTEX_BLOCKS];
static int vertex_block_count;

static const uint8_t vertex_code[] = {
#embed "tela_vert.dksh"
};
static const uint8_t fragment_code[] = {
#embed "tela_frag.dksh"
};

static uint32_t round_up(uint32_t n, uint32_t to) { return (n + to - 1) / to * to; }

static DkMemBlock memory_new(uint32_t size, uint32_t flags)
{
	DkMemBlockMaker maker;
	dkMemBlockMakerDefaults(&maker, device, round_up(size, DK_MEMBLOCK_ALIGNMENT));
	maker.flags = flags;
	return dkMemBlockCreate(&maker);
}

static DkCmdBuf commands_new(void)
{
	DkCmdBufMaker maker;
	dkCmdBufMakerDefaults(&maker, device);
	return dkCmdBufCreate(&maker);
}

static DkImageDescriptor *image_descriptors(void) { return dkMemBlockGetCpuAddr(descriptor_memory); }
enum { SAMPLER_AT = MAX_IMAGES * sizeof(DkImageDescriptor) };

// A versão de teste usa a biblioteca que confere tudo: um erro de desenho fica escrito no registro.
static void problem(void *unused, const char *where, DkResult result, const char *message)
{
	(void)unused;
	xsdk_log_write("deko3d: %s deu %d %s", where, (int)result, message ? message : "");
	if (result != DkResult_Success)
		svcExitProcess();
}

NTSTATUS xsdk_gpu_open(void)
{
	DkDeviceMaker device_maker;
	dkDeviceMakerDefaults(&device_maker);
	device_maker.cbDebug = problem;
	if (!(device = dkDeviceCreate(&device_maker)))
		return PORTE_FALHOU;
	DkQueueMaker queue_maker;
	dkQueueMakerDefaults(&queue_maker, device);
	queue_maker.flags = DkQueueFlags_Graphics;
	queue = dkQueueCreate(&queue_maker);

	const uint32_t shared = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
	code_memory = memory_new(CODE_BYTES, shared | DkMemBlockFlags_Code);
	descriptor_memory = memory_new(SAMPLER_AT + sizeof(DkSamplerDescriptor), shared);
	upload_command_memory = memory_new(DK_MEMBLOCK_ALIGNMENT, shared);
	for (int i = 0; i < BUFFERS; i++)
		command_memory[i] = memory_new(COMMAND_BYTES, shared);
	if (!queue || !code_memory || !descriptor_memory || !upload_command_memory || !command_memory[0] || !command_memory[1])
		return PORTE_FALHOU;
	commands = commands_new();
	upload_commands = commands_new();

	uint8_t *code = dkMemBlockGetCpuAddr(code_memory);
	const uint32_t second = round_up(sizeof vertex_code, DK_SHADER_CODE_ALIGNMENT);
	_Static_assert(sizeof vertex_code + sizeof fragment_code + 2 * DK_SHADER_CODE_ALIGNMENT + DK_SHADER_CODE_UNUSABLE_SIZE < CODE_BYTES, "aumente CODE_BYTES");
	memcpy(code, vertex_code, sizeof vertex_code);
	memcpy(code + second, fragment_code, sizeof fragment_code);
	DkShaderMaker shader_maker;
	dkShaderMakerDefaults(&shader_maker, code_memory, 0);
	dkShaderInitialize(&vertex_shader, &shader_maker);
	dkShaderMakerDefaults(&shader_maker, code_memory, second);
	dkShaderInitialize(&fragment_shader, &shader_maker);

	DkSampler sampler;
	dkSamplerDefaults(&sampler);
	sampler.minFilter = sampler.magFilter = DkFilter_Linear;
	sampler.mipFilter = DkMipFilter_Linear;
	sampler.wrapMode[0] = sampler.wrapMode[1] = sampler.wrapMode[2] = DkWrapMode_ClampToEdge;
	dkSamplerDescriptorInitialize((DkSamplerDescriptor *)(void *)((uint8_t *)dkMemBlockGetCpuAddr(descriptor_memory) + SAMPLER_AT), &sampler);
	return 0;
}

NTSTATUS xsdk_present_open(int mode, uint32_t buffers, uint32_t interval, uint32_t *w, uint32_t *h)
{
	(void)mode, (void)buffers;
	DkImageLayoutMaker maker;
	dkImageLayoutMakerDefaults(&maker, device);
	maker.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
	maker.format = DkImageFormat_RGBA8_Unorm;
	maker.dimensions[0] = W;
	maker.dimensions[1] = H;
	DkImageLayout layout;
	dkImageLayoutInitialize(&layout, &maker);
	const uint32_t size = round_up((uint32_t)dkImageLayoutGetSize(&layout), dkImageLayoutGetAlignment(&layout));
	if (!(screen_memory = memory_new(size * BUFFERS, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image)))
		return PORTE_FALHOU;
	const DkImage *list[BUFFERS];
	for (int i = 0; i < BUFFERS; i++) {
		dkImageInitialize(&screens[i], &layout, screen_memory, (uint32_t)i * size);
		list[i] = &screens[i];
	}
	DkSwapchainMaker chain;
	dkSwapchainMakerDefaults(&chain, device, nwindowGetDefault(), list, BUFFERS);
	if (!(swapchain = dkSwapchainCreate(&chain)))
		return PORTE_FALHOU;
	dkSwapchainSetSwapInterval(swapchain, interval);
	*w = W;
	*h = H;
	return 0;
}

void xsdk_present_close(void)
{
	dkQueueWaitIdle(queue);
	dkSwapchainDestroy(swapchain);
	dkMemBlockDestroy(screen_memory);
}

// Devolve tudo: a memória que a placa usava volta para o próximo programa.
void xsdk_gpu_close(void)
{
	porte_encerra();
	dkQueueWaitIdle(queue);
	dkQueueDestroy(queue);
	dkCmdBufDestroy(commands);
	dkCmdBufDestroy(upload_commands);
	for (int i = 0; i < MAX_IMAGES; i++)
		if (slots[i])
			dkMemBlockDestroy(slots[i]->memory);
	for (int i = 0; i < vertex_block_count; i++)
		dkMemBlockDestroy(vertex_blocks[i].memory);
	for (int i = 0; i < BUFFERS; i++)
		dkMemBlockDestroy(command_memory[i]);
	dkMemBlockDestroy(upload_command_memory);
	dkMemBlockDestroy(descriptor_memory);
	dkMemBlockDestroy(code_memory);
	dkDeviceDestroy(device);
}

// ---- imagens ----

NTSTATUS xsdk_texture_create(XsdkTexture *t, XsdkFormat format, uint32_t w, uint32_t h, uint32_t levels, bool tiled)
{
	(void)tiled;
	*t = (XsdkTexture){ 0 };
	uint32_t slot = 0;
	while (slot < MAX_IMAGES && slots[slot])
		slot++;
	struct PorteImagem *m = slot < MAX_IMAGES ? memalign(_Alignof(struct PorteImagem), sizeof *m) : NULL;
	if (!m)
		return PORTE_FALHOU;
	memset(m, 0, sizeof *m);
	m->format = format == XSDK_FORMAT_R8 ? DkImageFormat_R8_Unorm : format == XSDK_FORMAT_DXT1 ? DkImageFormat_RGB_BC1 : DkImageFormat_BGRA8_Unorm;
	m->w = w;
	m->h = h;
	m->levels = levels;
	m->slot = slot;
	static const DkImageSwizzle plain[4] = { DkImageSwizzle_Red, DkImageSwizzle_Green, DkImageSwizzle_Blue, DkImageSwizzle_Alpha };
	memcpy(m->swizzle, plain, sizeof plain);
	DkImageLayoutMaker maker;
	dkImageLayoutMakerDefaults(&maker, device);
	maker.format = m->format;
	maker.dimensions[0] = w;
	maker.dimensions[1] = h;
	maker.mipLevels = levels;
	DkImageLayout layout;
	dkImageLayoutInitialize(&layout, &maker);
	const uint32_t size = (uint32_t)dkImageLayoutGetSize(&layout);
	m->memory = memory_new(size, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image);
	if (!m->memory) {
		free(m);
		return PORTE_FALHOU;
	}
	dkImageInitialize(&m->image, &layout, m->memory, 0);
	slots[slot] = m;
	t->size_bytes = size;
	t->imagem = m;
	return 0;
}

static void describe(struct PorteImagem *m)
{
	DkImageView view;
	dkImageViewDefaults(&view, &m->image);
	memcpy(view.swizzle, m->swizzle, sizeof m->swizzle);
	dkImageDescriptorInitialize(&image_descriptors()[m->slot], &view, false, false);
}

void xsdk_texture_swizzle(XsdkTexture *t, const uint32_t channel[4])
{
	static const DkImageSwizzle to[] = { [XSDK_CHANNEL_RED] = DkImageSwizzle_Red, [XSDK_CHANNEL_GREEN] = DkImageSwizzle_Green,
		[XSDK_CHANNEL_BLUE] = DkImageSwizzle_Blue, [XSDK_CHANNEL_ALPHA] = DkImageSwizzle_Alpha, [XSDK_CHANNEL_ZERO] = DkImageSwizzle_Zero,
		[XSDK_CHANNEL_ONE] = DkImageSwizzle_One };
	for (int i = 0; i < 4; i++)
		t->imagem->swizzle[i] = to[channel[i]];
}

// Espera a cópia terminar: acontece no máximo uma vez por quadro (ver finish em covers.c).
void xsdk_texture_upload(XsdkTexture *t, uint32_t level, const void *data, uint32_t pitch)
{
	struct PorteImagem *m = t->imagem;
	const uint32_t w = m->w >> level ? m->w >> level : 1, h = m->h >> level ? m->h >> level : 1;
	const uint32_t rows = m->format == DkImageFormat_RGB_BC1 ? (h + 3) / 4 : h;
	DkMemBlock staging = memory_new(pitch * rows, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
	if (!staging)
		return;
	memcpy(dkMemBlockGetCpuAddr(staging), data, (size_t)pitch * rows);
	describe(m);
	DkImageView view;
	dkImageViewDefaults(&view, &m->image);
	view.mipLevelOffset = (uint8_t)level;
	const DkCopyBuf from = { dkMemBlockGetGpuAddr(staging), 0, 0 };
	const DkImageRect to = { 0, 0, 0, w, h, 1 };
	dkCmdBufClear(upload_commands);
	dkCmdBufAddMemory(upload_commands, upload_command_memory, 0, DK_MEMBLOCK_ALIGNMENT);
	dkCmdBufCopyBufferToImage(upload_commands, &from, &view, &to, 0);
	dkCmdBufBarrier(upload_commands, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors | DkInvalidateFlags_L2Cache);
	dkQueueSubmitCommands(queue, dkCmdBufFinishList(upload_commands));
	dkQueueWaitIdle(queue);
	dkMemBlockDestroy(staging);
}

void xsdk_texture_free(XsdkTexture *t)
{
	if (!t->imagem)
		return;
	dkQueueWaitIdle(queue); // o quadro anterior ainda pode estar usando
	slots[t->imagem->slot] = NULL;
	dkMemBlockDestroy(t->imagem->memory);
	free(t->imagem);
	t->imagem = NULL;
}

// ---- vértices ----

void *xsdk_gpu_alloc(uint32_t size)
{
	if (vertex_block_count == MAX_VERTEX_BLOCKS || size > 0xFFFFFF)
		return NULL;
	DkMemBlock memory = memory_new(size, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
	if (!memory)
		return NULL;
	vertex_blocks[vertex_block_count].memory = memory;
	vertex_blocks[vertex_block_count].size = size;
	return vertex_blocks[vertex_block_count++].start = dkMemBlockGetCpuAddr(memory);
}

// No Xbox um endereço cabe em 32 bits; aqui os 8 de cima dizem o bloco e os outros, a posição nele.
uint32_t xsdk_gpu_address(const volatile void *p)
{
	const uint8_t *at = (const uint8_t *)p;
	for (int i = 0; i < vertex_block_count; i++)
		if (at >= vertex_blocks[i].start && at < vertex_blocks[i].start + vertex_blocks[i].size)
			return (uint32_t)i << 24 | (uint32_t)(at - vertex_blocks[i].start);
	return 0;
}

// ---- quadro ----

NTSTATUS xsdk_present_begin(uint32_t *address, uint32_t wait_ms)
{
	(void)wait_ms;
	*address = 0;
	porte_acordado();
	if (casa_ativa()) {
		casa_quadro();
		return 0;
	}
	return appletMainLoop() ? 0 : PORTE_FALHOU;
}

void xsdk_gpu_set_target(uint32_t w, uint32_t h)
{
	turn = (turn + 1) % BUFFERS;
	// a memória de comandos deste quadro só pode ser reescrita depois que a placa a leu
	static bool sent[BUFFERS];
	if (sent[turn])
		dkFenceWait(&done[turn], -1);
	sent[turn] = true;
	screen_now = dkQueueAcquireImage(queue, swapchain);

	dkCmdBufClear(commands);
	dkCmdBufAddMemory(commands, command_memory[turn], 0, COMMAND_BYTES);
	DkImageView view;
	dkImageViewDefaults(&view, &screens[screen_now]);
	dkCmdBufBindRenderTarget(commands, &view, NULL);
	const DkViewport viewport = { 0, 0, (float)w, (float)h, 0, 1 };
	const DkScissor all = { 0, 0, w, h };
	dkCmdBufSetViewports(commands, 0, &viewport, 1);
	dkCmdBufSetScissors(commands, 0, &all, 1);
	dkCmdBufClearColorFloat(commands, 0, DkColorMask_RGBA, (float)(clear_colour >> 16 & 255) / 255, (float)(clear_colour >> 8 & 255) / 255,
		(float)(clear_colour & 255) / 255, 1);

	const DkShader *const shaders[] = { &vertex_shader, &fragment_shader };
	dkCmdBufBindShaders(commands, DkStageFlag_GraphicsMask, shaders, 2);
	DkRasterizerState raster;
	dkRasterizerStateDefaults(&raster);
	raster.cullMode = DkFace_None;
	dkCmdBufBindRasterizerState(commands, &raster);
	DkColorState colour;
	dkColorStateDefaults(&colour);
	dkColorStateSetBlendEnable(&colour, 0, true);
	dkCmdBufBindColorState(commands, &colour);
	DkColorWriteState write;
	dkColorWriteStateDefaults(&write);
	dkCmdBufBindColorWriteState(commands, &write);
	DkBlendState blend;
	dkBlendStateDefaults(&blend);
	dkBlendStateSetFactors(&blend, DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha);
	dkCmdBufBindBlendState(commands, 0, &blend);
	DkDepthStencilState depth;
	dkDepthStencilStateDefaults(&depth);
	depth.depthTestEnable = depth.depthWriteEnable = false;
	dkCmdBufBindDepthStencilState(commands, &depth);

	// a ordem dos números de cada ponto, como em layout de ui.c
	static const DkVtxAttribState attributes[] = {
		{ .bufferId = 0, .offset = 0, .size = DkVtxAttribSize_2x32, .type = DkVtxAttribType_Float },
		{ .bufferId = 0, .offset = 8, .size = DkVtxAttribSize_4x32, .type = DkVtxAttribType_Float },
		{ .bufferId = 0, .offset = 24, .size = DkVtxAttribSize_2x32, .type = DkVtxAttribType_Float },
		{ .bufferId = 0, .offset = 32, .size = DkVtxAttribSize_4x32, .type = DkVtxAttribType_Float },
		{ .bufferId = 0, .offset = 48, .size = DkVtxAttribSize_4x32, .type = DkVtxAttribType_Float },
	};
	static const DkVtxBufferState buffer = { STRIDE, 0 };
	dkCmdBufBindVtxAttribState(commands, attributes, 5);
	dkCmdBufBindVtxBufferState(commands, &buffer, 1);
	const DkGpuAddr descriptors = dkMemBlockGetGpuAddr(descriptor_memory);
	dkCmdBufBindImageDescriptorSet(commands, descriptors, MAX_IMAGES);
	dkCmdBufBindSamplerDescriptorSet(commands, descriptors + SAMPLER_AT, 1);
}

void xsdk_gpu_set_scissor(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	const DkScissor s = { x, y, w, h };
	dkCmdBufSetScissors(commands, 0, &s, 1);
}

void xsdk_gpu_set_texture(uint32_t slot, const XsdkTexture *t, const XsdkSamplerState *s)
{
	(void)s;
	dkCmdBufBindTexture(commands, DkStage_Fragment, slot, dkMakeTextureHandle(t->imagem->slot, 0));
}

void xsdk_gpu_set_vertices(uint32_t stream, uint32_t address, uint32_t size)
{
	dkCmdBufBindVtxBuffer(commands, stream, dkMemBlockGetGpuAddr(vertex_blocks[address >> 24].memory) + (address & 0xFFFFFF), size);
}

void xsdk_gpu_draw(int primitive, uint32_t count)
{
	(void)primitive;
	dkCmdBufDraw(commands, DkPrimitive_Triangles, count, 1, 0, 0);
}

void xsdk_gpu_resolve(uint32_t address, uint32_t w, uint32_t h, uint32_t clear)
{
	(void)address, (void)w, (void)h;
	clear_colour = clear;
}

void xsdk_present_end(void)
{
	dkCmdBufSignalFence(commands, &done[turn], false);
	dkQueueSubmitCommands(queue, dkCmdBufFinishList(commands));
	dkQueuePresentImage(queue, swapchain, screen_now);
}
