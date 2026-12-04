/**
 * Atomicity of unaligned 64-bit accesses.
 * Copyright (C) 2026 Lazar Razvan.
 *
 * A writer thread keeps storing two values whose bytes all differ into the
 * same uint64_t; a reader thread keeps loading it. If the reader ever sees a
 * value that is neither of the two, part of it came from one store and part
 * from the other: the access was not atomic (a torn read). The value sits at
 * OFFSET bytes from the start of a 64-byte cache line, so it can be aligned,
 * unaligned inside one line, or split across two lines.
 *
 * Intel SDM Vol. 3A, §9.1.1 "Guaranteed Atomic Operations"
 *
 * Build options:
 *	-DOFFSET=<n>		: byte offset of the value in its cache line (required)
 *	-DDURATION=<s>		: seconds the threads run (required)
 *	-DWRITER_CPU=<cpu>	: logical CPU for the writer (default: not pinned)
 *	-DREADER_CPU=<cpu>	: logical CPU for the reader (default: not pinned)
 */

// Must come before any #include: exposes the Linux-specific affinity API
// (cpu_set_t, pthread_attr_setaffinity_np, sched_getcpu).
#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <assert.h>
#include <stddef.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>


//-----------------------------------------------------------------------------

#ifndef OFFSET
#error "build with -DOFFSET=<value>"
#endif

#ifndef DURATION
#error "build with -DDURATION=<value> s"
#endif

// Logical CPU each thread is pinned to (see `lscpu -e`). -1 leaves the
// choice to the scheduler.
#ifndef WRITER_CPU
#define WRITER_CPU	-1
#endif

#ifndef READER_CPU
#define READER_CPU	-1
#endif

//-----------------------------------------------------------------------------

#define CACHE_LINE_SIZE			64
#define STORE_VALUE				0x1111111122222222U


//-----------------------------------------------------------------------------

#define ASSERT_OK(call)									\
	do {												\
		int rc __attribute__((unused)) = (call);		\
		assert(rc == 0);								\
	} while (0)


//-----------------------------------------------------------------------------

typedef struct __attribute__((packed, aligned(CACHE_LINE_SIZE))) data_s {

	uint8_t				padding[OFFSET];
	volatile uint64_t	value;

} data_t;

_Static_assert(offsetof(data_t, value) == OFFSET);
_Static_assert(_Alignof(data_t) == CACHE_LINE_SIZE);


//-----------------------------------------------------------------------------

// thread ids
pthread_t thread1;
pthread_t thread2;

// shared data and state
data_t data;
atomic_bool running;

// reader data
uint64_t reader_misses;
uint64_t reader_loops;

// CPU each thread actually started on
int writer_ran_on;
int reader_ran_on;


//-----------------------------------------------------------------------------

// Create a thread pinned to `cpu`, or unpinned if `cpu` is negative. The
// affinity is set through the attribute, so the thread runs on `cpu` from
// its first instruction instead of being moved there after it started.
static void create_thread(pthread_t *thread, void *(*fn)(void *), int cpu)
{
	pthread_attr_t attr;
	cpu_set_t set;

	ASSERT_OK(pthread_attr_init(&attr));

	if (cpu >= 0) {
		CPU_ZERO(&set);
		CPU_SET(cpu, &set);
		// returns an error number (EINVAL for a CPU that doesn't exist)
		ASSERT_OK(pthread_attr_setaffinity_np(&attr, sizeof(set), &set));
	}

	ASSERT_OK(pthread_create(thread, &attr, fn, NULL));
	ASSERT_OK(pthread_attr_destroy(&attr));
}


//-----------------------------------------------------------------------------

static void *writer(void *arg __attribute__((unused)))
{
	uint64_t value = STORE_VALUE;

	writer_ran_on = sched_getcpu();

	while(atomic_load_explicit(&running, memory_order_relaxed)) {
		data.value = value;
		value = ~value;
	}

	return 0;

}

static void *reader(void *arg __attribute__((unused)))
{
	uint64_t value, loops, misses;

	reader_ran_on = sched_getcpu();

	loops  = 0;
	misses = 0;
	while(atomic_load_explicit(&running, memory_order_relaxed)) {
		loops++;

		value = data.value;
		if (value != STORE_VALUE && value != ~STORE_VALUE)
			misses++;
	}

	// update global counters
	reader_misses = misses;
	reader_loops  = loops;

	return 0;
}


//-----------------------------------------------------------------------------

int main()
{
	void *res;

	// validate struct alignment
	ASSERT_OK((((size_t)&data) & (CACHE_LINE_SIZE - 1)));

	// init shared data
	data.value = STORE_VALUE;

	// init running state
	atomic_store_explicit(&running, true, memory_order_relaxed);

	// create threads
	create_thread(&thread1, &writer, WRITER_CPU);
	create_thread(&thread2, &reader, READER_CPU);

	// sleep seconds, than stop the threads
	sleep(DURATION);
	atomic_store_explicit(&running, false, memory_order_relaxed);

	// join threads
	ASSERT_OK(pthread_join(thread1, &res));
	ASSERT_OK(pthread_join(thread2, &res));

	// with pinning this confirms the placement; without it, it only shows
	// where each thread started (the scheduler may have moved it later)
	printf("Writer on CPU %d, reader on CPU %d\n", writer_ran_on, reader_ran_on);
	printf("Found %lu misses in %lu loops\n", reader_misses, reader_loops);

	return EXIT_SUCCESS;
}
