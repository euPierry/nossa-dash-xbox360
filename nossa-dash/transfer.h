// Copia o jogo do disco no leitor para hdd:\Games, em segundo plano.
#ifndef TRANSFER_H
#define TRANSFER_H

#include <stdbool.h>

void transfer_disc(void);
void transfer_cancel(void);

bool transfer_busy(void);
const char *transfer_status(void);
float transfer_progress(void); // 0 a 1; negativo quando não há total
// Velocidade em MB/s dos últimos segundos e minutos que faltam; false enquanto ainda mede.
bool transfer_speed(float *mb_per_second, int *minutes_left);
bool transfer_changed(void);   // true uma vez depois que algo mudou no HD

#endif
