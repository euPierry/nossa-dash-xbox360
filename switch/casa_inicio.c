// Só no menu.nsp: diz ao sistema que este programa é o menu HOME.
#include <switch.h>

u32 __nx_applet_type = AppletType_SystemApplet;
// o teclado, os perfis e o resto das janelas do sistema dividem com a dash a memória dos miniaplicativos
size_t __nx_heap_size = 160 * 1024 * 1024;
