#pragma once
#include <stdbool.h>

void abrir_guardar_driver(void);  // antes de usar o cartão: guarda o driver como ele veio do flashcard
void abrir_proprio(const char *path); // o arquivo da própria dash, para voltar a ela
bool abrir_menu(void);            // existe um menu do flashcard para onde voltar?
const char *abrir(const char *path); // caminho com fat: ou sd:. Só volta se der errado
