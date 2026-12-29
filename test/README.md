# libcx tests

Build and run the base suite with Clang, CMake and CTest:

```sh
cmake -S . -B build/clang -DCMAKE_CXX_COMPILER=clang++ -DBUILD_TESTING=ON
cmake --build build/clang --target tests
ctest --test-dir build/clang --output-on-failure
```

On Windows, use a Visual Studio Developer PowerShell with LLVM and the Windows SDK installed:

```powershell
cmake -S . -B build/clang-cl -T ClangCL -A x64 -DBUILD_TESTING=ON
cmake --build build/clang-cl --config Debug --target tests
ctest --test-dir build/clang-cl -C Debug --output-on-failure
```

The active base targets are `test_base`, `test_map` and `test_soa`. To run one,
build that target and pass e.g. `-R '^test_soa$'` to CTest.

Define cases with `CX_TEST_DEFINE` in namespace `cx` and register each with
`CX_TEST_CASE` in `main`. Use `cx_assert_hard` for checks that must run in Release too.
