# Unaligned atomicity

Is a plain 64-bit load or store atomic on x86 when the value is not aligned?
And does it matter whether the value crosses a cache line, and which cores
the threads run on?


## Question

A writer thread keeps storing two values into the same `uint64_t`; a reader
thread keeps loading it:

| Writer | Reader |
|---|---|
| `data.value = A;` | `value = data.value;` |
| `data.value = ~A;` | `if (value != A && value != ~A) torn++;` |

with `A = 0x1111111122222222`, so every byte of `A` differs from the same
byte of `~A = 0xEEEEEEEEDDDDDDDD`. If a load or a store is not atomic, the
reader can see part of one value and part of the other, e.g.
`0x11111111DDDDDDDD`: a *torn* read.

The value is placed at a chosen byte offset from the start of a 64-byte cache
line, so the access is either aligned or not, and either inside one line or
split across two.

The Intel SDM (Vol. 3A, §9.1.1 "Guaranteed Atomic Operations") guarantees
atomicity for aligned 16/32/64-bit accesses and, on P6 and later, for
unaligned ones to cached memory **if they fit within one cache line**. Nothing
is guaranteed for an access that crosses a line. This experiment checks what
happens on either side of that boundary.


## Setup

| | |
|---|---|
| CPU | 13th Gen Intel Core i7-1355U (2 P-cores with Hyper-Threading, 8 E-cores; 12 logical CPUs) |
| OS | Fedora Linux 44, kernel 6.19.10 |
| Compiler | GCC 16.0.1, `-Wall -Wextra -g -pthread -O2` |
| Variable | `uint64_t` at byte `OFFSET` of a `packed, aligned(64)` struct, accessed as a `volatile` member |
| Threads | Pinned with `pthread_attr_setaffinity_np`, one writer and one reader |
| Duration | 10 seconds per configuration |

The value lives in a packed struct aligned to 64 bytes, with `OFFSET` bytes
of padding before it. `_Static_assert`s check that the struct is 64-byte
aligned and the value is at exactly `OFFSET`. Accessing it through the struct
member (not a cast `uint64_t *`) keeps the program free of misaligned-pointer
undefined behaviour: GCC knows the field is misaligned and emits the right
access for the target, which on x86 is a single 8-byte `mov`.

| `OFFSET` | Bytes | Aligned | Cache lines |
|---|---|---|---|
| 0 | 0–7 | yes | 1 |
| 4 | 4–11 | no | 1 |
| 56 | 56–63 | yes | 1 |
| 60 | 60–67 | no | **2** |

The CPU pairs come from `lscpu -e` (`/sys/devices/cpu_core/cpus` = 0–3,
`/sys/devices/cpu_atom/cpus` = 4–11):

| Writer / reader | Placement | First cache they share |
|---|---|---|
| 0 / 1 | Two hyperthreads of one P-core | L1d |
| 0 / 2 | Two P-cores | L3 |
| 4 / 5 | Two E-cores in one cluster | L2 |
| 4 / 8 | Two E-cores in different clusters | L3 |

The writer keeps the next value in a register and only stores to the shared
location; the reader loads it exactly once per iteration into a local and
compares the local. Both loops stop on a relaxed `atomic_bool`. The counters
are local to the reader and published after the loop, so they share no cache
line with anything the loops touch.


## Running

```sh
make run                                   # OFFSET=0, not pinned, 10 seconds
make run OFFSET=60 WRITER_CPU=0 READER_CPU=2
make run OFFSET=60 DURATION=30
make asm OFFSET=60                         # inspect writer and reader
make perf OFFSET=60 WRITER_CPU=0 READER_CPU=2
make matrix                                # every OFFSET x CPU pair
```

Each configuration builds its own binary in `build/`, e.g.
`build/unaligned_atomicity-off60-O2-10s-w0-r2`. The `perf` target uses P-core
(`cpu_core/...`) events by default; for E-cores pass `PERF_EVENTS` with
`cpu_atom/...` events.


## Result

`make matrix`, torn reads / total reads in 10 seconds:

| CPUs | `OFFSET=0` | `OFFSET=4` | `OFFSET=56` | `OFFSET=60` |
|---|---|---|---|---|
| 0 / 1 (same P-core) | 0 / 592 M | 0 / 580 M | 0 / 586 M | **689,961 / 821 M** (841 per million) |
| 0 / 2 (two P-cores) | 0 / 2,338 M | 0 / 713 M | 0 / 2,313 M | **196,138 / 80 M** (2,466 per million) |
| 4 / 5 (E-cores, shared L2) | 0 / 594 M | 0 / 564 M | 0 / 568 M | **27,614,306 / 41 M** (68%) |
| 4 / 8 (E-cores, different L2) | 0 / 732 M | 0 / 1,607 M | 0 / 1,697 M | **7,687,168 / 33 M** (23%) |

Rates vary between runs (earlier 5-second runs gave 750–980 per million on
0/1 and 770–2,230 per million on 0/2); compare orders of magnitude, not exact
values.

Generated code at `-O2` (`make asm OFFSET=60`), the accesses to the value
only:

```
writer:  mov    QWORD PTR [rip+0x2a55],rax        # 40313c <data+0x3c>   one 8-byte store
reader:  mov    rax,QWORD PTR [rip+0x2ab5]        # 40313c <data+0x3c>   one 8-byte load
```

Every offset gets the same single 8-byte `mov` (only the address changes),
and so does `-O0`, so any tearing comes from the CPU, not from the compiler
splitting the access.

`make perf`, P-core events, user space, both threads together, 10 seconds:

| | 0/2, `OFFSET=0` | 0/2, `OFFSET=60` | 0/1, `OFFSET=0` | 0/1, `OFFSET=60` |
|---|---|---|---|---|
| Reads | 1,856 M | 82 M | 592 M | 817 M |
| Cycles | 43.7 G | 43.8 G | 43.8 G | 43.8 G |
| Instructions | 107.5 G | **1.2 G** | 40.8 G | 43.0 G |
| `mem_inst_retired.split_loads` | 2 | 82 M | 2 | 817 M |
| `mem_inst_retired.split_stores` | 2 | 73 M | 2 | **8,493 M** |
| `mem_load_l3_hit_retired.xsnp_fwd` | 22,069 | **57.8 M** | 11 | 31 |
| `machine_clears.memory_ordering` | 88 M | 53 M | 345 M | 164 M |


## Explanation

**Inside one cache line, unaligned accesses were atomic.** Offsets 0, 4 and
56 gave no torn read in about 12.9 billion reads, on every placement. That
matches the SDM guarantee: whether the value is aligned does not matter, as
long as all 8 bytes are in one line. Zero torn reads is consistent with the
guarantee, it does not prove it; and it is an Intel guarantee, not an x86
one (AMD documents a narrower rule).

**Crossing a cache line breaks atomicity, on every placement.** At offset 60
the single `mov` touches two lines, and the core performs it as two accesses,
one per line (`split_loads` and `split_stores` count one per access). Between
the two halves, the other thread can read or write, and the reader sees half
of each value.

**Sharing a core does not help.** CPUs 0 and 1 share the same L1d, so no
cache line ever moves between caches (`xsnp_fwd` ≈ 0), and they still tore
about once per 1,200 reads, at a rate similar to two separate P-cores. The
two halves of a split store are committed to the L1 one after the other, and
the sibling thread runs often enough to load in between.

**The split is cheap; moving two lines between cores is not.** On one core
(0/1), offset 60 costs almost nothing: the instruction count is unchanged and
the writer completes 8.5 billion split stores in 10 seconds. On two cores
(0/2), both threads retire about **90× fewer instructions** in the same number
of cycles, and the reads drop from 234 M/s to 8 M/s. With the value in one
line, a single cache-line transfer serves many in-flight loads (only 22,069
loads in 10 s needed a modified line from the other core) and the writer drains
a burst of stores each time it owns the line. With the value in two lines,
the writer needs both lines in Modified state for one store and the reader
needs both for one load, so the lines ping-pong: about **7 out of every 10
reads** were served by a modified line from the other core. The time spent
waiting for those transfers is also the window in which a read tears.

**E-cores tear far more.** On E-cores, 68% (4/5) and 23% (4/8) of the reads
at offset 60 were torn, and the reader managed only 3–4 M reads/s against
60–73 M/s for offset 0. Each read waits for two slow line transfers, which
leaves a long gap between the two halves. Why the pair sharing an L2 tears
more than the pair that does not is not explained by these numbers; a likely
reason is that faster transfers through the shared L2 let the writer change
the value more often inside each read's window.

**Same core, aligned data: the slowest reader.** At offset 0, the 0/1 reader
is slower than the 0/2 one. Hyperthreads share one pipeline, and every store
of the writer lands in the L1 the reader is loading from, so the reader's
speculative loads are discarded far more often (`machine_clears.memory_ordering`:
345 M against 88 M): x86 must make loads appear in order, so when a line is
written after a load has read it but before the load retires, the core
flushes the pipeline and re-executes.

**In C, none of this is the language's guarantee.** A plain `uint64_t`
written by one thread and read by another is a data race, which is undefined
behaviour; a misaligned `uint64_t *` is undefined behaviour too. C11
`_Atomic` types are always naturally aligned, which is part of how they get
their atomicity. On other architectures the rules differ: AArch64 and
RISC-V allow some unaligned plain accesses without any atomicity guarantee,
and raise an alignment fault (SIGBUS) for unaligned atomic instructions; on
x86, an unaligned `lock`ed instruction across a line is still atomic but locks
the bus (a *split lock*), which Linux can report or punish with
`split_lock_detect`.
