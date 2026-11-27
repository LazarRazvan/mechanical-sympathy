# mechanical-sympathy

Small, self-contained experiments in writing code that works *with* the
hardware instead of against it: memory ordering and data races, compiler
optimizations, caches, and SIMD.

> *Mechanical sympathy* is racing driver Jackie Stewart's phrase for
> understanding a machine well enough to get the best out of it. Martin
> Thompson brought it to software: you don't need to be a hardware engineer,
> but you do need to know how the hardware behaves.

Each experiment starts from a question ("can this load be reordered before
that store?", "why didn't this loop vectorize?"), predicts the answer, then
measures it and explains the result.


## Layout

The repository is organized by topic. Directories are added as experiments
are written.

| Directory | Topic |
|---|---|
| `memory-ordering/` | Hardware and compiler reordering, acquire/release, fences, data races, lock-free patterns |
| `compiler/` | What the optimizer does and doesn't do: inlining, aliasing, undefined behaviour, auto-vectorization reports |
| `cache/` | Cache lines, false sharing, prefetching, data layout (AoS vs SoA) |
| `simd/` | Intrinsics vs auto-vectorization, alignment, measuring the speedup |

Each experiment lives in its own directory with its source, a `Makefile`, and
a `README.md`.


## Experiment format

Every experiment `README.md` follows the same structure:

1. **Question:** what the experiment is trying to find out.
2. **Hypothesis:** the expected result, written down *before* running it.
3. **Setup:** the code, compiler and version, flags, CPU model, and OS.
4. **Result:** numbers, a disassembly excerpt, or both.
5. **Explanation:** why it behaved that way, and whether the hypothesis held.

Results depend on the compiler version and the CPU, so the setup section is
not optional. The same experiment can behave differently on x86 and ARM, and
those differences are often the most interesting part.


## Building and running

Experiments are written in C (C11 or later) and built with GCC or Clang on
Linux:

```sh
cd <topic>/<experiment>
make
make run
```

Useful tools for inspecting results:

- `objdump -d` / `gcc -S`, or [Compiler Explorer](https://godbolt.org), to read the generated assembly
- `perf stat` / `perf record` for hardware counters and profiles
- `-fsanitize=thread` (ThreadSanitizer) for data races
- `-fopt-info-vec` (GCC) / `-Rpass=loop-vectorize` (Clang) for vectorization reports


## Roadmap

1. **Memory ordering**, following [Jeff Preshing's blog](https://preshing.com):
   catching memory reordering in the act, acquire/release semantics,
   compiler barriers vs CPU fences.
2. **Compiler optimizations:** reading the optimizer's output, aliasing and
   `restrict`, how undefined behaviour changes generated code.
3. **Caches:** false sharing, access patterns, data layout.
4. **SIMD:** auto-vectorization first, then intrinsics.


## References

- Jeff Preshing, [preshing.com](https://preshing.com): memory ordering and lock-free programming
- Martin Thompson, [Mechanical Sympathy blog](https://mechanical-sympathy.blogspot.com)
- Paul E. McKenney, *Is Parallel Programming Hard, And, If So, What Can You Do About It?*
- Ulrich Drepper, *What Every Programmer Should Know About Memory*
- Agner Fog, [optimization manuals](https://www.agner.org/optimize/)


## License

[MIT](LICENSE)
