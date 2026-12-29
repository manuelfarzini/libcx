Educational and experimental alternative for the C++ standard library.

libcx is header-only and requires Clang in C++23 mode or newer on 64-bit macOS,
Linux, and Windows. Use `clang++` on macOS and Linux, or `clang-cl` with the
Microsoft toolchain and Windows SDK on Windows.

Add `include/` to the include path, or link the CMake interface target `libcx`.
The active modules are [base](include/libcx/base/) and the
[benchmark runner](include/libcx/bench/). Earlier modules, tests and benchmarks
are archived in [include/libcx/__old](include/libcx/__old/).

- [C+ specification](SPEC.md)
- [Tests and build setup](test/README.md)
- [Benchmarks](bench/README.md)
