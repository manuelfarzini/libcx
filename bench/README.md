# String and formatting benchmarks

Build the standalone libcx/libc benchmark with:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-DCX_ASSERT_ENABLED=0
cmake --build build --target bench_fmt
build/bin/bench_fmt
```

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

The 64 KiB padding case exposes the trade-off of exact extents. With an early
256-byte staging buffer it took about 153 µs on this heap. Batching 4 KiB cuts
that to 21 µs, but repeated growth can still copy the prefix, unlike geometric
growth. The 4 KiB padding case fits one batch and allocates only once. For very
large fragmented output, consider a caller-sized buffer or a Writer over
caller-managed storage.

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
  build/bin/libcx_fmt.a build/bin/libcx_str.a build/bin/libcx_io.a \
  "$refs/gb.o" "$refs/stb.o" -o "$refs/bench_fmt"
"$refs/bench_fmt"
```

### ARM64 and x86-64 assembly

From the repository root on macOS, using the same Clang:

```sh
asm_dir="$(mktemp -d)"
for arch in arm64 x86_64; do
  for src in bench/probe_string.cc lib/fmt/fmt.cc lib/fmt/number.cc; do
    name="${src##*/}"
    clang++ -arch "$arch" -std=c++23 -O2 -fno-exceptions -fno-rtti \
      -DCX_ASSERT_ENABLED=0 -Iinclude -S "$src" \
      -o "$asm_dir/${name%.cc}-$arch.s"
  done
done
```

- The constant short string returns two immediate words; the fixed-size
  long string returns the input pointer and immediate tagged length. Neither
  loads the payload. Variable-size short construction uses fixed-width loads
  and stores without calling `memcpy`; the compiler still uses a stack slot
  and a stack-canary check on both targets.
- The `str8` length probe selects between the inline length and the masked
  long word with `csel` (ARM64) or `cmovnsq` (x86-64). UTF-16 subscript ends
  with a single halfword load (`ldrh` or `movzwl`), after selecting the
  base with a conditional select or branch, respectively.
- UTF-8 iteration calls `begin` once. The loop handles ASCII inline and
  calls the Unicode decoder only for non-ASCII bytes. It still updates
  stack-resident iterator state on each iteration.
- The buffered decimal-integer fast path uses `clz` or `bsrq` to estimate
  digit count and emits digit pairs into the Writer's writable storage.
  The common fixed-float path does not enter the large exact-conversion
  frames. The explicit stack adjustments for `_real_long` and `_float_exact`
  are 1360/1200 B on ARM64 and 1376/1256 B on x86-64, excluding saved
  registers and callers. The file path has its own 1024-byte output buffer.

These observations are for generated macOS code. The timings above are from
native ARM64 only.
