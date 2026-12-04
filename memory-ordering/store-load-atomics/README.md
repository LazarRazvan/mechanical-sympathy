# Store/load reordering with C11 atomics

The [store/load reordering](../store-load-reordering/) experiment again, but
with C11 `<stdatomic.h>` in place of plain `int`s and hand-written barriers.
The ordering now comes from the `memory_order` argument of each store and
load.


## Question

Two threads each store `1` to their own atomic variable, then load the other
thread's variable:

| Thread 1 | Thread 2 |
|---|---|
| `atomic_store_explicit(&thread1_store, 1, STORE_ORDER);` | `atomic_store_explicit(&thread2_store, 1, STORE_ORDER);` |
| `thread1_load = atomic_load_explicit(&thread2_store, LOAD_ORDER);` | `thread2_load = atomic_load_explicit(&thread1_store, LOAD_ORDER);` |

Can both loads still see `0`, and which memory order stops it? The previous
experiment ended with a prediction: on x86, release/acquire compiles to a
plain `mov` and does not stop a store being reordered with a later load, while
`seq_cst` does. This experiment tests that prediction.

As before, both loads seeing `0` would need S1 → L1 → S2 → L2 → S1, which is
a cycle, so every such result is a reordering.

Using atomics also removes the data race. In the plain-`int` version the race
was undefined behaviour; here every outcome is defined by the C11 memory
model, and the question becomes which outcomes each memory order allows.


## Hypothesis

_Write down what you expect before reading the results._

- `relaxed`:
- `acq_rel` (release store, acquire load):
- `seq_cst`:
- `-O0` compared with `-O2`:


## Setup

| | |
|---|---|
| CPU | 13th Gen Intel Core i7-1355U (2 P-cores with Hyper-Threading, 8 E-cores; 12 logical CPUs) |
| OS | Fedora Linux 40, kernel 6.14.5 |
| Compiler | GCC 14.1.1, `-Wall -Wextra -Werror=invalid-memory-model -g -pthread` |
| Variables | Each of the four shared `atomic_int`s on its own 64-byte cache line |
| Threads | Not pinned: the OS chooses the cores |

`ORDER` picks the store and load orders together:

| `ORDER` | Store | Load |
|---|---|---|
| `relaxed` | `memory_order_relaxed` | `memory_order_relaxed` |
| `acq_rel` | `memory_order_release` | `memory_order_acquire` |
| `seq_cst` | `memory_order_seq_cst` | `memory_order_seq_cst` |

A store cannot be acquire and a load cannot be release. GCC only warns about
those and then compiles them as `seq_cst`, which would silently change the
experiment, so the Makefile turns that warning into an error.

The harness is the same as before: each iteration, `main` resets both stores
to `0`, releases both threads with semaphores, waits for both to finish, and
checks for `thread1_load == 0 && thread2_load == 0`.


## Running

```sh
make run                          # relaxed, -O0, 10 seconds
make run OPT=-O2 ORDER=acq_rel
make run ORDER=seq_cst DURATION=30
make run DELAY=1 DELAY_MOD=16     # random delay before the store
make asm OPT=-O2 ORDER=seq_cst    # inspect thread1_main's code
make matrix                       # every ORDER x OPT combination
```

Each configuration builds its own binary in `build/`, e.g.
`build/store_load_atomics-seq_cst-O2`.


## Result

`make matrix`, 10 seconds per configuration, no random delay:

| `ORDER` | `-O0` | `-O2` |
|---|---|---|
| `relaxed` | 5,554 | 4,660 |
| `acq_rel` | 6,068 | 7,865 |
| `seq_cst` | **0** | **0** |

Counts are reorderings per 10 seconds, not per iteration, and vary between
runs; compare orders of magnitude, not exact values.

Generated code of `thread1_main` at `-O2` (`make asm OPT=-O2 ORDER=...`),
store and load only:

```
# ORDER=relaxed and ORDER=acq_rel: identical code
movl   $0x1,0x2c96(%rip)        # store thread1_store
mov    0x2c50(%rip),%eax        # load  thread2_store

# ORDER=seq_cst: the store becomes xchg
xchg   %eax,0x2c98(%rip)        # store thread1_store
mov    0x2c52(%rip),%eax        # load  thread2_store
```

`thread1_load` is also an `atomic_int`, so the plain assignment
`thread1_load = ...` is a `seq_cst` store, and every configuration has an
extra `xchg` to `thread1_load` after the load. It comes after the load, so it
does not affect the store/load ordering being measured.


## Explanation

**Acquire and release each block reordering in one direction only.** A
release store keeps earlier accesses before it; an acquire load keeps later
accesses after it. Neither stops a store from being reordered with a load
that *follows* it, which is exactly this pattern. Acquire/release is meant
for message passing: it only orders anything when the acquire load reads the
value the release store wrote. When both loads read `0`, that never
happened, so C11 allows both-zero.

**`seq_cst` adds one global order** of all `seq_cst` operations that every
thread agrees on and that respects program order. Whichever load comes last
in that order comes after both stores, so it must read `1`.

**On x86 (TSO), the only reordering other cores can see is store→load**,
through the store buffer. Every plain `mov` already has acquire/release
semantics, so `relaxed` and `acq_rel` compile to the same code and give the
same results. `seq_cst` must forbid store→load, so GCC turns the store into
`xchg`, which is implicitly `lock`ed and drains the store buffer like
`mfence`.

GCC did not move the load above the store at `-O2`, even for `relaxed`,
unlike the plain-`int` version. C11 would allow it; don't rely on it.

**Other architectures** (ARM, RISC-V, POWER) may reorder all four
load/store pairs, so there `relaxed` really is weaker than `acq_rel`. For
this pattern, `acq_rel` is still not enough in C11, and `seq_cst` (or an
`atomic_thread_fence(memory_order_seq_cst)` between the store and the load)
is the fix everywhere.
