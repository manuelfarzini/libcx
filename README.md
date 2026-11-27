Educational and experimental alternative for the C++ standard library.

libcx is header-only and uses C++23. Add `include/` to the include path, or link
the CMake interface target `libcx`. The interface target supplies the platform's
thread flags where needed; direct builds on POSIX should use `-pthread` when
using threading or the synchronized pools. No libcx archive is built.

- [Allocation, arenas, context, and pools](MEM.md)
- [Strings and formatting](FMT.md)
- [I/O architecture](IO.md)
- [Tests](test/README.md) and [benchmarks](bench/README.md)
