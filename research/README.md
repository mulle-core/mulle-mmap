# research

Not tests, and not built by anything here. A test whose output cannot be
compared against a golden is still a test: it belongs in the suite and prints to
`stderr` so a reader can see the numbers. What separates this directory is the
subject — a question whose answer is about the platform rather than about this
code, that does not change when the code does, and that nobody needs re-run on
every craft. Reading the documentation did not settle it, so it was answered by
running something once, and kept so the next person to doubt the answer does not
have to redo the experiment.

## `mapview-alignment-probe.c` — which numbers do the mapping rules answer to?

`mulle_mmap_get_system_pagesize()` used to return `dwAllocationGranularity`
(65536), so a *size* request was escalated to 64 KiB because of a rule that has
nothing to do with sizes. `GetLastError()` 1132 is `ERROR_INVALID_PARAMETER`,
and its text names the two arguments it is about — *"The base address **or** the
file offset specified does not have the proper alignment."* The size is not in
that sentence. This measures each of `MapViewOfFile`'s three arguments on its
own, and what freeing an interior address does:

    cc=/opt/mulle-clang-project-windows/latest/bin/x86_64-w64-mingw32-clang
    $cc -std=gnu11 -o mapview-alignment-probe.exe mapview-alignment-probe.c
    wine mapview-alignment-probe.exe

(It is a Windows program and writes a scratch `probe.dat` in the directory it
runs in, which is not part of this record.)

Measured under wine, which follows the documented rules:

| argument | tried | result |
|---|---|---|
| `dwNumberOfBytesToMap` (size) | 4096 | **ok**, `VirtualQuery` reports a 4096 byte region |
| `dwFileOffsetLow/High` | 0 | ok |
| `dwFileOffsetLow/High` | 4096 | NULL, err **1132** |
| `MapViewOfFileEx` desired base | first view + 4096 | NULL, err 1132 |
| `MapViewOfFileEx` desired base | first view + 65536 | ok, base % 65536 = 0 |
| `MapViewOfFileEx` desired base | first view + 4096 + 3 | NULL, err 1132 |

    dwPageSize=4096  dwAllocationGranularity=65536

So `SYSTEM_INFO` carries two numbers and they answer different questions:

| number | value | what it governs |
|---|---|---|
| `dwPageSize` | 4096 | the page: commit and protection unit, and what a mapping **size** rounds to |
| `dwAllocationGranularity` | 65536 | the unit reserved *address space* is handed out in, and the **offset** and **base address** of a view |

**A 4 KiB mapping is legal** — nothing is inflated — and a 64 KiB one is not
required by any of these rules. Escalating a size to the granularity buys
nothing; the granularity is what the offset and the base address need, and
`pagealign_offset()` is its user. The base address rule is one a caller can
break by hand: a hand-picked `preferred` address that is not granularity-aligned
fails with 1132. Everything a caller gets from `MapViewOfFile` already sits on a
granularity boundary (every view above reports `base % 65536 == 0`), which is why
a child re-attaching at the monitor's address is legal by construction.

### The other half: freeing an interior address

`mulle_mmap_free_pages( p, size)` is `UnmapViewOfFile( p)` plus
`VirtualFree( p, 0, MEM_RELEASE)` on Windows, and **neither takes `size`** — so
what a partial free of an interior address does is the platform's business:

| `VirtualAlloc( 3 units)`, free the middle of unit 1 | result |
|---|---|
| unit 4096, interior = base + 2048 | `VirtualFree` = 1 (ok) and the **whole reservation went** (`MEM_FREE`) |
| unit 65536, interior = base + 32768 | `VirtualFree` = 0, err 487 (`ERROR_INVALID_ADDRESS`), region still ours |

`MEM_RELEASE` wants the *base* of a reservation, so an address that is not page
aligned is rounded **down** to one — base + 2048 becomes base, and the release is
the whole three units. That is why `test/60_memory_management/test_partial_unmap`
and `test_edge_cases` answer differently on Windows than on POSIX, and it is a
property of the Windows free path rather than of the page size: it was true
before this split and it is still true after it.

`UnmapViewOfFile` of an interior address fails in both cases (err 487), which is
the honest answer for a mapping-shaped address.

## `mmap-hint-probe.c` — is an address without `MAP_FIXED` really a preference?

    cc -O1 -o mmap-hint-probe mmap-hint-probe.c && ./mmap-hint-probe

Run on Linux x86_64 and on macOS 15.7.9 x86_64, the same answer twice:

| asked for | result |
|---|---|
| an address that is free | honoured |
| an address that is occupied | elsewhere, and what was there is **intact** |

So no `MAP_FIXED` is needed to get the address the parent used, and none is
needed to avoid taking someone else's: the hint gives the property the feature
wants and refuses the one it must not have.

## The preferred address is a hint, and `MAP_FIXED` was the wrong tool for it

`mulle_mmap_map_shared_memory()` is named for a preference, but on POSIX it
passed `MAP_FIXED` whenever an address was given, which turns that preference
into a demand: the address is forced *even when something is already mapped
there*, and what was there is discarded silently. mmap() has the better tool
built in -- an `addr` without `MAP_FIXED` is a hint, tried first and abandoned
when it cannot be had. Measured on Linux, same requests as
`test/80_semantics/test_map_shared_memory.c`:

| requested | with `MAP_FIXED` | as a hint |
|---|---|---|
| an aligned, free address | granted | granted |
| that address + 1 byte | `NULL`, `EINVAL` | another address (the kernel rounds the hint down) |
| page aligned inside a free slot | granted | granted (`granularity == pagesize` here) |
| aligned, already mapped | **granted, and the mapping that was there is gone** | another address, the mapping that was there **untouched** |

A hint alone would mean the mapping lands at an address nobody asked for, which
is worthless to the region's pointers -- so the hint is paired with the check
that it was honoured: a mapping that is not at the address asked for is given
back with `munmap()` and the call reports failure. `mulle_mmap_map_shared_memory()`
therefore answers with the address or with NULL, on both platforms, and the
hint is what makes that answer possible without ever discarding a mapping that
is in the way.

Windows refuses a misaligned address where Linux rounds it down, and Windows
refuses a page-aligned address that is not granularity-aligned where POSIX
cannot tell the two apart -- those are the only answers left that are the
platform's own business, and the test's two goldens differ exactly there.

`mulle-mmapallocator`'s attach is the caller this contract was shaped for: a
mspace that is not at the address it was built at is worthless, so the NULL is
what it needs, and its `seg.base` check stays behind it to catch a stale or
zeroed out region.

## A size larger than the region is the same hazard, one dimension over

Measured with cases 6 and 7 of the same test (the mapping is not read, there
being nothing to read past the object):

| requested of a one-granularity region | POSIX | Windows |
|---|---|---|
| a size smaller than the region | the requested address | the requested address |
| **a size larger than the region** | **the requested address** -- `mmap()` accepts it, and the first touch past the end of the object raises `SIGBUS` | **NULL** -- a view cannot be longer than the section |

So the address being right is not enough: a caller who computes the size wrong
gets a mapping that looks fine and faults later on POSIX, and a clean refusal on
Windows. Nothing in this tree passes a size other than the one the region was
created with (mulle-mmapallocator's attach uses the capacity it was given), so
this is latent rather than live, and it is recorded here rather than papered
over: POSIX could refuse it too, with one `fstat()` of the handle.
