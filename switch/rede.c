#include "caminho.h"
#include "rede.h"
#undef accept
#undef recv
#undef send
#include "../nossa-dash/work.h"

#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

typedef struct {
	uint64_t since;
	long limit_ms; // 0: sem limite
	int naps;
} Espera;

static uint64_t now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

// Dorme um pouco, cada vez mais. false: acabou o tempo, ou a dash vai sair.
static bool nap(int fd, Espera *w, int longest_ms)
{
	if (work_closing())
		return false;
	if (!w->since) {
		struct timeval t = { 0 };
		socklen_t size = sizeof t;
		w->since = now_ms();
		w->limit_ms = getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, &size) == 0 ? (long)(t.tv_sec * 1000 + t.tv_usec / 1000) : 30000;
	}
	if (w->limit_ms && now_ms() - w->since >= (uint64_t)w->limit_ms) {
		errno = EAGAIN;
		return false;
	}
	const int ms = ++w->naps < 50 ? 1 : longest_ms;
	nanosleep(&(struct timespec){ .tv_nsec = ms * 1000000 }, NULL);
	return true;
}

static bool later(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

int porte_accept(int fd)
{
	for (Espera w = { 0 };;) {
		struct pollfd p = { .fd = fd, .events = POLLIN };
		const int r = poll(&p, 1, 0);
		if (r > 0)
			return accept(fd, NULL, NULL);
		if ((r < 0 && !later()) || !nap(fd, &w, 50))
			return -1;
	}
}

int porte_recv(int fd, void *to, size_t room)
{
	for (Espera w = { 0 };;) {
		const int r = (int)recv(fd, to, room, MSG_DONTWAIT);
		if (r >= 0)
			return r;
		if (!later() || !nap(fd, &w, 20))
			return -1;
	}
}

int porte_send(int fd, const void *from, size_t size)
{
	size_t sent = 0;
	for (Espera w = { 0 }; sent < size;) {
		const int r = (int)send(fd, (const char *)from + sent, size - sent, MSG_DONTWAIT | MSG_NOSIGNAL);
		if (r > 0) {
			sent += (size_t)r;
			w = (Espera){ 0 };
		} else if (r == 0 || !later() || !nap(fd, &w, 5)) {
			return -1;
		}
	}
	return (int)sent;
}
