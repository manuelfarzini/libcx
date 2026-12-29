#-- UTILS --#

function(use_llvm_libcxx tgt)
  if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(LLVM_HOME "/opt/homebrew/opt/llvm")
    set(LIBCXX_INC   "${LLVM_HOME}/include/c++/v1")
    set(LIBCXX_LIBDIR "${LLVM_HOME}/lib/c++")
    set(LIBCXX_DYLIB "${LIBCXX_LIBDIR}/libc++.1.dylib")
    set(LIBCXXABI_DYLIB "${LIBCXX_LIBDIR}/libc++abi.1.dylib")
    if(EXISTS "${LIBCXX_INC}")
      target_compile_options(${tgt} PRIVATE
        -isystem "${LIBCXX_INC}"
      )
    endif()
    if(EXISTS "${LIBCXX_DYLIB}")
      target_link_options(${tgt} PRIVATE
        "-L${LIBCXX_LIBDIR}"
        "-Wl,-rpath,${LIBCXX_LIBDIR}"
      )
      if(EXISTS "${LIBCXXABI_DYLIB}")
        target_link_libraries(${tgt} PRIVATE
          "${LIBCXX_DYLIB}"
          "${LIBCXXABI_DYLIB}"
        )
      else()
        target_link_libraries(${tgt} PRIVATE
          "${LIBCXX_DYLIB}"
        )
      endif()
    endif()
  endif()
endfunction()

#-- PROJECT --#

cmake_minimum_required(VERSION 4.2.1)
project(libcx LANGUAGES CXX)
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang)$")
  message(FATAL_ERROR "libcx requires Clang. Set CMAKE_CXX_COMPILER to clang++ or clang-cl.")
endif()
include(CTest)

### C++ standard
if(NOT DEFINED CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 23)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS OFF)

### Output directories
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

### compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

### Compiler flags
set(CFLAGS "")
if(NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  list(APPEND CFLAGS
    -Wall
    -Wextra
    -Wshadow
    -Werror
    -pedantic
    -Weffc++
    -fno-exceptions
    -fno-rtti
  )
else()
  list(APPEND CFLAGS /W4 /permissive-)
endif()

add_library(libcx INTERFACE)
target_include_directories(libcx INTERFACE include)
target_compile_features(libcx INTERFACE cxx_std_23)
find_package(Threads REQUIRED)
target_link_libraries(libcx INTERFACE Threads::Threads)

add_executable(bench_fmt EXCLUDE_FROM_ALL bench/bench_fmt.cc)
target_link_libraries(bench_fmt PRIVATE libcx)
target_compile_options(bench_fmt PRIVATE ${CFLAGS})

add_executable(bench_array_growth EXCLUDE_FROM_ALL bench/bench_array_growth.cc)
target_link_libraries(bench_array_growth PRIVATE libcx)
target_compile_options(bench_array_growth PRIVATE ${CFLAGS})

add_executable(bench_mem_copy EXCLUDE_FROM_ALL bench/bench_mem_copy.cc)
target_link_libraries(bench_mem_copy PRIVATE libcx)
target_compile_options(bench_mem_copy PRIVATE ${CFLAGS})

add_executable(bench_map EXCLUDE_FROM_ALL bench/bench_map.cc)
target_link_libraries(bench_map PRIVATE libcx)
target_compile_options(bench_map PRIVATE ${CFLAGS})

add_executable(bench_soa EXCLUDE_FROM_ALL bench/bench_soa.cc)
target_link_libraries(bench_soa PRIVATE libcx)
target_compile_options(bench_soa PRIVATE ${CFLAGS})

#-- TESTS --#

if(BUILD_TESTING)
  add_custom_target(tests)

  function(libcx_add_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE libcx)
    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
      target_compile_options(${name} PRIVATE /W4 /permissive- /GR-)
    else()
      target_compile_options(${name} PRIVATE -Wall -Wextra -fno-exceptions -fno-rtti)
    endif()
    use_llvm_libcxx(${name})
    add_dependencies(tests ${name})
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  libcx_add_test(test_base test/test_base.cc)
  target_sources(test_base PRIVATE test/test_base_peer.cc)
  libcx_add_test(test_map test/test_map.cc)
  libcx_add_test(test_soa test/test_soa.cc)
  libcx_add_test(test_memory test/test_memory.cc)
  libcx_add_test(test_foundation test/test_foundation.cc)
  set_tests_properties(test_foundation PROPERTIES TIMEOUT 30)
  libcx_add_test(test_dynamic_array test/test_dynamic_array.cc)
  libcx_add_test(test_io test/test_io.cc)
  libcx_add_test(test_string test/test_string.cc)
  libcx_add_test(test_fmt test/test_fmt.cc)
  set_tests_properties(test_io PROPERTIES TIMEOUT 30)
  libcx_add_test(test_array_local include/libcx/arr/test_array.cc)
  target_compile_definitions(test_array_local PRIVATE
    CX_TEST_DYNAMIC_ARRAY CX_TEST_INLINE_ARRAY CX_TEST_STATIC_ARRAY
    CX_TEST_SLICE CX_TEST_MULTI_ARRAY
  )
endif()
