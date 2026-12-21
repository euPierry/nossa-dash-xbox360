#include "pipe.h"

#include <malloc.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>

enum { SLOTS = 4, SLOT_BYTES = 512 * 1024 };

typedef struct {
	uint8_t *data[SLOTS];
	size_t size[SLOTS]; // 0 marca o fim
	sem_t empty, full;
	PipeWrite write;
	void *to;
	volatile bool failed;
} Pipe;

static void *drain(void *context)
{
	Pipe *p = context;
	for (int i = 0;; i = (i + 1) % SLOTS) {
		sem_wait(&p->full);
		if (!p->size[i])
			return NULL;
		if (!p->failed && !p->write(p->to, p->data[i], p->size[i]))
			p->failed = true;
		sem_post(&p->empty);
	}
}

bool pipe_copy(PipeRead read, void *from, PipeWrite write, void *to, const volatile bool *stop)
{
	Pipe p = { .write = write, .to = to };
	bool ready = true;
	// alinhado em página: o disco e o HD transferem direto, sem cópia intermediária
	for (int i = 0; i < SLOTS; i++)
		ready &= (p.data[i] = memalign(4096, SLOT_BYTES)) != NULL;
	sem_init(&p.empty, 0, SLOTS);
	sem_init(&p.full, 0, 0);
	pthread_t writer;
	bool ok = ready && pthread_create(&writer, NULL, drain, &p) == 0;
	if (ok) {
		int i = 0, got = 1;
		for (; got > 0; i = (i + 1) % SLOTS) {
			sem_wait(&p.empty);
			size_t have = 0;
			while (have < SLOT_BYTES && !p.failed && !(stop && *stop)) {
				got = read(from, p.data[i] + have, SLOT_BYTES - have);
				if (got <= 0)
					break;
				have += (size_t)got;
			}
			if (p.failed || (stop && *stop)) {
				ok = false;
				got = -1;
				have = 0;
			}
			if (got < 0)
				ok = false;
			p.size[i] = have;
			sem_post(&p.full);
			// o último pedaço foi com dados: falta o marcador de fim
			if (got <= 0 && have) {
				i = (i + 1) % SLOTS;
				sem_wait(&p.empty);
				p.size[i] = 0;
				sem_post(&p.full);
			}
		}
		pthread_join(writer, NULL);
		ok &= !p.failed;
	}
	sem_destroy(&p.empty);
	sem_destroy(&p.full);
	for (int i = 0; i < SLOTS; i++)
		free(p.data[i]);
	return ok;
}
