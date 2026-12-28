#pragma once
#include <stdbool.h>
#include <stdint.h>

#define VERSION "0.2.1"

typedef struct {
	uint32_t pressed, held; // botões
	bool touching, tapped;  // tapped: a caneta acabou de encostar
	int x, y;
} Input;

bool dash_open(void);                 // depois de o cartão estar pronto; false se faltou memória
bool dash_frame(const Input *in);     // um quadro; true se a tela mudou
void dash_style(int style);           // só para o ensaio
