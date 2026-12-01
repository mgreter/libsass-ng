## Custom memory allocator

LibSass comes with a custom memory allocator to improve performance.
First included in LibSass 3.6 and enabled by `SASS_CUSTOM_ALLOCATOR` in
`settings.hpp` on supported compilers.

### Container coverage

Compilation-local containers use the allocator through `sass::vector`,
`sass::deque`, the string/stream aliases, and the allocator-aware aliases in
`containers.hpp`. This includes permutation state, selector indexes, module
traversal bookkeeping, and source-map source-index remapping. The standard
container aliases preserve their original hash, equality and ordering functions;
only allocation changes. They use the standard allocator when
`SASS_CUSTOM_ALLOCATOR` is disabled.

Allocator-internal bookkeeping must keep using the standard allocator to avoid
allocating recursively through the pool. Deferred-deletion queues and existing
standard-allocated static lookup tables also keep their storage unchanged rather
than adding pooled allocations during thread-local or static teardown.

The immutable unit-compatibility lookup shares one set per unit category rather
than copying a whole set for every unit. Its entries are non-owning pointers to
sets defined earlier in the same translation unit, so the sets outlive the lookup.
Both the lookup and these sets retain standard-allocated storage.

Run the focused selector-index and permutation allocation regression with:

```bash
make -C libsass/test test_allocator_containers
```

### Owning and borrowed text

`sass::string` remains the owning, allocator-aware string for AST values, stored
keys, caches and deferred callbacks. `sass::string_view` in `shim/string_view.hpp`
uses string-view-lite 1.8.2's nonstd implementation in every language mode,
including C++11. It borrows bytes, need not be NUL-terminated, and must not outlive
or survive mutation of its backing storage.

Read-only emitter, scanner and string-classification paths accept views.
Path normalization borrows segments only while its canonical input is unchanged.
`unvendorView()` returns a borrowed suffix; `unvendor()` still returns owned text.
Emitter calls consume views synchronously and copy input that aliases their
mutable output buffer before flushing or growing it.

Environment keys retain ownership of their original spelling. They allocate a
second normalized spelling only when underscores require replacement; otherwise
`norm()` references the original. No self-referential view is stored, so copies
and moves preserve ownership independently.

AST source spans retain their source through `SourceDataObj`, but a span alone
does not own decoded identifiers or generated strings. `ADD_CONSTREF` also
generates setters, so blindly changing these fields to views would borrow
constructor temporaries or invalidated storage. Pseudo selectors instead expose
their normalized name as a borrowed suffix of their own owning name, computed
on access rather than cached across copies or mutation. This removes a whole
owning field without depending on original-source spelling. Other owning AST
fields remain unchanged until their producers and mutators support borrowing.
Selector constructors that take ownership accept strings by value and move them
into storage, avoiding another copy of parser-generated names.

Unprefixed module forwarding borrows existing `EnvKey`s for lookup, copying only
when inserting a new owning map entry. Diagnostic labels use views until an
error must be constructed. Class, ID and placeholder parsing append decoded
identifiers directly to a buffer containing their sigil, then move that buffer
into the AST. Parser buffer returns likewise transfer ownership rather than
copying a member string. Absolute paths already present in the file-existence
cache can be queried without constructing another joined path.

Path joins inspect borrowed inputs, trim leading parent segments with views,
and allocate only the final owning result. On Windows, inputs containing
backslashes are normalized into temporary owners first. Import resolution moves
requests and candidate vectors into their final storage and avoids constructing
unused paths. Cached resolution results still return independent owning copies:
recursive imports may rehash the cache before a caller finishes using them.
String-index builtins inspect their owning arguments by reference rather than
copying them for a read-only search.

Source paths use shared immutable, reference-counted snapshots. Interpolation
sources share their parent's paths without copying text, while still owning
their evaluated content. Resolving or filling missing paths creates a new
snapshot for that source only; existing interpolations retain their original
paths. Source IDs remain per-source. Other `SourceData` implementations are
copied into an owning snapshot rather than assumed to have this representation.
Sharing also respects the C-string getters' boundaries: embedded NUL suffixes
are discarded when creating child sources, as before. Path getters continue to
return NUL-terminated text, not unowned views.

`shim/charconv.hpp` provides `sass::atoi(view)` using fast_float 6.1.6 integer
`from_chars`. Unlike C `atoi`, it requires a complete decimal integer, permits
one leading sign, skips no whitespace, and throws `std::invalid_argument` or
`std::out_of_range` on failure. Its current callers parse generated exponents.
Floating `from_chars` speeds up scientific-format round-trip checks during
serialization. Directed rounding, values near double range limits, and multibyte
locale decimal separators retain `strtod`. Source-number parsing still uses `sass_strtod`;
`from_chars` is not a drop-in replacement for its grammar, errno or floating-point
exception behavior. Neither vendored library supplies `to_chars`.
Serialization preserves text output, not incidental floating-exception flags
from the replaced intermediate `strtod` calls.

The headers are pinned and unmodified; licenses are beside them. C++11 builds
are exercised with Linux GCC and Clang, not proof of compatibility with every
historical Windows or Apple toolchain.

```bash
make -C libsass/test test_string_views test_scanner_string
```

### Overview

The allocator is a pool/arena allocator with a free-list on top. The
memory usage pattern of LibSass fits this implementation very well.
Every compilation tends to accumulate memory and only releasing some
items from time to time, but the overall memory consumption will mostly
grow until the compilation is finished. This helps us to keep the
implementation as simple as possible, since we don't need to release
much memory back to the system and can re-use it instead.

### Arenas

Each arena is allocated in a (compile time) fixed size. Every allocation
request is served from the current arena. We basically slice up the
arena into different sized chunks. Arenas are never returned to the
system until the whole compilation is finished.

### Slices

A memory slice is a part of an arena. Once the system requests a sized
memory chunk we check the current arena if there is enough space to
hold it. If not a new arena is allocated. Then we return a pointer
into that arena and mark the space as being used. Each slice also
has a header which is invisible to the requester as it lies before
the pointer address that we returned. This is used for book-keeping.

### Free-lists (or buckets)

Once a memory slice is returned to the allocator it will not be released.
It will instead be put on the free list. We keep a fixed number of free lists,
one for every possible chunk size. Since chunk sizes are memory aligned, we
can get the free-list index (aka `bucket`) very quickly (`size/alignment`).
For further readings see https://en.wikipedia.org/wiki/Free_list.

### Chunk-sizes

Since arenas are of fixed size we need to make sure that only small
enough chunks get served from it. This also helps to keep implementation
simple, as we can statically declare some structures for book-keeping.
Allocations that are too big to be tracked on a free-list will be patched
directly to malloc and free. This is the case when the bucket index would
be bigger than `SassAllocatorBuckets`.

### Thread-safety

This implementation is not thread-safe by design. Making it thread-safe
would certainly be possible, but it would come at a (performance) price.
Also it is not needed given the memory usage pattern of LibSass. Instead
we should make sure that memory pools are local to each thread.

### Implementation obstacles

Since memory allocation is a core part of C++ itself, we get into various
difficult territories. This has specially proven true in regard of static
variable initialization and destruction order. E.g when we have a static
string with custom allocator. It might be that it is initialized before
the thread local memory pool. On the other hand it's also possible that
the memory pool is destroyed before another static string wants to give
back its memory to the pool. I tried hard to work around those issues.
Mainly by only using thead local POD (plain old data) objects.

See https://isocpp.org/wiki/faq/ctors#static-init-order

### Deferred object destruction

Reference-counted objects defer nested deletions into a per-thread queue to
avoid recursive destruction of deeply nested values. On the native TLS path,
the outermost release keeps this queue on its stack with eight inline entries;
larger cascades spill into storage allocated with the standard allocator.
This avoids heap allocation for small cascades without retaining queue storage
past thread-local or static destruction.

### Performance gains

My tests indicate that the custom allocator brings around 15% performance
enhancement for complex cases (I used the bolt-bench to measure it). Once
more get optimized, the custom allocator can bring up to 30% improvement.
This comes at a small cost of a few percent of overall memory usage. This
can be tweaked, but the sweet spot for now seems to be:

```c
// How many buckets should we have for the free-list
// Determines when allocations go directly to malloc/free
// For maximum size of managed items multiply by alignment
#define SassAllocatorBuckets 512

// The size of the memory pool arenas in bytes.
#define SassAllocatorArenaSize (1024 * 256)
```

These can be found in `settings.hpp`.

### Memory overhead

Both settings `SassAllocatorBuckets` and `SassAllocatorArenaSize` need
to be set in relation to each other. Assuming the memory alignment on
the platform is 8 bytes, the maximum chunk size that can be handled
is 4KB (512*8B). If the arena size is too close to this value, you
may leave a lot of RAM unused. Once an arena can't fullfil the current
request, it is put away and a new one is allocated. We don't keep track
of unused space in previous arenas, as it bloats the code and costs
precious cpu time. By setting the values carefully we can avoid the cost
and still provide reasonable memory overhead. In the worst scenario we
loose around 1.5% for the default settings (4K of 256K).

### Further improvements

It is worth to check if we can re-use the space of old arenas somehow without
scarifying to much performance. Additionally we could check free-lists of
bigger chunks sizes to satisfy an allocation request. But both would need
to be checked for performance impact and their actual gain.