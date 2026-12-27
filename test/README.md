# libcx tests

Build and run the base suite with Clang, CMake and CTest:

```sh
cmake -S . -B build/clang -DCMAKE_CXX_COMPILER=clang++ -DBUILD_TESTING=ON
cmake --build build/clang --target test_base
ctest --test-dir build/clang -R '^test_base$' --output-on-failure
```

On Windows, use a Visual Studio Developer PowerShell with LLVM and the Windows SDK installed:

```powershell
cmake -S . -B build/clang-cl -T ClangCL -A x64 -DBUILD_TESTING=ON
cmake --build build/clang-cl --config Debug --target test_base
ctest --test-dir build/clang-cl -C Debug -R '^test_base$' --output-on-failure
```

Select one compiler per build directory. Use `--target tests` to build all the suites during
whole-project validation.

The active suites are listed explicitly in `CMakeLists.txt`. They compile directly against
the headers and do not link a libcx archive. `test_foundation` covers typed allocation,
checkpoints, virtual memory, thread context, and pools. Archived sources are not built.

Register each case explicitly with `test_run`. Use `CX_CHECK` for independent checks and
`CX_REQUIRE` when a failure makes the rest of the case unsafe. Both report the case name,
source location, and failed expression. `CX_REQUIRE` returns from the current case only;
keep cleanup active on that path. Return `test_result(state)` from `main`.
