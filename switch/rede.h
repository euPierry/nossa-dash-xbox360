// accept, recv e send que esperam sem segurar o serviço de rede do Switch, que atende poucos pedidos por vez:
// três conexões paradas em recv bastariam para travar a rede da dash inteira. Param quando a dash vai sair ou abrir um jogo.
#ifndef REDE_H
#define REDE_H
#include <stddef.h>

// Esperam até o SO_RCVTIMEO da conexão (sem ele, para sempre). send só volta com tudo enviado.
int porte_accept(int fd);
int porte_recv(int fd, void *to, size_t room);
int porte_send(int fd, const void *from, size_t size);

#define accept(fd, a, n) porte_accept(fd)
#define recv(fd, to, room, flags) porte_recv(fd, to, room)
#define send(fd, from, size, flags) porte_send(fd, from, size)
#endif
