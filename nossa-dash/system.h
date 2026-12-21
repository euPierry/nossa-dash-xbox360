#ifndef DASH_SYSTEM_H
#define DASH_SYSTEM_H
#include <stdbool.h>
#include <stdint.h>

// Desliga ou reinicia o console.
void system_power(bool restart);
// true se o launch.ini abre a nossa dash primeiro.
bool system_autoboot(void);
// Liga ou desliga; devolve a mensagem para a tela.
const char *system_set_autoboot(bool on);

// Carrega um plugin de sistema; devolve o NTSTATUS do console (0 = carregado).
uint32_t system_load_plugin(const char *path);

typedef struct {
	float cpu, gpu, board; // graus Celsius
	int ram_used_mb, ram_total_mb;
	float disk_free_gb, disk_total_gb; // livre negativo se não deu para ler
} SystemStats;

void system_stats(SystemStats *stats);

#endif
