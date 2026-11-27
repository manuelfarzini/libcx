# libcx tests

Build and run the active suites with CMake and CTest:

```sh
CXX=clang++ cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target tests
ctest --test-dir build --output-on-failure
```

The active suites are listed explicitly in `CMakeLists.txt`. They compile directly against
the headers and do not link a libcx archive. `test_foundation` covers typed allocation,
checkpoints, virtual memory, thread context, and pools. Archived sources are not built.

Register each case explicitly with `test_run`. Use `CX_CHECK` for independent checks and
`CX_REQUIRE` when a failure makes the rest of the case unsafe. Both report the case name,
source location, and failed expression. `CX_REQUIRE` returns from the current case only;
keep cleanup active on that path. Return `test_result(state)` from `main`.
