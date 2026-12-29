#include "porte.h"
// main.c inclui este por último, depois de ui.h: daqui em diante todo texto passa por porte_texto.
#define ui_width(f, s) ui_width(f, porte_texto(s))
#define ui_text(x, y, f, c, m, s) ui_text(x, y, f, c, m, porte_texto(s))
#define ui_text_sized(x, y, f, z, c, m, s) ui_text_sized(x, y, f, z, c, m, porte_texto(s))
#define ui_text_down(x, y, f, z, c, m, s) ui_text_down(x, y, f, z, c, m, porte_texto(s))
