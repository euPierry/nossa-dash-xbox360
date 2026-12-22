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
// Anota no registro a memória que sobra na parte do sistema: é dela que os plugins gastam, e o Forza precisa de folga ali.
void system_log_memory(const char *when);
uint32_t system_load_plugin(const char *path);

typedef struct {
	float cpu, gpu, board; // graus Celsius
	int ram_used_mb, ram_total_mb;
	float disk_free_gb, disk_total_gb; // livre negativo se não deu para ler
} SystemStats;

// Espaço de uma unidade ("usb1:\\"), em GB; false se ela não responde.
bool system_space(const char *root, float *free_gb, float *total_gb);
// true se a unidade está ligada. device é o nome no sistema, sem barra no fim. Não escreve no registro: é chamada o tempo todo.
bool system_drive_opens(const char *name, const char *device);
void system_stats(SystemStats *stats);

#endif
