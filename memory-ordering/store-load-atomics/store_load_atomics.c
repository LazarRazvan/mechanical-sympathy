/**
 * Store/load reordering with C11 atomics.
 * Copyright (C) 2026 Lazar Razvan.
 *
 * Same experiment as ../store-load-reordering, but the shared variables are
 * C11 atomics and the ordering comes from the memory_order argument instead
 * of hand-written barriers. Two threads each store 1 to their own variable,
 * then load the other thread's variable; if both loads see 0, the store and
 * the load were reordered.
 *
 * https://preshing.com/20120515/memory-reordering-caught-in-the-act/
 *
 * Build options:
 *	-DSTORE_ORDER=<order>	: memory_order_{relaxed,release,seq_cst} (required)
 *	-DLOAD_ORDER=<order>	: memory_order_{relaxed,acquire,seq_cst} (required)
 *	-DRANDOM_DELAY		: random delay before the store
 *	-DDELAY_MOD=<n>		: average delay length (default 8)
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <assert.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>


//-----------------------------------------------------------------------------

#ifndef STORE_ORDER
#error "build with -DSTORE_ORDER=memory_order_relaxed"
#error "build with -DSTORE_ORDER=memory_order_release"
#error "build with -DSTORE_ORDER=memory_order_seq_cst"
#endif

#ifndef LOAD_ORDER
#error "build with -DLOAD_ORDER=memory_order_relaxed"
#error "build with -DLOAD_ORDER=memory_order_acquire"
#error "build with -DLOAD_ORDER=memory_order_seq_cst"
#endif


//-----------------------------------------------------------------------------

#define ASSERT_OK(call)									\
	do {												\
		int rc __attribute__((unused)) = (call);		\
		assert(rc == 0);								\
	} while (0)


//-----------------------------------------------------------------------------

// Random delay before the store, enabled with -DRANDOM_DELAY. Each thread
// spins until a random number is divisible by DELAY_MOD (on average DELAY_MOD
// iterations), so the threads line up differently on every iteration and
// their store/load sequences overlap more often.
#ifndef DELAY_MOD
#define DELAY_MOD	8
#endif

// Per-thread pseudo-random generator. Not rand(): glibc's rand() takes a
// lock, which would make the threads synchronize with each other.
static inline uint32_t xorshift32(uint32_t *state)
{
	uint32_t x = *state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;

	return *state = x;
}

static inline void random_delay(uint32_t *seed)
{
#ifdef RANDOM_DELAY
	while (xorshift32(seed) % DELAY_MOD != 0)
		;
#else
	(void)seed;
#endif
}


//-----------------------------------------------------------------------------

// thread ids
pthread_t thread1;
pthread_t thread2;

// semaphores
sem_t sem1_s;
sem_t sem1_e;
sem_t sem2_s;
sem_t sem2_e;

// value (use different cache lines)
atomic_int thread1_load __attribute__((aligned(64)));
atomic_int thread2_load __attribute__((aligned(64)));
atomic_int thread1_store __attribute__((aligned(64)));
atomic_int thread2_store __attribute__((aligned(64)));


//-----------------------------------------------------------------------------

static void *thread1_main(void *arg __attribute__((unused)))
{
	// own seed, kept across iterations (must be non-zero)
	uint32_t seed = 1;

	for (;;) {
		// wait for main loop iteration
		ASSERT_OK(sem_wait(&sem1_s));

		random_delay(&seed);

		// store
		atomic_store_explicit(&thread1_store, 1, STORE_ORDER);
		// load
		thread1_load = atomic_load_explicit(&thread2_store, LOAD_ORDER);

		// signal finish
		ASSERT_OK(sem_post(&sem1_e));
	}

	return 0;

}

static void *thread2_main(void *arg __attribute__((unused)))
{
	// own seed, kept across iterations (must be non-zero)
	uint32_t seed = 2;

	for (;;) {
		// wait for main loop iteration
		ASSERT_OK(sem_wait(&sem2_s));

		random_delay(&seed);

		// store
		atomic_store_explicit(&thread2_store, 1, STORE_ORDER);
		// load
		thread2_load = atomic_load_explicit(&thread1_store, LOAD_ORDER);

		// signal finish
		ASSERT_OK(sem_post(&sem2_e));
	}

	return 0;
}


//-----------------------------------------------------------------------------

int main()
{
	void *res;
	int iteration;

	// init
	ASSERT_OK(sem_init(&sem1_s, 0, 0));
	ASSERT_OK(sem_init(&sem2_s, 0, 0));
	ASSERT_OK(sem_init(&sem1_e, 0, 0));
	ASSERT_OK(sem_init(&sem2_e, 0, 0));

	// create threads
	ASSERT_OK(pthread_create(&thread1, NULL, &thread1_main, NULL));
	ASSERT_OK(pthread_create(&thread2, NULL, &thread2_main, NULL));

	// endless loop
	for (iteration = 1;; iteration++) {
		// init
		thread1_store = 0;
		thread2_store = 0;

		// signal threads
		ASSERT_OK(sem_post(&sem1_s));
		ASSERT_OK(sem_post(&sem2_s));

		// wait for finish
		ASSERT_OK(sem_wait(&sem1_e));
		ASSERT_OK(sem_wait(&sem2_e));

		// check reordering
		if (thread1_load == 0 && thread2_load == 0)
			printf("Reordering iteration %d\n", iteration);
	}

	// join threads
	ASSERT_OK(pthread_join(thread1, &res));
	ASSERT_OK(pthread_join(thread2, &res));

	return EXIT_SUCCESS;
}
