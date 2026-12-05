# VFS performance investigation

Recorded 2026-12-04. No VFS optimization is justified by the measurements below.

An existing statically linked benchmark was built with MinGW GCC, C++11,
`-O2 -g`, and no PGO flags. Its recorded source version was `1f0a-dirty`, not
the current tree. Seven runs gave the following median wall times:

| Scenario | Median |
| --- | ---: |
| Single-layer `exists` hit | 172 ns |
| Single-layer acquire and release | 202 ns |
| Three-layer ancestor `exists` hit | 187 ns |
| Three-layer ancestor acquire and release | 211 ns |
| Single-layer compile with imports | 329 us |
| Three-layer ancestor compile with imports | 348 us |

These are scenario comparisons, not before-and-after results. Compile timing
ranges overlap. The benchmark uses tiny resident files and fresh compilers;
it does not measure cold I/O, large files, worker scaling, page faults or
memory mapping. No Visual Studio VFS profiler trace was collected.

The parser currently copies an acquired VFS view into terminated source storage.
That observation alone does not establish copying as a bottleneck, and mapping
would not by itself remove this copy. Before considering a mapped loader,
profile a current-source non-PGO workload and compare ordinary reads with
mapping using cold and warm caches, one and 24 workers, startup, throughput,
allocations, page faults and private/shared memory. Preserve VFS ownership,
pinning, release and platform portability contracts in any subsequent design.
