# libcx benchmarks

## Array growth

```sh
CXX=clang++ cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-DCX_ASSERT_ENABLED=0
cmake --build build --target bench_array_growth
build/bin/bench_array_growth
```

`bench_array_growth` exercises the array growth calculation and native heap
resize path with variable batches of up to 256 `u64` values. The table
summarizes the 256, 512, and 1024 KiB cutovers on macOS ARM64 with Homebrew
Clang 23.1.6, `-O3` and assertions disabled. Time is the median of five trials
per configuration. Slack is the final allocated extent minus the used bytes
for one fixed-seed run, not process RSS.

| Used bytes | 256 KiB time / slack | 512 KiB time / slack | 1024 KiB time / slack |
| ---: | ---: | ---: | ---: |
| 332,800 | 14.78 µs / 111,616 B | 13.78 µs / 111,616 B | 13.76 µs / 111,616 B |
| 812,000 | 222.20 µs / 56,000 B | 165.85 µs / 76,832 B | 140.50 µs / 76,832 B |
| 1,576,000 | 598.83 µs / 119,304 B | 517.00 µs / 160,000 B | 392.00 µs / 201,664 B |
| 6,361,600 | 3,119.83 µs / 105,424 B | 2,894.33 µs / 260,680 B | 2,799.50 µs / 419,648 B |

The 512 KiB cutover avoids 2–3 resize requests compared with 256 KiB in the
larger cases. A 1 MiB cutover is faster for some workloads but retains more
memory in the two largest cases. The 512 KiB policy is a compromise, not a
universal optimum. The executable reports the 64 and 128 KiB cases too, along
with moved bytes and peak requested extents.

## Strings and formatting

Build the standalone libcx/libc benchmark with:

```sh
CXX=clang++ cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-DCX_ASSERT_ENABLED=0
cmake --build build --target bench_fmt
build/bin/bench_fmt
```

The measurements in this section are historical and predate the header-only
migration and removal of inline string storage. Today every nonempty allocated
format result allocates, and every nonempty fixed-buffer result borrows.

Baseline (`c06a538`), one run on an Apple M1 Pro, macOS ARM64, Homebrew Clang 23.1.6, `-O3`, no LTO,
assertions disabled. Times are nanoseconds per call into a preallocated 4096-byte
buffer. The last row uses an 1800-byte ASCII argument plus an integer and float.
Each short workload ran 200,000 calls; the mixed workload ran 20,000. Inputs
vary across calls, and the return length and first byte contribute to a checksum.
The benchmark also checks the output against libc for 128 inputs per workload.

| Workload | libcx | libc `snprintf` | Odin gb | stb_sprintf |
| --- | ---: | ---: | ---: | ---: |
| Literal and `%%` | 38.5 | 48.2 | 22.7 | 29.2 |
| Two decimal integers | 35.4 | 63.5 | 73.5 | 34.1 |
| Fixed `.3f` | 33.0 | 119.9 | 34.2 | 54.2 |
| Scientific `.6e` | 64.8 | 135.8 | — | 65.6 |
| 1.8 KiB mixed | 239.1 | 237.4 | 800.0 | 516.8 |

All displayed results matched libc on the sampled inputs. gb does not
implement scientific notation, so its timing is omitted. Fixed-decimal inputs
are small positive integers and half-integers to keep the result equivalent:
gb truncates decimal digits, so it is not a substitute for correctly rounded
fixed formatting. The correctness suite separately checks rounding,
subnormals, high precision, and very large exponents.
Libcx validates or repairs UTF input and does not append a NUL; the C
formatters do not validate UTF and do append a NUL. gb reports its final NUL in
the result count; the harness subtracts it. These timings are not general
claims about either formatter.

Construction, `len`, and one subscript together took 1.8–2.4 ns for a short
string and 0.9–1.1 ns for a borrowed long string. Iteration took 0.7–0.8 ns per
ASCII or BMP rune and 1.0–1.2 ns per rune for the mixed-width samples.

| Destination and workload | ns/call | Observed operations |
| --- | ---: | --- |
| Allocated, 15-byte field | 38.9 | No allocator calls |
| Allocated, 16-byte field | 60.2 | One allocation and one free per call |
| Allocated, fragmented ~1800-byte record | 319.9 | One allocation, two resizes, and one free per call |
| Direct `Writer`, short records | 50.0 | 100,000 callbacks for 20,000 records |
| Buffered `Writer`, short records | 49.9 | 244 callbacks for 20,000 records, including final explicit flush |
| Native `Io` to `/dev/null`, short record | 428.0 | One write per call |
| Native `Io` to `/dev/null`, ~1800-byte record | 1324.0 | Three writes per call |

The two resize requests are growth and final extent adjustment. A long native
write drains the prefix, bypasses the file buffer for the large contiguous
field, and drains the suffix.

### Direct-return API comparison

Medians of seven alternating runs on the same M1 Pro/Clang setup. The baseline
was rebuilt from `c06a538` and ran the same padding cases, unwrapping the
previous return value. Checksums matched.

| Workload | `c06a538` ns/call | Direct returns ns/call |
| --- | ---: | ---: |
| Literal and `%%` | 38.8 | 38.5 |
| Two decimal integers | 35.1 | 33.6 |
| Fixed `.3f` | 33.4 | 31.9 |
| Scientific `.6e` | 65.1 | 63.1 |
| 1.8 KiB mixed into a buffer | 233.3 | 234.8 |
| Allocated, 15-byte field | 38.9 | 35.8 |
| Allocated, 16-byte field | 60.5 | 62.6 |
| Allocated, fragmented ~1800-byte record | 309.1 | 251.4 |
| Allocated, 4096-byte padded integer | 575.0 | 155.0 |
| Allocated, 65536-byte padded integer | 7080.0 | 21005.0 |
| Direct `Writer`, short records | 49.7 | 49.0 |
| Buffered `Writer`, short records | 48.5 | 47.3 |
| Native `Io`, short record | 431.8 | 429.2 |
| Native `Io`, ~1800-byte record | 1311.6 | 1314.1 |

The ~1800-byte allocated record now uses one allocation and no resizes. The
15-byte case still makes no allocator calls. Writer callback and native write
counts are unchanged. The optional `snprintf`, gb, and stb comparison was
rerun and matched the same output bytes as before, except for gb's unsupported
scientific notation.

The 64 KiB padding case exposed the trade-off of exact extents. With an early
256-byte staging buffer it took about 153 µs on this heap. Batching 4 KiB cuts
that to 21 µs, but repeated growth can still copy the prefix, unlike geometric
growth. The 4 KiB padding case fits one batch and allocates only once.

### Geometric growth comparison

Nine alternating runs on the same M1 Pro with Clang 23.1.6, `-O3`, no LTO,
and assertions disabled. The same benchmark object was linked against the
`e4788d2` and geometric-growth libraries. The output checksums matched.

| Output | `e4788d2` exact growth | Geometric growth |
| --- | ---: | ---: |
| Inline 15 B | 36.0 ns | 35.9 ns |
| Allocated 16 B | 64.5 ns | 61.2 ns |
| Allocated ~1800 B mixed | 248.6 ns | 251.2 ns |
| Allocated 4 KiB padded | 193.7 ns | 155.8 ns |
| Allocated 64 KiB padded | 21.64 µs | 4.52 µs |
| Allocated 96 KiB padded | 77.74 µs | 8.68 µs |
| Allocated 320 KiB padded | 360.46 µs | 27.98 µs |
| Allocated 768 KiB padded | 2.27 ms | 187.75 µs |
| Allocated 1,573,000 B padded | 9.91 ms | 593.50 µs |
| Allocated 1,573,000 B contiguous | 191.52 µs | 192.68 µs |

The padded cases emit in small chunks. Each large case makes one initial
allocation and one caller-side free. The counters below are from one untimed
call per workload. Copy bytes are old extents on moving resizes, which the
default macOS heap path copies. Peak is the largest sum of simultaneously
live requested extents during a move. It excludes stack staging, input
storage, allocator overhead, and RSS.

| Output | Resizes, exact → geometric | Copy bytes, exact → geometric | Peak bytes, exact → geometric | End slack, geometric |
| --- | ---: | ---: | ---: | ---: |
| 96 KiB padded | 23 → 5 | 1,130,496 → 126,976 | 192,512 → 196,608 | 32,768 B |
| 320 KiB padded | 79 → 7 | 12,943,360 → 520,192 | 651,264 → 786,432 | 196,608 B |
| 768 KiB padded | 191 → 9 | 75,104,256 → 1,699,840 | 1,568,768 → 1,474,560 | 32,768 B |
| 1,573,000 B padded | 384 → 12 | 302,776,320 → 4,823,040 | 3,145,864 → 2,880,000 | 27,000 B |
| 1,573,000 B contiguous | 0 → 0 | 0 → 0 | 1,573,000 → 1,573,000 | 0 B |

The transition sweep tested 64, 128, 256, 512, and 1024 KiB with otherwise
identical code. At 320 KiB the two earliest transitions took 46–49 µs; 256
and 512 KiB both took about 28 µs, but 256 KiB retained no slack for that
particular length. At 768 KiB, 512 KiB took 184 µs with 32 KiB slack, versus
219 µs with about 13 KiB slack at 256 KiB and 158 µs with 256 KiB slack at
1024 KiB. At 1,573,000 B, the same three thresholds took about 747, 570, and
509 µs respectively. The selected 512 KiB transition is a compromise, not a
universal optimum. Retained capacity depends on where output ends within a
growth step.

### Odin implementation notes

Sources inspected at [Odin `405717940a6e`](https://github.com/odin-lang/Odin/tree/405717940a6e4f1a40d825d1b63c8532849f1c2d):

- `core/fmt/fmt.odin`: `aprint*` constructs `strings.Builder` and passes it
  through `sbprint*` into `wprint*`. `_stage_begin` skips staging for a builder,
  and `_write_fast` copies directly into spare builder capacity.
  `core/bufio/writer.odin` handles short writes and retains unsubmitted bytes.
  `core/strings/builder.odin` connects `_builder_stream_proc` to `write_bytes`
  and `append`. `to_string` returns `string(b.buf[:])`, dropping capacity
  without allocating or copying. `base/runtime/core.odin` defines the
  pointer/length and pointer/length/capacity/allocator layouts.
- `base/runtime/core_builtin.odin`: `_append_elems` grows geometrically and
  attempts a partial append into spare capacity if reserve fails.
  `_reserve_dynamic_array` passes the old capacity in bytes and updates the
  pointer and capacity only on success. The compiler-facing
  `base/runtime/dynamic_array_internal.odin` also uses geometric growth.
  The prior libcx implementation used inline strings and Writer staging.
  The current header-only formatter retains staging and calls `mem_resize`
  directly to preserve exact allocation-extent tracking on growth.
- `delete_string` passes **length** to `mem_free_with_size` in
  `base/runtime/internal.odin`, unlike `delete_dynamic_array`, which passes
  capacity. `base/runtime/heap_allocator.odin` ignores the size on free.
  `heap_allocator_unix.odin` and `heap_allocator_orca.odin` use libc
  allocation/reallocation. `heap_allocator_windows.odin` uses process-heap
  operations. The separately selected `wasm_allocator.odin` also frees by
  pointer. libcx keeps its heap backends and uses unsized free for `str8`
  rather than passing logical length as exact extent.
- `core/mem/allocators.odin`: `arena_allocator_proc` uses bulk free and
  `arena_resize_bytes_non_zeroed` can grow a last allocation in place.
  `compat_allocator_proc` stores size and alignment in a prefix, while
  `core/mem/tracking_allocator.odin` keeps a separate map and forwards the
  caller's arguments to the backing allocator. libcx adds neither.
  Odin's `_mem_resize` can fall back to allocate/copy/free on unsupported
  resize; libcx stops instead so formatting never depends on individual free.
- Reviewed the staged writer/short-write tests in
  `tests/core/fmt/test_core_fmt_stage.odin`, the bounded builder tests in
  `tests/core/strings/test_core_strings.odin`, and the arena/compatibility
  cases in `tests/core/mem/test_mem_resize.odin`. No Odin capacity benchmark
  was run.

### Optional reference formats

`bench_fmt.cc` can also be built with `-DCX_BENCH_REFERENCES=1` and linked
against separately built `gb.o` and `stb.o`. Neither implementation is part of
the project or a dependency of the regular benchmark or runtime.

- gb: Odin's [`src/gb/gb.h`](https://github.com/odin-lang/Odin/blob/405717940a6e4f1a40d825d1b63c8532849f1c2d/src/gb/gb.h), SHA-256
  `05a4d813466936d4dd2e46bdfa31aef489d974e1839cf7d65903eae57b31024d`.
  Build with `GB_IMPLEMENTATION` in a temporary C++ translation unit. Standalone
  builds need shims for Odin's compiler diagnostic hooks (`any_errors`,
  `any_warnings`, `print_all_errors`) and `heap_allocator`. The benchmark used
  false/no-op diagnostics and a trapping heap hook; `gb_snprintf` did not call it.
- stb: [`stb_sprintf.h`](https://github.com/nothings/stb/blob/5736b15f7ea0ffb08dd38af21067c314d6a3aae9/stb_sprintf.h), SHA-256
  `e0b8c56e1084602290b9a17ef59f429b5293deb8cb9d8b0f20a14abc39b56520`.
  Build with `STB_SPRINTF_IMPLEMENTATION` in a temporary C translation unit.

With the verified upstream headers in `$refs`, the following builds the
optional comparison. Use the upstream headers in accordance with their licenses.

```sh
clang++ -std=gnu++17 -O3 -w -fno-exceptions -fno-rtti -I"$refs" \
  -x c++ -c -o "$refs/gb.o" - <<'CPP'
#define GB_IMPLEMENTATION
#include "gb.h"
void print_all_errors(void) {}
bool any_errors(void) { return false; }
bool any_warnings(void) { return false; }
gbAllocator heap_allocator(void) { __builtin_trap(); }
CPP
clang -std=gnu11 -O3 -I"$refs" -x c -c -o "$refs/stb.o" - <<'C'
#define STB_SPRINTF_IMPLEMENTATION
#include "stb_sprintf.h"
C
clang++ -std=c++23 -O3 -fno-exceptions -fno-rtti -Iinclude \
  -DCX_ASSERT_ENABLED=0 -DCX_BENCH_REFERENCES=1 bench/bench_fmt.cc \
  "$refs/gb.o" "$refs/stb.o" -o "$refs/bench_fmt"
"$refs/bench_fmt"
```

### Optional string assembly probe

From the repository root on macOS, using the same Clang:

```sh
asm_dir="$(mktemp -d)"
for arch in arm64 x86_64; do
  clang++ -arch "$arch" -std=c++23 -O2 -fno-exceptions -fno-rtti \
    -DCX_ASSERT_ENABLED=0 -Iinclude -S bench/probe_string.cc \
    -o "$asm_dir/probe_string-$arch.s"
done
```
