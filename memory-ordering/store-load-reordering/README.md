# Store/load reordering

Catching x86 reordering a store with a later load, in the act. Based on Jeff
Preshing's [Memory Reordering Caught in the Act](https://preshing.com/20120515/memory-reordering-caught-in-the-act/).


## Question

Two threads each store `1` to their own variable, then load the other
thread's variable:

| Thread 1 | Thread 2 |
|---|---|
| `thread1_store = 1;` | `thread2_store = 1;` |
| `thread1_load = thread2_store;` | `thread2_load = thread1_store;` |

If each thread runs its store before its load, at least one load must see
`1`. Can both loads see `0`? And if they can, is it the compiler or the CPU
reordering them, and which barrier stops it?

Why both-zero needs a reordering: `thread1_load == 0` means thread 1's load ran
before thread 2's store, and `thread2_load == 0` means thread 2's load ran
before thread 1's store. With each store before its own load, that gives
S1 → L1 → S2 → L2 → S1, which is a cycle. So every both-zero result is a
reordering.

The other three outcomes (`0/1`, `1/0`, `1/1`) are normal interleavings, so
the check must be `&&`, not `||`.


## Hypothesis

_Write down what you expect before reading the results._

- No barrier, `-O0`:
- No barrier, `-O2`:
- Compiler barrier:
- `mfence`:
- Random delay (`DELAY=1`) compared with no delay:


## Setup

| | |
|---|---|
| CPU | 13th Gen Intel Core i7-1355U (2 P-cores with Hyper-Threading, 8 E-cores; 12 logical CPUs) |
| OS | Fedora Linux 40, kernel 6.14.5 |
| Compiler | GCC 14.1.1, `-Wall -Wextra -g -pthread` |
| Variables | Each of the four shared `int`s on its own 64-byte cache line |
| Threads | Not pinned: the OS chooses the cores |

Each iteration, `main` resets both stores to `0`, releases both threads with
semaphores, waits for both to finish, and checks for `thread1_load == 0 &&
thread2_load == 0`. The semaphores order each thread with `main` only; the
two threads race freely with each other, which is the point of the
experiment.


## Running

```sh
make run                          # no barrier, -O0, 10 seconds
make run OPT=-O2 BARRIER=compiler
make run BARRIER=cpu DURATION=30
make run DELAY=1 DELAY_MOD=16     # random delay before the store
make asm OPT=-O2                  # inspect thread1_main's code
make matrix                       # every BARRIER x OPT combination
```

Each configuration builds its own binary in `build/`, e.g.
`build/store_load_reordering-cpu-O2`.


## Result

`make matrix`, 10 seconds per configuration, no random delay:

| Barrier | `-O0` | `-O2` |
|---|---|---|
| None | 10,234 | 13,848 |
| Compiler (`asm volatile("" ::: "memory")`) | 12,748 | 7,932 |
| CPU (`mfence`) | **0** | **0** |

Counts are reorderings per 10 seconds, not per iteration, and vary between
runs; compare orders of magnitude, not exact values.

Generated code of `thread1_main` at `-O2` (`make asm OPT=-O2`):

```
# no barrier: the compiler moved the load above the store
mov    0x2de8(%rip),%eax        # load  thread2_store
movl   $0x1,0x2e19(%rip)        # store thread1_store
mov    %eax,0x2e93(%rip)        # store thread1_load

# BARRIER=compiler: source order restored
movl   $0x1,0x2e24(%rip)        # store thread1_store
mov    0x2dde(%rip),%eax        # load  thread2_store

# BARRIER=cpu: source order plus mfence
movl   $0x1,0x2e24(%rip)        # store thread1_store
mfence
mov    0x2ddb(%rip),%eax        # load  thread2_store
```

Random delay (`make run DELAY=1`, compare with the `None` row):

| `DELAY_MOD` | `-O0` |
|---|---|
| 4 | |
| 8 | |
| 16 | |
| 64 | |


## Explanation

**There are two independent sources of reordering.**

- **The compiler.** At `-O2`, GCC moved the load above the store (see the
  disassembly). The two variables are unrelated as far as the compiler can
  tell, and plain `int`s accessed by two threads are a data race, which C11
  makes undefined behaviour, so this is allowed. At `-O0` the code keeps
  source order.
- **The CPU's store buffer.** A store first goes into the core's private
  store buffer and only reaches the cache, where other cores can see it, a
  few nanoseconds later. The core does not wait: its next load runs
  immediately and reads from the cache. If both threads do this at the same
  time, both loads read `0` while both stores are still in their buffers.
  Caches themselves are coherent (MESI), so they are not the cause. This
  store-then-load case is the only reordering x86 allows.

**What each barrier stops.**

- The compiler barrier only stops the compiler: at `-O2` the code is back in
  source order, but the reorderings continue, because the store buffer is
  unaffected. At `-O0` it changes nothing, since there was no compiler
  reordering to stop.
- `mfence` makes the core wait until its store buffer has drained before any
  later load runs. Each store is then visible before the load after it. Of
  the two stores, the one that became visible second belongs to a thread
  whose load ran after both stores, so that load sees `1`. Both-zero becomes
  impossible: 0 in every run. The `"memory"` clobber on the `asm` also makes
  it a compiler barrier, so it covers both sources.

In C11 terms, `memory_order_seq_cst` on x86 compiles to `mov` + `mfence` (or
`xchg`), while acquire and release compile to plain `mov`: they don't stop
store-then-load reordering, so they are not enough for this pattern.
