## 1.2.0








feature: add allocation granularity query and harden shared memory mapping

* add `mulle_mmap_get_allocation_granularity()` for the alignment a mapping offset must keep: 65536 on Windows, page size on POSIX, distinct from the page size
* Windows mappings now honor the requested size instead of rounding every region up to 64 KiB
* add `mulle_mmap_file_close()` to release a handle from `mulle_mmap_file_open` without mapping it
* `mulle_mmap_map_shared_memory()` no longer falls back to an arbitrary address: a preferred address that cannot be honored (occupied or misaligned) returns NULL, and it never replaces an existing mapping `(MAP_FIXED` removed)
* fix file descriptor leak when mapping a file range fails


## 1.1.0


feature: add Android support for shared memory allocation

* shared memory allocation now works on Android by calling the Linux `shm_open/shm_unlink` syscalls directly
* no dependency on `shm_open(3),` which Android's public libc headers do not expose





feature: add public range mapping API and flag-combinable access modes

* new public ``mulle_mmap_map_file_range`` function to map a range of a file
* access modes (`read`, `write`, ``no_unmap`)` now combine as flags, so read-write mappings work correctly
* Windows: close the file-mapping handle on mapping failure and return a consistent error code



* add API documentation link to README
* relocate API TOC to standard path `asset/dox/api/toc/`


### 1.0.1

Various small improvements
