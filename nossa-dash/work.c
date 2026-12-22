#include "work.h"

#include <time.h>

volatile bool work_stop;
static int working;

bool work_begin(void)
{
	if (work_closing())
		return false;
	// conta e olha de novo: assim work_quiet nunca deixa de ver quem está entrando
	__atomic_add_fetch(&working, 1, __ATOMIC_SEQ_CST);
	if (!work_closing())
		return true;
	work_end();
	return false;
}

void work_end(void) { __atomic_sub_fetch(&working, 1, __ATOMIC_SEQ_CST); }
bool work_closing(void) { return __atomic_load_n(&work_stop, __ATOMIC_SEQ_CST); }
void work_resume(void) { __atomic_store_n(&work_stop, false, __ATOMIC_SEQ_CST); }

bool work_quiet(int wait_ms)
{
	__atomic_store_n(&work_stop, true, __ATOMIC_SEQ_CST);
	for (int waited = 0; __atomic_load_n(&working, __ATOMIC_SEQ_CST); waited += 10) {
		if (waited >= wait_ms)
			return false;
		nanosleep(&(struct timespec){ .tv_nsec = 10000000 }, NULL);
	}
	return true;
}
