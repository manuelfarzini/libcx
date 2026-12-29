# libcx benchmarks

## Memory copy

### Current implementation

The former `custom` SIMD candidate is now the sole public
[`mem_copy`](../include/libcx/base/memory.hh). The benchmark compares it with libc
`memmove`. The following three-way results are **historical**: in those CSVs and plots,
`custom` denotes the implementation now promoted, and `mem_copy` denotes the previous
public implementation. They were measured before promotion.

After promotion, a two-way Clang Release run averaged **13.854 ns/shift** versus
18.272 ns for `memmove` (−24.2%). It won 80/82 overlap cases and 62/74 general
cases. The 16 array kernels and four fixed-size kernels matched the promoted
candidate's ARM64 instructions. [Shifts](results/bench_mem_copy_promoted_clang_shifts.svg) ·
[general](results/bench_mem_copy_promoted_clang.svg) ·
CSV: [overlap](results/bench_mem_copy_promoted_clang_overlap.csv),
[general](results/bench_mem_copy_promoted_clang.csv).

### Archived SIMD comparison · macOS ARM64

On Apple M1 Pro, `custom` beat `memmove` in **all 32 array shift cases** with both
Clang 23.1.7 and GCC 16.2.0. It matched the then-public copy closely on Clang and cut
mean shift latency by 23.9% on GCC. These are [suffix copies](#array-shifts) only;
the benchmark excludes allocation, resizing and writing the inserted element.

| Mean ns/call | Compiler | `custom` | `mem_copy` | `memmove` | vs public | vs libc |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| [32 array shifts](results/bench_mem_copy_custom_clang_shifts.svg) | Clang | **13.698** | 13.817 | 17.934 | −0.9% | −23.6% |
| [32 array shifts](results/bench_mem_copy_custom_gcc_shifts.svg) | GCC | **13.672** | 17.977 | 17.900 | −23.9% | −23.6% |
| `inject_at` | Clang | **13.702** | 13.953 | 18.106 | −1.8% | −24.3% |
| `inject_at` | GCC | **13.734** | 18.196 | 18.091 | −24.5% | −24.1% |
| `ordered_remove` | Clang | 13.694 | **13.680** | 17.763 | +0.1% | −22.9% |
| `ordered_remove` | GCC | **13.610** | 17.758 | 17.709 | −23.4% | −23.1% |
| Repeated sizes, ±1 B | Clang | 2.907 | **2.903** | 3.798 | +0.1% | −23.5% |
| Repeated sizes, ±1 B | GCC | **2.913** | 3.792 | 3.792 | −23.2% | −23.2% |
| Hot runtime size, 3–512 B | Clang | 3.005 | **3.001** | 3.721 | +0.1% | −19.2% |
| Hot runtime size, 3–512 B | GCC | **3.047** | 3.703 | 3.714 | −17.7% | −18.0% |
| Mixed random, five seeds | Clang | 7.409 | **7.379** | 10.251 | +0.4% | −27.7% |
| Mixed random, five seeds | GCC | **7.357** | 10.345 | 10.349 | −28.9% | −28.9% |

Across shifts and overlap controls, `custom` won 81/82 against libc on Clang and
82/82 on GCC. The exception was a repeated 129 B copy one byte to the right
(+1.3% on Clang). In the general suite it won 63/74 and 59/74 respectively.
For 4–512 MiB the median throughput change vs libc was +0.1% and +0.4%.

| Results | Clang 23.1.7 | GCC 16.2.0 |
| --- | --- | --- |
| Array shifts | [SVG](results/bench_mem_copy_custom_clang_shifts.svg) | [SVG](results/bench_mem_copy_custom_gcc_shifts.svg) |
| Overlap controls · CSV includes shifts | [SVG](results/bench_mem_copy_custom_clang_overlap.svg) · [CSV](results/bench_mem_copy_custom_clang_overlap.csv) | [SVG](results/bench_mem_copy_custom_gcc_overlap.svg) · [CSV](results/bench_mem_copy_custom_gcc_overlap.csv) |
| General latency | [SVG](results/bench_mem_copy_custom_clang.svg) · [CSV](results/bench_mem_copy_custom_clang.csv) | [SVG](results/bench_mem_copy_custom_gcc.svg) · [CSV](results/bench_mem_copy_custom_gcc.csv) |
| Five seeds and controls | [SVG](results/bench_mem_copy_custom_clang_seeds.svg) · [CSV](results/bench_mem_copy_custom_clang_seeds.csv) | [SVG](results/bench_mem_copy_custom_gcc_seeds.svg) · [CSV](results/bench_mem_copy_custom_gcc_seeds.csv) |
| Large-copy throughput | [SVG](results/bench_mem_copy_custom_clang_large.svg) · [CSV](results/bench_mem_copy_custom_clang_large.csv) | [SVG](results/bench_mem_copy_custom_gcc_large.svg) · [CSV](results/bench_mem_copy_custom_gcc_large.csv) |

Each method runs six rounds per workload (30 with `--mixed-random`), `-O3 -DNDEBUG`,
10 ms calibration target, 25 ms cooldown. Compare methods **within each run**. Each
shift case averages three seeds, then each of the 32 cases has equal weight. The
five-seed figure uses only `mixed_random_seed41` through `mixed_random_seed45`.

#### Promoted implementation

The promoted implementation uses unaligned NEON or SSE2 transfers for 16-byte lanes.
Smaller words and the generic 16-byte fallback use fixed-size `memcpy` through local
storage. Neither the source nor the destination needs vector alignment.

The [shift dispatch](../include/libcx/base/internal/memory.hh) uses `__builtin_constant_p`
to specialize only known displacements in [−128, +128] B with variable length.
Both paths allow overlap in either direction. For suffixes over
256 B shifted right by 64–128 B, the backward loop
uses 64 B steps so each step reads and writes disjoint ranges. Smaller displacements
retain 128 B steps. For large disjoint transfers,
the implementation calls the system `memcpy` from 4 KiB for an unaligned destination
or 32 KiB for a 16-byte aligned one. These thresholds were measured on M1 Pro.

#### Why the backward loop changed

The first SIMD version lost to libc on one of the 32 array cases: `inject_at` with
33–96 elements of 64 B each. It took 2.3% longer on
[Clang](results/bench_mem_copy_custom_clang_before64_overlap.csv) and 5.1% longer on
[GCC](results/bench_mem_copy_custom_gcc_before64_overlap.csv). Changing the step
from 128 B to 64 B reversed that result on every seed. In the final Release run
`custom` took 54.834 ns vs 56.020 for libc on Clang and 54.345 vs 55.917 on GCC.

The direct A/B below compares both loops **in the same executable**. `before` is
the original SIMD loop. Both versions use the same code for the 192 B control.

| 64 B elements | 2–32 elements | 33–96 elements | Fixed 192 B | Samples |
| --- | ---: | ---: | ---: | --- |
| [Clang](results/bench_mem_copy_custom_clang_block_ab.svg) | −1.0% | **−5.2%** | +0.1% | [CSV](results/bench_mem_copy_custom_clang_block_ab.csv) |
| [GCC](results/bench_mem_copy_custom_gcc_block_ab.svg) | +0.2% | **−6.6%** | +0.2% | [CSV](results/bench_mem_copy_custom_gcc_block_ab.csv) |

Clang exchanged the two kernels' addresses in a second layout, with three rounds per
seed and layout, a 2.5 ms target and no cooldown. GCC used one layout, 12 rounds per
seed, a 10 ms target and 25 ms cooldown. The Clang kernels matched the two Release
versions byte for byte; the GCC instructions matched apart from padding and addresses.

<details>
<summary>Experiments and portability checks</summary>

Before editing the copy, the [overlap baseline](results/bench_mem_copy_custom_baseline_overlap.csv)
averaged 14.016 ns/shift vs 18.351 for libc on Clang. The
[general baseline](results/bench_mem_copy_custom_baseline.csv) used the same two methods.
After sharing the algorithm, all 22 Clang ARM64 kernels of the public copy matched this
binary byte for byte. The final candidate matches the public copy in 15/16 array kernels
and all four compile-time size kernels. The only array difference is the 64 B right shift.
Timing differences between identical kernels can still arise from code placement.

The [screening log](results/bench_mem_copy_custom_trials.csv) reports latency changes
against the then-public copy in each trial, not against the parent in `from`. Negative is
better. Short runs used a 2 ms target, no cooldown and one rotation (three for the
five-seed checks). Empty cells denote suites not run. Single batches can skew these
means, particularly at 4 KiB and above.

- `literal` used NEON without compiler builtins for the copy or dispatch. The array
  code matched Clang's original, but selecting by runtime distance cost 17.0% on
  repeated ±1 B overlap. Using just the general path cost 17.7% on variable shifts.
  An isolated comparison with and without `__builtin_constant_p` confirmed the
  trade-off: removing it cost 17.6% on [Clang](results/bench_mem_copy_custom_nohint_clang.csv)
  and 13.7% on [GCC](results/bench_mem_copy_custom_nohint_gcc.csv) for the repeated
  copies. It helped the random ±8 B overlap trace (−15.5%, −26.9%), but hurt its
  size-sorted counterpart (+29.5%, +27.5%). The 32 array shifts stayed within 0.3%.
  This comparison used the initial 128 B loop, a 4 ms target and 3 ms cooldown.
- Ordinary vector stores cost 44% on the median streaming workload. Using `memcpy`
  at 2 KiB also sent half the mixed 1 B–4 KiB trace through a library call. The split
  threshold kept the aligned 4 KiB loop and improved the unaligned case.
- An A/B run compared the split threshold with ARM64 `ldnp`/`stnp` (`pairs`) at
  the same thresholds. Handwritten assembly offered no consistent advantage.
  Raw CSVs: [Clang](results/bench_mem_copy_custom_stream_clang.csv),
  [GCC](results/bench_mem_copy_custom_stream_gcc.csv), five seeds on
  [Clang](results/bench_mem_copy_custom_stream_clang_seeds.csv) and
  [GCC](results/bench_mem_copy_custom_stream_gcc_seeds.csv).
- Saving the first 128 B before the backward loop, doubling the step to 256 B and
  using NEON four-lane groups all increased mean insertion latency on Clang.
  Using 64 B steps for every right shift helped 64 B records but cost 4.4% on
  2–32 element suffixes across widths in the two-layout check.

**Repeated sizes.** A 30-round check on [Clang](results/bench_mem_copy_custom_hot_clang.csv)
confirmed the unaligned 4 KiB improvement over `mem_copy` (−10.6%) and found
no repeatable loss at 64 KiB (−1.2% aligned, −1.9% unaligned). With
[GCC](results/bench_mem_copy_custom_hot_gcc.csv) the unaligned 4 KiB case cost
5.3% vs the public wrapper in this check. On the final GCC binary, the unaligned
**constant** 24 B case cost 22.8% in the main run and 4.6% in the
[repeat](results/bench_mem_copy_custom_gcc_repeat.svg)
([CSV](results/bench_mem_copy_custom_gcc_repeat.csv)). GCC used a vector and a
scalar for `custom`, versus three scalar words for `memmove`. One 31.4 GB/s batch
reduced the unaligned 512 MiB throughput to 40.9 GB/s; the
[repeat](results/bench_mem_copy_custom_gcc_large_repeat.svg)
([CSV](results/bench_mem_copy_custom_gcc_large_repeat.csv)) gave 43.8 vs 43.4 GB/s
for libc.

The [memory tests](../test/test_base.cc#L109) check the promoted implementation against
`memmove`, including the two disjoint-copy thresholds, adjacency and overlap by one byte.
Clang and GCC ran on macOS ARM64 and on macOS x86-64 under Rosetta. Rosetta was used
only for correctness. An additional guard-page driver checked 686,511 moves per build.
Clang ASan/UBSan also covered the runtime dispatch with builtin detection disabled.
The benchmark and targeted tests cross-compiled to Linux and Windows objects for
ARM64 and x86-64 with Zig's Clang driver, and to Linux RISC-V 64 with generic lanes.
The 16 SIMD shift kernels on each ARM64 and x86-64 target contained no calls to
`memcpy` or `memmove`. Windows builds used MinGW headers. Compilation with
`clang-cl` and the Microsoft SDK, and measurements on Linux and Windows, are still pending.

</details>

<details>
<summary>Run the current benchmark</summary>

Use a Clang build directory. The macOS promotion run used Homebrew Clang.
`--large` touches two buffers of about 512 MiB each.

```sh
tag=clang
label="Clang 23.1.7 · Apple M1 Pro"
CXX=/opt/homebrew/opt/llvm/bin/clang++ cmake -S . -B "build/copy-$tag" -DCMAKE_BUILD_TYPE=Release
cmake --build "build/copy-$tag" --target bench_mem_copy
exe="build/copy-$tag/bin/bench_mem_copy"
p="bench/results/bench_mem_copy_current_$tag"
"$exe" --overlap --csv "${p}_overlap.csv"
"$exe" --csv "$p.csv"
"$exe" --mixed-random --csv "${p}_seeds.csv"
"$exe" --large --csv "${p}_large.csv"
plot_copy() {
    title="$1 · $label"
    shift
    pixi run --locked python tool/bench_generate_svg.py "$@" --title "$title" \
      --compare mem_copy memmove
}
plot_copy "Array shifts" "${p}_overlap.csv" "${p}_shifts.svg" --average-runs --workload '*_elements_*'
plot_copy "Overlap controls" "${p}_overlap.csv" --average-runs --workload 'overlap_*'
plot_copy "Memory copy" "$p.csv"
plot_copy "Mixed copies · five seeds and controls" "${p}_seeds.csv" --average-runs
plot_copy "Large copies" "${p}_large.csv" --metric throughput
```

For `clang-cl`, from a Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build/copy-clang-cl -T ClangCL -A x64
cmake --build build/copy-clang-cl --config Release --target bench_mem_copy
$exe = "build/copy-clang-cl/bin/Release/bench_mem_copy.exe"
& $exe --overlap --csv bench/results/bench_mem_copy_current_clang_cl_overlap.csv
& $exe --csv bench/results/bench_mem_copy_current_clang_cl.csv
```

</details>

### Previous public implementation · original two-way run

On the same Apple M1 Pro setup, the public API averaged **13.898 ns/shift** versus
18.142 for `memmove` (−23.4%) across the 32 array cases. It won 80 of 82 combined
overlap cases and 58 of 74 in the general suite. The four-round general run had
one slow batch at 4 KiB aligned (94.3 ns/copy; the other three were 51.4–55.7 ns).

[Array shifts](results/bench_mem_copy_official_shifts.svg) ·
[Overlap controls](results/bench_mem_copy_official_overlap.svg) ·
[General suite](results/bench_mem_copy_official.svg) ·
CSV: [overlap](results/bench_mem_copy_official_overlap.csv),
[general](results/bench_mem_copy_official.csv).

These measurements predate the addition of `custom`. Replot the two-way CSVs with:

```sh
p=bench/results/bench_mem_copy_official
pixi run --locked python tool/bench_generate_svg.py "${p}_overlap.csv" \
  "${p}_shifts.svg" --average-runs --workload '*_elements_*' --compare mem_copy memmove
pixi run --locked python tool/bench_generate_svg.py "${p}_overlap.csv" \
  --average-runs --workload 'overlap_*' --compare mem_copy memmove
pixi run --locked python tool/bench_generate_svg.py "$p.csv" --compare mem_copy memmove
```

### Archived experiments · final pass on 8 B elements

The reports below compare the implementations before promotion. Their CSVs and plots
are archived. Commands that benchmark the old variants require the experimental
source and driver; plotting commands work directly on the archived CSVs.

Start with the **[direct before/after comparison](results/bench_mem_copy_shift_4_word_ab.svg)**,
then [all 32 array shifts](results/bench_mem_copy_shift_4_word_shifts.svg),
[overlap controls](results/bench_mem_copy_shift_4_word_overlap.svg) and
[the general suite vs libc](results/bench_mem_copy_shift_4_word_libc.svg).
All times are ns/copy on Apple M1 Pro, macOS ARM64, Clang 23.1.7, `-O3 -DNDEBUG`.
Negative changes mean lower latency.

The final change applies only to known ±8 B
shifts of variable length. Four 48 B blocks cover 48–192 B without the split at 96 B.
The two inner offsets are clamped to the available range. All source lanes are loaded
before the first store, including when blocks coincide. The two affected array kernels
grew by 32 instruction bytes each.

In the [A/B CSV](results/bench_mem_copy_shift_4_word_ab.csv) only, `shift_4` is the
previous implementation and `word_4` is the refinement. A temporary driver ran them
together on the 8 B element traces from `--overlap`, then exchanged their instruction
addresses. Both kernels in each direction matched their respective Release builds byte
for byte. Each mean weights the three seeds and two layouts equally, with 12 rounds
per workload, a 10 ms calibration target and a 25 ms cooldown.

| 8 B elements | Previous | Refined | Change | `custom_5` | `memmove` |
| --- | ---: | ---: | ---: | ---: | ---: |
| `inject_at`, 2–32 elements | 6.198 | 5.424 | −12.5% | 5.411 | 10.423 |
| `ordered_remove`, 2–32 elements | 6.186 | 4.979 | −19.5% | 5.442 | 10.130 |
| 33–96 elements, both directions | 11.713 | 11.671 | −0.4% | 11.794 | 14.020 |
| Fixed 192 B, both directions | 3.551 | 3.695 | +4.1% | 4.442 | 4.368 |

Kept the refinement: short variable suffixes saved 0.99 ns on average, with a win in
both directions on every seed and layout. The fixed 192 B control cost 0.14 ns more.
The regular benchmark calls the retained implementation `shift_4`.

| Final Release run | `shift_4` | `custom_4` | `custom_5` | `balanced_5` | `memmove` | vs libc |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| All 32 variable shifts | **13.793** | 16.215 | 14.229 | 14.442 | 17.766 | −22.4% |
| `inject_at` | **13.783** | 17.253 | 14.282 | 14.480 | 17.972 | −23.3% |
| `ordered_remove` | **13.804** | 15.176 | 14.176 | 14.403 | 17.560 | −21.4% |
| Fixed 192 B, 14 array shifts | 3.707 | **3.668** | 4.704 | 3.760 | 5.581 | −33.6% |
| Repeated sizes, ±1 B, 32 cases | 2.862 | 2.862 | 3.313 | 2.961 | 3.772 | −24.1% |

In the [overlap CSV](results/bench_mem_copy_shift_4_word_overlap.csv), `shift_4` beat
`custom_4` on all 32 variable shifts for each seed. Its mean was 14.9% below `custom_4`
and 3.1% below `custom_5`. It beat `memmove` in 80 of 82 cases after averaging seeds.
The exceptions were insertion into 33–96 elements of 64 B (+4.0%) and shifting 129 B
right by one byte (+0.8%).

In the [general suite](results/bench_mem_copy_shift_4_word.svg)
([CSV](results/bench_mem_copy_shift_4_word.csv)), it beat `memmove` in 57 of 74 cases,
including all six mixed traces. At a 5% threshold, 40 cases improved, 33 were within
±5% and one regressed: unaligned hot 4 KiB copies (61.212 vs 54.063 ns, +13.2%).
All 68 repeated workloads were within 3% of `custom_4`. The mixed kernel matched the
previous Release binary at the same address; the earlier five-seed random analysis
below also applies to that code. At the time of those measurements `mem_copy` still
called libc.

<details>
<summary>Reproduce the final runs and plots</summary>

```sh
CXX=/opt/homebrew/opt/llvm/bin/clang++ cmake -S . -B build/copy-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/copy-release --target bench_mem_copy
p=bench/results/bench_mem_copy_shift_4_word
build/copy-release/bin/bench_mem_copy --overlap --csv "${p}_overlap.csv"
build/copy-release/bin/bench_mem_copy --csv "$p.csv"
plot_copy() {
    pixi run --locked python tool/bench_generate_svg.py "$@" --only-compared \
      --compare shift_4 custom_4 custom_5 balanced_5 memmove
}
plot_copy "${p}_overlap.csv" "${p}_shifts.svg" --average-runs --workload '*_elements_*'
plot_copy "${p}_overlap.csv" --average-runs --workload 'overlap_*'
plot_copy "$p.csv"
pixi run --locked python tool/bench_generate_svg.py "$p.csv" "${p}_libc.svg" \
  --only-compared --compare shift_4 memmove
# Replot the archived side-by-side measurements.
pixi run --locked python tool/bench_generate_svg.py "${p}_ab.csv" --average-runs \
  --only-compared --compare word_4 shift_4 custom_4 custom_5 balanced_5 memmove
```

</details>

### `shift_4` · first pass on variable suffixes

These reports predate the ±8 B refinement. The plots can be regenerated directly
from the archived CSVs.

Start with **[the 32 array shifts](results/bench_mem_copy_shift_4_shifts.svg)**, then
[random copies across five seeds](results/bench_mem_copy_shift_4_seeds.svg) and
[repeated overlap and fixed 192 B shifts](results/bench_mem_copy_shift_4_overlap.svg).
The [full latency plot](results/bench_mem_copy_shift_4.svg) covers the six
[mixed workloads](results/bench_mem_copy_shift_4_mixed.svg), constant sizes, runtime
sizes, alignment and streaming. All plots compare `shift_4` with `custom_4`, `custom_5`,
`balanced_5` and libc `memmove`. Negative percentages mean lower latency for `shift_4`.

The experimental implementation specialized the
`custom_4` dispatch when the compiler knows a displacement within ±128 B and the length
varies. The [array kernels](bench_mem_copy.cc#L92) time only the suffix copy, one element
right for `inject_at` or left for `ordered_remove`. Labels give **bytes per element**.
The [workload description](#array-shifts) explains the suffix lengths, alignments and seeds.
At this stage production `mem_copy` called `memmove`.

#### Results on Apple M1 Pro

macOS ARM64, Homebrew Clang 23.1.7, `-O3 -DNDEBUG`, default 25 ms cooldown. Each
comparison uses the reference in the same run, with equal weight per seed and then per
case. The original executable measured 16.300 ns/shift for `custom_4`, 14.306 for
`custom_5`, 14.451 for `balanced_5` and 17.884 for `memmove` before tuning.

| Mean ns/copy | `shift_4` | `custom_4` | `custom_5` | `balanced_5` | `memmove` | vs `_4` | vs `_5` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| All 32 variable shifts | **13.815** | 16.099 | 14.151 | 14.319 | 17.664 | −14.2% | −2.4% |
| `inject_at` | **13.760** | 17.141 | 14.186 | 14.360 | 17.882 | −19.7% | −3.0% |
| `ordered_remove` | **13.870** | 15.058 | 14.116 | 14.277 | 17.447 | −7.9% | −1.7% |
| Fixed 192 B, 14 array shifts | 3.659 | **3.636** | 4.663 | 3.722 | 5.567 | +0.6% | −21.5% |
| Repeated sizes, ±1 B, 32 cases | 2.871 | **2.863** | 3.304 | 2.946 | 3.762 | +0.3% | −13.1% |
| Mixed random, seeds 41–45 | 6.798 | 7.680 | **6.520** | 7.431 | 10.054 | −11.5% | +4.3% |
| Mixed random, seed 41, general run | 6.647 | 7.799 | **6.460** | 7.376 | 9.989 | −14.8% | +2.9% |

Across seeds 41–43, the mean for variable suffixes improved by 14.0–14.4% vs `custom_4`
and 2.35–2.39% vs `custom_5`. The [overlap CSV](results/bench_mem_copy_shift_4_overlap.csv)
includes the 32 cases from `--shifts` and the controls. `shift_4` measured lower latency
than `custom_4` in all 32 cases on **each seed**. Averaged across seeds, 26 cases improved
by more than 5%. The biggest gains were on 33–96 one-byte elements (−49% on insertion,
−52% on removal vs `custom_4`). On the three-seed means it beat `custom_5` in 22 cases,
`balanced_5` in 24 and `memmove` in 31.

On 2–32 elements of 8 B, `shift_4` improved on `custom_4` by 9.3% for insertion and 7.1%
for removal, but trailed `custom_5` by **19.4%** and **12.6%**. With the same addresses
and 192 B every time, `shift_4` beat `custom_5` by 20.0% across the two directions.
The one loss to libc was inserting into 33–96 elements of 64 B (+2.7%). The worst fixed
192 B case was +2.6% vs `custom_4` for insertion with 4 B elements.

In the [general run](results/bench_mem_copy_shift_4.csv), the median latency change
across the 68 repeated workloads was −0.18% vs `custom_4`. The largest increase was
+2.8% at 257 B aligned (4.492 → 4.617 ns). A repeated 24 B right shift went from
1.082 to 1.106 ns (+2.2%); in `--overlap` the same shift cost 1.138 vs 1.066 ns
(+6.7%), the only repeated case above +5%. All eight combinations of compile-time size
and alignment stayed within 0.9%. The two hot 64 KiB cases had unusually wide batch ranges
for all variants.

In the [five-seed run](results/bench_mem_copy_shift_4_seeds.csv), `shift_4` cut random
latency by 9.9–13.7% vs `custom_4`, closing **76% of the gap** to `custom_5` (1.160 →
0.278 ns/copy). Grouping the same seed 41 operations by size brought the change vs
`custom_4` from −13.7% to +0.3%. For `mixed_dense` and `mixed_overlap` in the general run,
the candidate stayed within 0.2% of `custom_4`, but cost 44.1% and 17.4% more than
`custom_5`, respectively. In these traces the displacement is unknown at the call site.

The [four-layout check](results/bench_mem_copy_shift_4_layout_seeds.svg) gives a more
conservative estimate for random copies: **−6.7% vs `custom_4`** across 20 seed/layout
combinations. The mean shift gain held at **13.9%** across layouts.

#### What changed

- For known shifts above 192 B, reuse `custom_3`'s two 128 B ends and, above 256 B, its
  directional loop with one saved edge. This avoids separate size decisions for both
  remainders of a backwards copy.
- At 97–192 B, steps divisible by 8 use two 96 B ends. For other steps, align the interior
  as in `custom_4`. It spans 80–176 B in multiples of 16. Two 80 B ends and one center
  lane cover it, including the 16 B gap at 176 B. The displacement selects a strategy;
  neither strategy assumes the pointers are aligned.
- At 16–96 B, stage three pairs of 16 B lanes, clamping the pair spacing for lengths
  below 32 B. One-byte edits keep the `custom_5` short path through 32 B. The loads
  precede the stores even when the blocks overlap.
- With a runtime displacement, try three 64-bit words at 8–24 B first, then handle the
  other lengths through 64 B. Longer copies use `custom_4` directly.

<details>
<summary>Code placement check · four layouts</summary>

[Layout means](results/bench_mem_copy_shift_4_layout.svg) ·
[Raw samples](results/bench_mem_copy_shift_4_layout.csv)

A temporary driver rotated `custom_4`, `custom_5`, `balanced_5` and `shift_4` through
the same four instruction addresses at each call site. All 72 kernels (16 array, one
mixed and one runtime-size kernel per variant) matched Release byte for byte in every
layout. These shorter runs used a 2.5 ms calibration target, one rotation and no cooldown.
The array cases cover three seeds per layout. The six mixed traces here use seed 41.
The first layout placed the four mixed kernels in the order listed above at offsets
`0xbafc`, `0xc25c`, `0xc9c8` and `0xd140` from the image base. The other layouts cyclically
shifted that order left by one, two and three slots respectively.

| `shift_4` latency vs `custom_4` | Layout A | B | C | D | All layouts |
| --- | ---: | ---: | ---: | ---: | ---: |
| Variable suffixes | −13.9% | −13.8% | −13.7% | −14.0% | −13.9% |
| Fixed 192 B suffixes | +0.5% | +0.2% | +0.5% | +0.2% | +0.4% |
| Repeated sizes, ±1 B | +0.3% | +0.2% | +0.1% | +0.2% | +0.2% |
| 24 B right shift, `--overlap` | +9.4% | +10.8% | +8.2% | +8.6% | +9.2% |
| Mixed random, seed 41 | −8.3% | +2.9% | −4.7% | −7.2% | −4.4% |

Variable shifts also beat `custom_5` in every layout (−1.9% to −2.1%). The 24 B
right-shift penalty reproduced at about 0.10 ns in `--overlap` and 0.03 ns in the
general suite. Mixed workloads were more sensitive to placement: even the sign of the
random result changed in layout B, and `mixed_dense` ranged from −0.9% to +8.4%.

To check that reversal, the same four binaries ran `--mixed-random` for ten rotations
(80 rounds) per workload. [All 20 seed/layout combinations](results/bench_mem_copy_shift_4_layout_seeds.svg)
([CSV with controls](results/bench_mem_copy_shift_4_layout_seeds.csv)) favored `shift_4`
over `custom_4`. The mean fell by 7.1%, 2.8%, 3.7% and 12.7% in layouts A–D.
With equal weight per combination, `shift_4` averaged 7.262 ns vs 7.782 for `custom_4`,
6.953 for `custom_5`, 7.928 for `balanced_5` and 10.006 for `memmove`. That closes
63% of the `custom_4` gap to `custom_5`, leaving 0.310 ns (+4.5%).

</details>

<details>
<summary>Baseline, tuning and reproduction</summary>

The initial runs used the original executable:
[overlap](results/bench_mem_copy_4_baseline_overlap.svg)
([CSV](results/bench_mem_copy_4_baseline_overlap.csv)) and
[general](results/bench_mem_copy_4_baseline.svg)
([CSV](results/bench_mem_copy_4_baseline.csv)). The `custom_4`, `custom_5` and `balanced_5`
runtime, mixed and array kernels in the final build matched all 54 original kernels byte
for byte. The 16 `shift_4` array kernels averaged 665 instruction bytes vs 1,287 for
`custom_4`. None of the 22 candidate kernels emitted a call or spilled a vector to the stack.

The [memory tests](../test/test_base.cc#L109) compare isolated moves against `memmove`,
including both signs of 3, 128 and 129 B displacements. The memory tests passed at
`-O3` and with AddressSanitizer and UndefinedBehaviorSanitizer.
A separate guard-page check passed 686,511 comparisons: every length from 0 to 640 B,
63 signed displacements and 17 placements, including the end of the accessible page.

The [tuning log](results/bench_mem_copy_shift_4_trials.csv) records 42 trials, their
parents and the selected version (`pairs_mid`). Each percentage compares that trial
with `custom_4` **in the same binary**, not with the preceding row. Empty cells mean
that suite was skipped. The temporary driver used the same workloads with 1.5 or 2 ms
calibration, one rotation (two for the five-seed check) and zero cooldown. `worst_pct`
covers repeated sizes through 512 B in the suites run; `fixed_shift_192_pct` reports the
separate array controls. Use the longer runs above for the final numbers.

Some trade-offs from the short runs:

- Saving just the trailing lane for known right shifts above 256 B already saved 7.0%
  across all shifts. Staging two unaligned 96 B ends cost up to 9.9% on the 192 B controls
  with 2 B elements. Aligning the interior brought the 14-case mean back to within 0.5%.
- Extending three 32 B blocks to runtime displacements cost 41.1% at 64 B aligned.
  Using four words for 8–32 B with a runtime displacement saved 6.1% on five random
  seeds but cost up to 16.1% on repeated 24 B copies. Reordering the three-word stores
  to help 24 B right shifts cost 25–28% on 8 B right shifts.
- Using the same six lanes for every 16–96 B shift cost 40–60% on short one-byte
  suffixes. Keeping the four-word path for byte edits recovered those cases.

```sh
CXX=/opt/homebrew/opt/llvm/bin/clang++ cmake -S . -B build/copy-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/copy-release --target bench_mem_copy
build/copy-release/bin/bench_mem_copy --overlap --csv bench/results/bench_mem_copy_shift_4_overlap.csv
build/copy-release/bin/bench_mem_copy --csv bench/results/bench_mem_copy_shift_4.csv
build/copy-release/bin/bench_mem_copy --mixed-random --csv bench/results/bench_mem_copy_shift_4_seeds.csv

plot_copy() {
    pixi run --locked python tool/bench_generate_svg.py "$@" --only-compared \
      --compare shift_4 custom_4 custom_5 balanced_5 memmove
}
p=bench/results/bench_mem_copy_shift_4
plot_copy "${p}_overlap.csv" "${p}_shifts.svg" --average-runs --workload '*_elements_*'
plot_copy "${p}_overlap.csv" --average-runs --workload 'overlap_*'
plot_copy "$p.csv"
plot_copy "$p.csv" "${p}_mixed.svg" --workload 'mixed_*'
plot_copy "${p}_seeds.csv"

# Replot the samples from the temporary layout driver.
plot_copy "${p}_layout.csv" --average-runs
plot_copy "${p}_layout_seeds.csv" --workload 'mixed_random_*'

# Replot the samples recorded before adding the candidate.
b=bench/results/bench_mem_copy_4_baseline
pixi run --locked python tool/bench_generate_svg.py "$b.csv" \
  --only-compared --compare custom_5 custom_4 balanced_5 memmove
pixi run --locked python tool/bench_generate_svg.py "${b}_overlap.csv" \
  --average-runs --only-compared --compare custom_5 custom_4 balanced_5 memmove
```

</details>

### Previous comparison · `balanced_5`

Start with **[Full latency comparison](results/bench_mem_copy.svg)** or just the
[six mixed workloads](results/bench_mem_copy_mixed.svg) from the same run. Both plots
compare `balanced_5` against `custom_5`, `custom_4` and `memmove` below each group of bars.
For insertions and ordered removals, see [variable array shifts](results/bench_mem_copy_overlap_shifts.svg)
and [predictable overlap controls](results/bench_mem_copy_overlap.svg).

The main reports were recorded on an Apple M1 Pro (macOS ARM64, Homebrew Clang 23.1.7,
`-O3 -DNDEBUG`) with the default 25 ms cooldown.

| Mean ns/copy, lower is better | `custom_4` | `custom_5` | `balanced_5` | `memmove` | Balanced vs `_5` |
| --- | ---: | ---: | ---: | ---: | ---: |
| Mixed hot, seed 41 | 2.446 | 2.515 | **2.297** | 3.978 | −8.6% |
| Mixed random, seed 41 | 7.813 | **6.179** | 7.995 | 9.894 | +29.4% |
| Mixed overlap, seed 41 | 6.802 | **6.115** | 6.732 | 12.520 | +10.1% |
| Mixed dense, 1–256 B | 8.529 | **5.526** | 7.407 | 11.311 | +34.0% |
| Mixed small, 1–64 B | 4.628 | **4.379** | 5.604 | 13.518 | +28.0% |
| Mixed extended, 1 B–4 KiB | 30.076 | 30.213 | **30.028** | 30.466 | −0.6% |
| Repeated 192 B, shift left by 1 B | 3.049 | 4.000 | **3.038** | 4.129 | −24.1% |
| Repeated 192 B, shift right by 1 B | **3.586** | 4.932 | 3.952 | 4.438 | −19.9% |

Across the 74 latency workloads, `balanced_5` cut latency by more than 5% in 14 cases
and increased it by more than 5% in four, all mixed. Repeated runtime copies of 8 and
24 B improved by 11–12% and unaligned 224 and 256 B by 16–17%. The constant-size and
streaming cases stayed within 1.4% of `custom_5`. The [five-seed check](results/bench_mem_copy_seeds.svg)
confirmed the random regression on every seed (+26.0% to +28.8%).

In the [large-copy run](results/bench_mem_copy_large.svg), one 15.18 GB/s batch brought
`balanced_5` down to 38.26 GB/s for 64 MiB left shifts, versus 43.56 for `custom_5`.
The other 13 batches ranged from 41.36 to 45.46 GB/s. A [repeat of the entire suite](results/bench_mem_copy_large_repeat.svg)
measured 44.94 versus 44.86 GB/s, with all 16 cases within 0.9% of `custom_5`.
Both runs retain every sample ([first CSV](results/bench_mem_copy_large.csv),
[repeat CSV](results/bench_mem_copy_large_repeat.csv)).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bench_mem_copy
build/bin/bench_mem_copy --shifts --csv bench/results/bench_mem_copy_shifts.csv
build/bin/bench_mem_copy --csv bench/results/bench_mem_copy.csv
build/bin/bench_mem_copy --large --csv bench/results/bench_mem_copy_large.csv
build/bin/bench_mem_copy --large --csv bench/results/bench_mem_copy_large_repeat.csv
build/bin/bench_mem_copy --mixed-random --csv bench/results/bench_mem_copy_seeds.csv
```

The [benchmark runner](../include/libcx/bench/bench.hh) warms up and calibrates one shared batch
size per workload, then rotates the variants through every measurement position. The executable
prints the mean and range of batch means for the small workloads and mean throughput for `--large`.
Use `--cooldown-ms` to change the pause between rounds (25 ms by default).

All experimental copies allow overlap. The baseline is libc `memmove` for every workload.

### Array shifts

The [original shift comparison](results/bench_mem_copy_shifts.svg) includes `previous_4`
instead of `balanced_5`. `custom_5` had the lowest mean across the 32 cases: **14.074 ns/shift**,
compared with 14.773 for `custom_3`, 16.190 for `custom_4` and 17.590 for `memmove`. Its mean
was below `custom_4` in 30 cases and below `memmove` in 31. The exception against libc was
inserting into a 33–96 element suffix of 64-byte records (+3.1%).

`--shifts` isolates the copy performed by `inject_at` (right) and `ordered_remove` (left).
It excludes allocation, resizing and writing the inserted element. Each direction and
element width has a separate call site, so the compiler knows the displacement and stride,
but the suffix length and address vary at runtime. The horizontal labels are **element widths**,
not the number of bytes moved.

The [raw samples](results/bench_mem_copy_shifts.csv) cover widths of 1, 2, 4, 8, 16, 24, 32
and 64 bytes. Each trace shifts either 2–32 or 33–96 elements in a hot 8 KiB buffer.
Starting addresses vary in steps of `min(width, 8)` bytes. Both directions replay the same
16,384 precomputed ranges for each seed (41–43). Every operation has real overlap: a shift
of one element moves at least two elements. Each trace is checked against `memmove` and
each batch starts with the same contents. Setup and verification are outside the timer.

The chart gives the three seeds equal weight. The whiskers show the range of their means.
The table averages the eight widths within each row. “All shifts” gives equal weight to all
32 combinations of direction, suffix range and width. Percentages compare arithmetic means
in ns/shift. This is a balanced experiment, not an estimate of application frequencies.
`previous_4` is the earlier 129–144 B specialization, compiled alongside `custom_4`.

### Predictable and variable overlap

The original `--overlap` report ran `custom_4`, `custom_5`, `balanced_5` and libc `memmove` side by side.
`balanced_5` is `_mem_copy_custom_5<true>`. It stages two 96-byte ends instead of two
128-byte ends for 129–192 B on known array shifts and 161–192 B on the general path.
For a runtime displacement it also uses just two loads at 8–32 B and aligns interior
stores for 193–256 B when the destination is not 8-byte aligned.

| Mean ns/copy, lower is better | `custom_4` | `custom_5` | `balanced_5` | `memmove` | Balanced vs `_5` |
| --- | ---: | ---: | ---: | ---: | ---: |
| Shift by 8 B, original order | 6.733 | **5.997** | 6.472 | 12.694 | +7.9% |
| Group by size within slot and direction | 3.089 | 3.260 | **3.083** | 8.066 | −5.4% |
| Sort globally by size | **3.057** | 3.295 | 3.120 | 6.950 | −5.3% |
| Shift by 1 B, 16 repeated sizes × 2 directions | **2.886** | 3.342 | 2.967 | 3.789 | −11.2% |
| Array shifts, fixed 192 B, 14 cases | **3.644** | 4.673 | 3.723 | 5.559 | −20.3% |
| Array shifts, variable suffix, 32 cases | 16.093 | **14.169** | 14.262 | 17.652 | +0.7% |

Each row gives equal weight to its cases. `balanced_5` improved all 14 fixed 192 B
cases over `custom_5`. For repeated one-byte shifts of 192 B it cut the gap to `custom_4`
to +1.2% left and +8.2% right, but at 96 B it still trailed by 19–20%. The average for
variable suffixes hides a regression on 2–32 elements of 8 B: +18.3% for insertion and
+22.0% for removal versus `custom_5`. The original dispatch remains the default for `_5`.

The [raw samples](results/bench_mem_copy_overlap.csv) include these controls:

- **Order:** each seed replays the 16,384 `mixed_overlap` operations in their original
  order, grouped by length within each buffer slot and direction, then sorted globally by
  length. Grouping preserves the slot and direction at every step. All three orders use
  exactly the same `(dst, src, count)` triples. A fourth trace keeps the original directions
  and slots but moves exactly 192 B each time.
- **Repeated length:** one-byte shifts of 8–257 B, with extra sizes around 160 and 192 B.
  The length is loaded once per batch. These bars have one run of eight rounds per size.
- **Fixed 192 B array shifts:** replay the same addresses as the variable trace whose
  range includes `192 / width` elements. The kernel still reads a count from each descriptor.
  The horizontal labels are element widths, from 2 to 64 B.
- **Variable array shifts:** all 32 cases from `--shifts`, with the same seeds and call sites.
  The summary excludes the fixed 192 B controls.

```sh
build/bin/bench_mem_copy --overlap --csv bench/results/bench_mem_copy_overlap.csv
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_overlap.csv \
  --average-runs --workload 'overlap_*' --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_overlap.csv \
  bench/results/bench_mem_copy_overlap_shifts.svg --average-runs --workload '*_elements_*' \
  --compare balanced_5 custom_5 custom_4 memmove
```

<details>
<summary>Overlap controls across three code layouts</summary>

[Layout comparison](results/bench_mem_copy_overlap_layout.svg) ·
[Raw samples](results/bench_mem_copy_overlap_layout.csv)

A separate tuning run rotated the three custom implementations through the same three
instruction addresses for each call site. All 54 kernels (one repeated-size kernel,
one mixed kernel and 16 array kernels per implementation) matched the Release binary
byte for byte in all layouts.
The runner used a 2.5 ms calibration target, one rotation and no cooldown. The fixed
192 B array cases improved by 20.3% in each layout. The variable cases cost 1.3–1.9%
more overall and 19.2–25.7% more for short suffixes of 8-byte elements across both directions.
The original order cost 7.0–16.8% more, while grouping within slot and direction
saved 4.4–5.4%. All changes are for `balanced_5` relative to `custom_5`.

The earlier [order experiment](results/bench_mem_copy_overlap_order.svg) used three seeds
and three code layouts, with a fixed 524,288 calls per batch and no cooldown.

```sh
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_overlap_layout.csv \
  --average-runs --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_overlap_order.csv \
  --average-runs --compare custom_5 custom_4 custom_3 memmove
```

</details>

### Implementations and other workloads

- `custom_1` uses compiler intrinsics when available, with a portable byte loop as fallback.
- `custom_2` uses AArch64 assembly on Clang and GCC.
- `custom_3` uses `__builtin_memcpy_inline` to load both ends before any store for sizes up
  to 256 B. Larger copies save one 16-byte edge, copy 128-byte blocks in the safe direction
  with aligned stores, then finish the remaining 129–256 B and write the saved edge.
  On Apple Silicon disjoint copies from 32 KiB use non-temporal loads and stores. The
  portable fallback copies bytes in the safe direction.
- `custom_4` stages the entire copy in registers up to 256 B. For 129–256 B it aligns the
  interior stores when the destination is not 8-byte aligned. On this path, copies of
  129–160 B save the first and last 16 B and stage nine interior lanes. Some lanes may overlap,
  avoiding a separate branch for each interior length. Larger overlapping right shifts copy backwards.
  Forward copies use a tight loop for whole, aligned 128-byte blocks, or save both edges around
  an aligned interior. Disjoint streams on Apple Silicon consume the edges in order. The
  streaming threshold and portable fallback match `custom_3`.
- `custom_5` targets variable-length suffixes. At 8–32 B it loads four 64-bit words before
  storing any, clamping the two inner offsets to the range. It uses two 32-byte ends at
  33–64 B and two 64-byte ends at 65–128 B. For 129–256 B a known displacement of at most
  128 B and a variable length select a single pair of 128-byte ends at compile time. Other
  calls retain a smaller pair of 80-byte ends through 160 B. Wider classes trade some
  repeated loads and stores for fewer decisions on varying sizes.
  Above 256 B it uses `custom_3`'s saved edge and directional 128-byte blocks, consuming
  1–16 B before the forward loop so even an aligned 257 B copy needs no loop iterations.
  It shares `custom_4`'s disjoint streaming path and has its own portable byte loop.

The experimental benchmark included optimized variants only where supported. The original reports above
used seven variants for fourteen rounds per workload, except `--mixed-random` (70 rounds)
and `--overlap` (four variants, eight rounds). With `shift_4` on Apple Silicon the default
and `--large` suites ran eight variants for 16 rounds, `--mixed-random` eight for 80,
`--overlap` five for ten, and `--shifts` nine for 18 including `previous_4`.

The [latency CSV](results/bench_mem_copy.csv) and [throughput CSV](results/bench_mem_copy_large.csv)
contain one row per measured batch, in chronological order. `calls` counts copies,
`bytes` is the total payload copied, and `elapsed_ns` excludes setup and cooldown. The default suite
includes fixed-size, runtime-size and seeded mixed-size workloads. `--large` uses two pre-touched
buffers of about 512 MiB each.

Mixed workloads replay operations generated before timing with seed 41. The data buffers are
8 KiB each. Each trace is checked against `memmove` before calibration.

| Workload | Operations per trace | Copies |
| --- | ---: | --- |
| `mixed_hot_seed41` | 64 | Original short sequence, varying alignment and size (3, 8, 24, 64, 96, 129, 160, 256 B) |
| `mixed_random_seed41` | 16,384 | Same generator and sizes, with the short sequence as its prefix |
| `mixed_overlap_seed41` | 16,384 | Shift 2–32 `u64` elements left or right by one element in the same buffer |
| `mixed_dense_seed41` | 16,384 | Uniform sizes from 1 to 256 B, varying offsets |
| `mixed_small_seed41` | 16,384 | Same offsets, uniform sizes from 1 to 64 B |
| `mixed_extended_seed41` | 16,384 | Uniform sizes from 1 B to 4 KiB, varying source and destination offsets |

The longer traces also increase the working set of the operation descriptors. In
`mixed_overlap` both offsets come from the trace, so the displacement and direction are
unknown to the compiler. This complements the fixed-displacement call sites in `--shifts`.
The overlap buffer is reset before every batch, outside the timed interval.

```sh
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_shifts.csv \
  --average-runs --compare custom_5 custom_3 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy.csv \
  --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy.csv \
  bench/results/bench_mem_copy_mixed.svg --workload 'mixed_*' --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_large.csv \
  --metric throughput --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_large_repeat.csv \
  --metric throughput --compare balanced_5 custom_5 custom_4 memmove
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_seeds.csv \
  --compare balanced_5 custom_5 custom_4 memmove
```

The script writes grouped bars next to the CSV. Bar tops and labels show measured means;
whiskers show the minimum and maximum batch values, and bold labels mark the best mean in each
workload. Each panel uses a zoomed linear scale; an axis break marks a nonzero baseline.
Lower latency is better (`ns/call`); higher throughput is better (`GB/s`).
`--compare A B` shows `100 × (mean A / mean B − 1)` under each group. Negative numbers
favor A for latency; positive numbers favor A for throughput. List more baselines after B
for additional comparisons. Add `--only-compared` to rescale the plot to the listed variants.
`--average-runs` groups workloads that differ only by `_layout_ID` or `_seedN`, giving each
run mean equal weight even when calibration chose different batch sizes. The whiskers then
show the minimum and maximum **run means**, rather than individual batches.
The full latency plot starts with the six mixed workloads. The mixed-only plot is a closer
view of those same CSV samples. Pass `--workload 'runtime_hot_aligned_*'` to plot only matching
workloads.

<details>
<summary>Choosing custom_5: six code layouts</summary>

[Candidate comparison](results/bench_mem_copy_selection.svg) ·
[Raw samples](results/bench_mem_copy_selection.csv)

A separate tuning run rotated six implementations through the same six instruction
addresses for each call site. The 16 shift kernels and the mixed kernel of each variant
were byte-identical across layouts. The `custom_4` and `custom_5` kernels also matched the
Release benchmark byte for byte. The mixed kernel shrank from 1,836 to 1,004 instruction
bytes. Clang emitted no external calls or vector stack spills in any of the 22 `custom_5`
benchmark kernels, including the four constant sizes.

The temporary driver used a 2.5 ms calibration target, one rotation and no cooldown.
Each shift case has 18 runs (three seeds × six layouts), and each mixed case has six
(seed 41 × six layouts). Compare variants within this experiment. The main reports above
use a longer calibration target and include libc.

| Candidate | Difference from `custom_5` |
| --- | --- |
| `wide` | Always stage 256 B for 129–256 B, with a 0–15 B forward alignment adjustment above 256 B. |
| `tier_192` | Add a 161–192 B class and align the interior for 193–256 B outside the known-shift path. |
| `tier_96` | Also split 65–96 B from 97–128 B outside the known-shift path. |
| `distance` | Like `tier_192`, but check the displacement at runtime, too. |

`custom_5` averaged 13.886 ns/shift against 15.932 for `custom_4`, with a 12.5–13.4%
reduction across layouts. The candidates were close on the array call sites. `wide`
was faster on mixed random and dense copies, but its extra loads and stores cost
latency on repeated 129–160 B copies and on the hot trace. The extra size classes
helped some repeated sizes but cost more on dense and mixed overlap traces.

```sh
pixi run --locked python tool/bench_generate_svg.py bench/results/bench_mem_copy_selection.csv \
  --average-runs --compare custom_5 custom_4 wide
```

</details>

<details>
<summary>Mixed random diagnosis</summary>

[Earlier `balanced_5` measurements](results/bench_mem_copy_seeds.svg) · [Raw samples](results/bench_mem_copy_seeds.csv)

`--mixed-random` runs the following controls with ten rotations (70 rounds in this report,
80 with `shift_4`). All copies use the same two disjoint 8 KiB buffers. The generator cycles
through sixteen 512-byte slots and chooses two offsets in 0–31 B within each slot. All
variants replay the same precomputed operations. The seed 41 trace copies 1,522,565 bytes
in 16,384 calls. The generator and the reference checks run outside the timed interval.

Giving each of the five random seeds equal weight, `custom_5` averaged **6.381 ns/copy**,
`custom_4` 8.072, `balanced_5` 8.095 and `memmove` 10.142. On seed 41, grouping the
same operations by size changed the `balanced_5` gap to `custom_5` from +26.2% to −4.3%.
Repeating the short hot trace across the full descriptor buffer also favored `balanced_5`
(−8.9%).

| Control | Change from the random trace |
| --- | --- |
| Random, seeds 41–45 | Change only the initial state of the generator. |
| Hot / hot expanded | Replay the first 64 operations from 64 descriptors or tile them across all 16,384 descriptors (1.5 vs 384 KiB). |
| Group small / medium / all | Group copies by size for ≤128 B, >128 B, or all sizes. Move entire `(dst, src, size)` triples, leaving all other operations in place. |
| Group 129+160 | Group only 129 and 160 B, which now share a size class in both `custom_3` and `custom_4`. Also measured together with grouping the small copies. |
| Medium unaligned src / dst | For 129, 160 and 256 B, add one byte to 8-byte aligned source or destination offsets, respectively. |

```sh
build/bin/bench_mem_copy --mixed-random --csv random.csv
build/bin/bench_mem_copy --mixed-random --cooldown-ms 0 --csv random_continuous.csv
pixi run --locked python tool/bench_generate_svg.py random.csv --compare balanced_5 custom_5 custom_4 memmove
```

</details>

<details>
<summary>Historical custom_4 experiments and plots</summary>

### Checking the custom_4 dispatch against the previous one

[Summary across layouts](results/bench_mem_copy_dispatch_summary.svg) ·
[Five seeds × four layouts](results/bench_mem_copy_dispatch_layout.svg) ·
[All mixed controls](results/bench_mem_copy_dispatch.svg) · [CSV](results/bench_mem_copy_dispatch.csv)
· [Full latency comparison](results/bench_mem_copy_before_after.svg) ·
[CSV](results/bench_mem_copy_before_after.csv)

For this experiment `previous_4` is the earlier `custom_4`, with a separate 129–144 B
case and a choice between 112 and 128 interior bytes. A temporary benchmark compiled
both versions together with `custom_3` and `memmove`. The full latency comparison uses
eight rounds and a 25 ms cooldown. The mixed comparison uses 40 rounds per layout and
no cooldown. It includes the overlap and extended traces alongside the random controls.

On the random trace, `custom_4` beat `previous_4`, `custom_3` and `memmove` in all 20
seed/layout combinations. Its mean was 7.588 ns/copy vs 8.249, 8.017 and 9.854 respectively.
The short trace changed by +0.9% vs `previous_4`, overlap by −3.3%, and extended by −0.3%.
Overlap was less consistent: the separate eight-round run showed +7.4%. The main fixed-size
trade-off was 129 B, where the previous dispatch staged fewer lanes. Unaligned latency rose
from 2.789 to 3.073 ns/copy (+10.2%) in the same executable.

The following offsets are relative to the executable image. Each pair of layouts swaps
the two `custom_4` loops. For each implementation we verified that its loop was identical
byte for byte across all four layouts and matched the corresponding standalone build.

| Layout | `custom_3` | `previous_4` | `custom_4` |
| --- | ---: | ---: | ---: |
| A | `0x5ca8` | `0x7488` | `0x6070` |
| B | `0x5ca8` | `0x6070` | `0x7488` |
| C | `0x60c0` | `0x7070` | `0x6488` |
| D | `0x60c0` | `0x6488` | `0x7070` |

```sh
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_dispatch.csv \
  bench/results/bench_mem_copy_dispatch_summary.svg --average-runs \
  --compare custom_4 previous_4 custom_3 memmove
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_dispatch.csv \
  --compare custom_4 previous_4
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_dispatch.csv \
  bench/results/bench_mem_copy_dispatch_layout.svg --workload 'mixed_random_*' \
  --compare custom_4 previous_4 --only-compared
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_before_after.csv \
  --compare custom_4 previous_4
```

### Alignment alternatives

[Candidate sweep](results/bench_mem_copy_alignment.svg) · [CSV](results/bench_mem_copy_alignment.csv)
· [Two-pointer check across layouts](results/bench_mem_copy_pointers_mixed.svg) ·
[CSV](results/bench_mem_copy_pointers_mixed.csv) · [Full latency comparison](results/bench_mem_copy_pointers.svg)
· [CSV](results/bench_mem_copy_pointers.csv)

The sweep used a temporary driver with 12 variants, 12 rounds, no cooldown, and 4- and
64-byte function alignment. It used the same mixed operation descriptors for every variant.
Hot, random, overlap and dense used seeds 41–43; dense spans 1–256 B uniformly. Group small
used seed 41. For repeated sizes the driver fixed the length at runtime and cycled through
16 descriptors spaced 512 bytes apart. Compare timings within each experiment, since the
driver and code placement also affect latency.

| Candidate | Change to the 129–256 B path |
| --- | --- |
| `pointers` | Use the direct path only when both pointers are 8-byte aligned. |
| `edges` | Require an aligned destination start and end. |
| `words` | Require both pointers and the length to be multiples of eight. |
| `short_dst`, `short_edges`, `short_words` | Specialize the 112-byte interior under the destination-only, edges or words rule. |
| `rounded` | Like `short_words`, but select the remaining copy sizes by aligned interior length. |
| `eight` | Like `words`, but stage eight interior lanes for 129–144 B. |

`short_dst` recovered 14.1% on unaligned 129 B but cost 3.8% on random copies. The
`pointers` follow-up used the four layouts above with `custom_4` in the `previous_4` slot
and `pointers` in the `custom_4` slot. It used 16 rounds per mixed workload, eight in the
full latency run, and no cooldown. The two-pointer check saved 3.6% on random copies but
cost 7.9%, 12.2% and 10.6% on overlapping left shifts of 129, 192 and 256 B respectively.
These results favored the shared 129–160 B size class with a destination-only check.

```sh
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_alignment.csv \
  --average-runs --compare short_dst custom_4
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_pointers_mixed.csv \
  --average-runs --compare pointers custom_4
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_pointers.csv \
  --compare pointers custom_4
```

### Historical layout experiment (previous dispatch)

[Seeds and code layout](results/bench_mem_copy_random_layout.svg) ·
[All controls](results/bench_mem_copy_random.svg) · [Raw samples](results/bench_mem_copy_random.csv)

In these historical plots `custom_4` denotes `previous_4` from the comparison above.
Only 160 and 256 B used the alignment check, so the offset controls covered those two sizes.
The CSV combines four runs, adding the code layout and cooldown before each
`_seed` suffix. The diagnostic build placed the `custom_3` and `custom_4` mixed loops at
image offsets `0x60c0` and `0x6488`. For the original-layout control, we reordered other
functions in the compiler's assembly output to restore offsets `0x5ca8` and `0x6070` from
the initial benchmark. The two measured loops were byte-identical across builds; the
buffers and trace also kept their image offsets. The layout labels describe these binaries,
not a property guaranteed by the compiler. These are timing measurements, not hardware
branch-miss counts.

```sh
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_random.csv \
  --compare custom_4 custom_3
pixi run python tool/bench_generate_svg.py bench/results/bench_mem_copy_random.csv \
  bench/results/bench_mem_copy_random_layout.svg --workload 'mixed_random_*' \
  --compare custom_4 custom_3 --only-compared
```

</details>

## Structure of Arrays

```sh
CXX=clang++ cmake -S . -B build/soa -DCMAKE_BUILD_TYPE=Release
cmake --build build/soa --target bench_soa
build/soa/bin/bench_soa
```

[`bench_soa.cc`](bench_soa.cc) compares AoS with tightly packed columns and
Odin's staggered layout. Both SOA variants use the same `cx_restrict` update
kernel. The homogeneous case increments every `f32`; the particle case updates
positions from velocities without accessing IDs or flags. The growth case
includes allocation, doubling capacity at 25% occupancy, and release or reset.

One Apple M1 Pro run, macOS ARM64, Clang 23.1.7, `-O3 -DNDEBUG`, two balanced
rotations. Mean ns/row; lower is better. The cost of the packed layout depends
strongly on column stride and number of columns accessed together.

| Workload | Rows | AoS | Packed SOA | Staggered SOA |
| --- | ---: | ---: | ---: | ---: |
| Particles | 4096 | 0.478 | 0.315 | 0.318 |
| 16 fields | 1024 | 1.455 | 1.606 | 1.601 |
| 16 fields | 1152 | 1.445 | 1.593 | 1.589 |
| 16 fields | 4096 | 1.540 | 20.929 | 2.102 |
| 32 fields | 4096 | 3.070 | 48.681 | 4.018 |

Flat `f32` interleaving, ns/frame. `auto` is the compiler-vectorized loop;
`4x4` is the reference block transpose. The Apple Silicon path in `interleave`
groups stores by frame for 6 and 8 channels. For 2–4 channels the compiler
already emits NEON `ld2`/`ld3`/`ld4` and `st2`/`st3`/`st4` for the two directions.

| Channels | Frames | Scalar | Auto | 4×4 | `interleave` |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 6 | 128 | 1.082 | 0.601 | 0.534 | 0.453 |
| 6 | 1024 | 0.992 | 0.612 | 0.550 | 0.459 |
| 8 | 128 | 1.441 | 0.816 | 0.736 | 0.738 |
| 8 | 1024 | 1.334 | 0.819 | 0.671 | 0.670 |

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
