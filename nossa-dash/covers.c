// Capas e banners: arquivo na pasta do jogo, senão o que já foi baixado, senão o servidor de imagens do Xbox.
#include "covers.h"

#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "xsdk/gpu.h"
#include "xsdk/log.h"

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

enum { MAX_COVERS = 256, MAX_FILE = 2 * 1024 * 1024, MAX_SIDE = 1920 };
enum { WAITING, DECODED, READY, NONE };

typedef struct {
	char xex[256];
	volatile int state;
	bool banner;
	uint32_t *pixels;
	Cover cover;
} Entry;

static Entry entries[MAX_COVERS];
static volatile int used;
static volatile bool downloading;

static uint32_t big_endian(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// TitleID do cabeçalho XEX2 (informações de execução, chave 0x00040006); 0 se não achar.
uint32_t title_id(const char *xex)
{
	enum { HEAD = 64 * 1024 };
	uint8_t *head = malloc(HEAD);
	FILE *f = head ? fopen(xex, "rb") : NULL;
	size_t n = 0;
	if (f) {
		n = fread(head, 1, HEAD, f);
		fclose(f);
	}
	uint32_t id = 0;
	// pacote STFS (GOD, Arcade): o TitleID fica em 0x360
	if (n > 0x364 && (!memcmp(head, "LIVE", 4) || !memcmp(head, "PIRS", 4) || !memcmp(head, "CON ", 4)))
		id = big_endian(head + 0x360);
	else if (n > 24 && !memcmp(head, "XEX2", 4)) {
		const uint32_t count = big_endian(head + 0x14);
		for (uint32_t i = 0; i < count && 0x18 + i * 8 + 8 <= n; i++) {
			if (big_endian(head + 0x18 + i * 8) != 0x00040006)
				continue;
			const uint32_t at = big_endian(head + 0x1C + i * 8);
			if (at < n && n - at >= 16)
				id = big_endian(head + at + 12);
			break;
		}
	}
	free(head);
	return id;
}

static uint8_t *read_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	uint8_t *data = malloc(MAX_FILE);
	*size = data ? fread(data, 1, MAX_FILE, f) : 0;
	fclose(f);
	if (!*size) {
		free(data);
		return NULL;
	}
	return data;
}

// GET simples em HTTP/1.0; devolve só o corpo de uma resposta 200.
static uint8_t *download(uint32_t id, const char *name, size_t *size)
{
	const char *host = "download.xbox.com";
	struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *where = NULL;
	if (getaddrinfo(host, "80", &hints, &where) != 0 || !where)
		return NULL;
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	uint8_t *data = NULL;
	if (fd >= 0) {
		const struct timeval wait = { .tv_sec = 15 };
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
		char request[256];
		const int length = snprintf(request, sizeof request,
			"GET /content/images/66acd000-77fe-1000-9115-d802%08x/1033/%s HTTP/1.0\r\nHost: %s\r\n\r\n",
			(unsigned)id, name, host);
		data = malloc(MAX_FILE + 1);
		if (data && connect(fd, where->ai_addr, where->ai_addrlen) == 0 && send(fd, request, length, 0) == length) {
			size_t have = 0;
			int got;
			while (have < MAX_FILE && (got = recv(fd, data + have, MAX_FILE - have, 0)) > 0)
				have += (size_t)got;
			data[have] = 0;
			const char *body = strstr((const char *)data, "\r\n\r\n");
			if (body && have > 12 && !memcmp(data + 9, "200", 3)) {
				const size_t skip = (size_t)(body + 4 - (const char *)data);
				*size = have - skip;
				memmove(data, data + skip, *size);
			} else {
				free(data);
				data = NULL;
			}
		} else {
			free(data);
			data = NULL;
		}
		close(fd);
	}
	freeaddrinfo(where);
	return data;
}

static bool decode(Entry *e, const uint8_t *data, size_t size)
{
	int w, h, channels;
	if (!stbi_info_from_memory(data, (int)size, &w, &h, &channels) || w > MAX_SIDE || h > MAX_SIDE)
		return false;
	uint8_t *rgba = stbi_load_from_memory(data, (int)size, &w, &h, &channels, 4);
	if (!rgba)
		return false;
	uint32_t *pixels = malloc((size_t)w * h * 4);
	if (pixels) {
		for (int i = 0; i < w * h; i++)
			pixels[i] = (uint32_t)rgba[i * 4 + 3] << 24 | (uint32_t)rgba[i * 4] << 16 |
				(uint32_t)rgba[i * 4 + 1] << 8 | rgba[i * 4 + 2];
		e->pixels = pixels;
		e->cover.width = w;
		e->cover.height = h;
	}
	stbi_image_free(rgba);
	// imagem grande vai pela metade: sobra memória para muitos jogos
	if (pixels && w > 800) {
		const int hw = w / 2, hh = h / 2;
		for (int y = 0; y < hh; y++)
			for (int x = 0; x < hw; x++) {
				const uint32_t *a = &pixels[y * 2 * w + x * 2], *b = a + w;
				uint32_t c = 0;
				for (int shift = 0; shift < 32; shift += 8)
					c |= (((a[0] >> shift & 255) + (a[1] >> shift & 255) + (b[0] >> shift & 255) +
						(b[1] >> shift & 255)) / 4) << shift;
				pixels[y * hw + x] = c;
			}
		e->cover.width = hw;
		e->cover.height = hh;
	}
	return pixels != NULL;
}

static bool find_cover(Entry *e)
{
	char path[300];
	const char *slash = strrchr(e->xex, '\\');
	const int folder = slash ? (int)(slash - e->xex) : 0;
	static const char *const covers[] = { "cover.jpg", "cover.png" };
	static const char *const banners[] = { "banner.jpg", "background.jpg" };
	const char *const *names = e->banner ? banners : covers;
	size_t size = 0;
	uint8_t *data = NULL;
	for (int i = 0; i < 2 && !data; i++) {
		snprintf(path, sizeof path, "%.*s\\%s", folder, e->xex, names[i]);
		data = read_file(path, &size);
	}
	if (!data) {
		const uint32_t id = title_id(e->xex);
		if (!id)
			return false;
		snprintf(path, sizeof path, "game:\\capas\\%08X%s.jpg", (unsigned)id, e->banner ? "_fundo" : "");
		data = read_file(path, &size);
		if (!data && downloading && (data = download(id, e->banner ? "background.jpg" : "boxartlg.jpg", &size)) != NULL) {
			mkdir("game:\\capas", 0777);
			FILE *f = fopen(path, "wb");
			if (f) {
				const bool whole = fwrite(data, 1, size, f) == size;
				if (fclose(f) != 0 || !whole)
					remove(path);
			}
			xsdk_log_write("capas: baixada %08X, %u bytes", (unsigned)id, (unsigned)size);
		}
	}
	const bool ok = data && decode(e, data, size);
	free(data);
	return ok;
}

static void *work(void *unused)
{
	(void)unused;
	for (;;) {
		for (int i = 0; i < used; i++) {
			if (entries[i].state != WAITING)
				continue;
			const bool ok = find_cover(&entries[i]);
			__sync_synchronize();
			entries[i].state = ok ? DECODED : NONE;
		}
		nanosleep(&(struct timespec){ .tv_nsec = 100000000 }, NULL);
	}
	return NULL;
}

void covers_start(bool download_them)
{
	downloading = download_them;
	pthread_t thread;
	if (pthread_create(&thread, NULL, work, NULL) == 0)
		pthread_detach(thread);
}

void covers_set_download(bool download_them)
{
	downloading = download_them;
}

void covers_retry(void)
{
	for (int i = 0; i < used; i++)
		if (entries[i].state == NONE)
			entries[i].state = WAITING;
}

static const Cover *get(const char *xex, bool banner)
{
	for (int i = 0; i < used; i++) {
		Entry *e = &entries[i];
		if (e->banner != banner || strcmp(e->xex, xex))
			continue;
		if (e->state == DECODED) {
			// a textura é criada aqui, na thread que desenha
			__sync_synchronize();
			const NTSTATUS status = xsdk_texture_create(&e->cover.texture, XSDK_FORMAT_A8R8G8B8,
				(uint32_t)e->cover.width, (uint32_t)e->cover.height, 1, true);
			if (NT_SUCCESS(status)) {
				xsdk_texture_upload(&e->cover.texture, 0, e->pixels, (uint32_t)e->cover.width * 4);
				xsdk_gpu_invalidate(e->cover.texture.address, e->cover.texture.size_bytes);
			}
			free(e->pixels);
			e->pixels = NULL;
			e->state = NT_SUCCESS(status) ? READY : NONE;
		}
		return e->state == READY ? &e->cover : NULL;
	}
	if (used < MAX_COVERS) {
		snprintf(entries[used].xex, sizeof entries[used].xex, "%s", xex);
		entries[used].banner = banner;
		entries[used].state = WAITING;
		__sync_synchronize();
		used++;
	}
	return NULL;
}

const Cover *cover_get(const char *xex)
{
	return get(xex, false);
}

const Cover *banner_get(const char *xex)
{
	return get(xex, true);
}
