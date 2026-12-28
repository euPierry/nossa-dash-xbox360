// Ensaio da dash no PC: usa uma pasta no lugar do cartão, recebe os botões por texto e grava as duas telas num arquivo PPM.
// uso: ensaio <pasta> <comando>...
//   A B X Y L R START SELECT UP DOWN LEFT RIGHT   aperta um botão
//   tap:x,y   toca na tela de baixo      wait:n   passa n quadros
//   style:n   troca o estilo             shot:arquivo.ppm   grava as telas
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../fonte/dash.h"
#include "../fonte/imagens.h"
#include "../fonte/gfx.h"
#include "../fonte/sistema.h"

char sys_root[128];
bool sys_dsi;
static int light = 2;

const struct tm *sys_clock(void)
{
	static struct tm t = { .tm_hour = 20, .tm_min = 5, .tm_mday = 28, .tm_mon = 11, .tm_year = 126, .tm_wday = 1 };
	return &t;
}
const char *sys_user(void) { return "Pierry"; }
int sys_battery(bool *charging) { *charging = false; return 80; }
bool sys_card(uint32_t *f, uint32_t *t) { *f = 19148; *t = 30436; return true; }
void sys_memory(int *used, int *total) { *used = 2710; *total = 4096; }
int sys_light(int level) { return level >= 0 ? light = level : light; }
bool sys_menu(void) { return true; }
void sys_power(bool restart) { printf("energia: %s\n", restart ? "menu do flashcard" : "desligar"); }
const char *sys_launch(const char *path) { printf("abrir: %s\n", path); return "Este é o ensaio no PC."; }
uint32_t sys_ms(void) { static uint32_t t; return t += 16; }
void sys_present(int top, int y0, int y1) {}
bool sys_fading(void) { return false; }

// Como no DS, o trabalho para no meio e continua depois; aqui a parada é por sorteio, para achar erros de quem usa algo pela metade.
static sem_t go, back;
static void (*job)(void);
static bool in_job, whole;

static void *worker(void *arg)
{
	while (1) {
		sem_wait(&go);
		job();
		job = NULL;
		sem_post(&back);
	}
	return arg;
}

bool sys_work(void (*what)(void), int ms)
{
	static bool ready;
	pthread_t t;
	if (!ready) {
		sem_init(&go, 0, 0);
		sem_init(&back, 0, 0);
		ready = !pthread_create(&t, NULL, worker, NULL);
	}
	if (!job)
		job = what;
	whole = ms >= 1000;
	in_job = true;
	sem_post(&go);
	sem_wait(&back);
	in_job = false;
	return !job;
}

void sys_rest(void)
{
	static uint32_t dice = 1;
	dice = dice * 1103515245 + 12345;
	if (!in_job || whole || (dice >> 16) % 40)
		return;
	sem_post(&back);
	sem_wait(&go);
}

void sys_quick_seek(FILE *f) {}
bool sys_gba(char name[16], uint32_t *bytes) { strcpy(name, "ENSAIO"); *bytes = 1 << 20; return true; }
void sys_gba_read(uint32_t at, void *to, uint32_t n) { memset(to, (int)(at >> 12), n); }

static void shot(const char *path)
{
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6\n256 384\n255\n");
	for (int s = 0; s < 2; s++)
		for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
			const int c = g_screen[s][i];
			for (int k = 0; k < 15; k += 5)
				fputc((c >> k & 31) * 255 / 31, f);
		}
	fclose(f);
}

int main(int argc, char **argv)
{
	static const char *const names[] = { "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y" };
	if (argc < 3)
		return 1;
	snprintf(sys_root, sizeof sys_root, "%s", argv[1]);
	if (!dash_open())
		return 2;
	Input none = { 0 };
	for (int i = 2; i < argc; i++) {
		Input in = { 0 };
		int n = 24;
		if (!strncmp(argv[i], "wait:", 5))
			n = atoi(argv[i] + 5);
		else if (!strncmp(argv[i], "tap:", 4)) {
			sscanf(argv[i] + 4, "%d,%d", &in.x, &in.y);
			in.touching = in.tapped = true;
		} else if (!strncmp(argv[i], "style:", 6))
			dash_style(atoi(argv[i] + 6));
		else if (!strncmp(argv[i], "pronta:", 7)) {
			// deixa prontas na cache a capa e o fundo do jogo com este código
			for (Art a = ART_COVER; a <= ART_BACK; a++) {
				art_get(a, argv[i] + 7, "/");
				art_step(1000);
			}
			continue;
		} else if (!strncmp(argv[i], "shot:", 5)) {
			for (int k = 0; k < 60; k++)
				dash_frame(&none);
			shot(argv[i] + 5);
			continue;
		} else {
			for (int k = 0; k < 12; k++)
				if (!strcmp(argv[i], names[k]))
					in.pressed = in.held = 1u << k;
			if (!in.pressed) {
				fprintf(stderr, "comando desconhecido: %s\n", argv[i]);
				return 3;
			}
		}
		dash_frame(&in);
		for (int k = 0; k < n; k++)
			dash_frame(&none);
	}
	return 0;
}
