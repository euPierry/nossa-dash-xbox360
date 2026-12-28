// O que muda entre o DS de verdade (ds.c) e o ensaio no PC (pc/ensaio.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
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
// Mostra o que mudou: as linhas de y0 a y1 da tela de baixo (y0 == y1: nada) e a de cima. FADE: a de cima troca aos poucos.
enum { TOP_SAME, TOP_NEW, TOP_FADE };
void sys_present(int top, int y0, int y1);
bool sys_fading(void);                    // a troca da tela de cima ainda não terminou

// Um trabalho demorado (abrir uma imagem) feito aos poucos: sys_work anda com ele por uns milésimos e devolve true quando termina.
// Dentro dele, sys_rest devolve a vez se o tempo acabou.
bool sys_work(void (*job)(void), int ms);
void sys_rest(void);
void sys_quick_seek(FILE *f);             // vai direto a qualquer ponto de um arquivo grande

// Cartucho de GBA no Slot-2
bool sys_gba(char name[16], uint32_t *bytes);
void sys_gba_read(uint32_t at, void *to, uint32_t bytes);
