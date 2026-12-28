// O que muda entre o DS de verdade (ds.c) e o ensaio no PC (pc/ensaio.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// Botões, na ordem do DS.
enum { B_A = 1, B_B = 2, B_SELECT = 4, B_START = 8, B_RIGHT = 16, B_LEFT = 32, B_UP = 64, B_DOWN = 128, B_R = 256, B_L = 512, B_X = 1024, B_Y = 2048 };

extern char sys_root[128]; // começo de todo caminho, sem barra no fim: "fat:" ou "sd:"
extern bool sys_dsi;       // rodando no modo DSi

const struct tm *sys_clock(void);
uint32_t sys_ms(void);                    // milésimos desde que ligou
const char *sys_user(void);               // o nome gravado no console
int sys_battery(bool *charging);          // de 0 a 100, ou -1
bool sys_card(uint32_t *free_mb, uint32_t *total_mb);
void sys_memory(int *used_kb, int *total_kb);
int sys_light(int level);                 // brilho de 0 a 3; -1 só pergunta. Devolve -1 se este console não deixa mudar
bool sys_menu(void);                      // dá para voltar ao menu do flashcard?
void sys_power(bool restart);             // desliga, ou volta ao menu do flashcard
const char *sys_launch(const char *path); // caminho inteiro; só volta se der errado, com o motivo
void sys_present(void);                   // mostra os dois quadros

// Cartucho de GBA no Slot-2
bool sys_gba(char name[16], uint32_t *bytes);
void sys_gba_read(uint32_t at, void *to, uint32_t bytes);
