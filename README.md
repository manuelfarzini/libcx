Educational and experimental alternative for the C++ standard library.

libcx is header-only and requires Clang in C++23 mode or newer on 64-bit macOS,
Linux, and Windows. Use `clang++` on macOS and Linux, or `clang-cl` with the
Microsoft toolchain and Windows SDK on Windows.

Add `include/` to the include path, or link the CMake interface target `libcx`.
The interface target supplies the platform's thread flags where needed. Direct
builds on POSIX should use `-pthread` when using threading or synchronized pools.

- [C+ specification](SPEC.md)
- [Tests and build setup](test/README.md)
- [Benchmarks](bench/README.md)
