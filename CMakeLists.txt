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
set(CMAKE_CXX_COMPILER "/opt/homebrew/opt/llvm/bin/clang++" CACHE FILEPATH "")
project(libcx)
include(CTest)

### C++ standard
set(CMAKE_CXX_STANDARD 26)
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
if(NOT MSVC)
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

#-- NATIVE I/O --#

add_library(libcx_io STATIC lib/io/native.cc lib/io/file_stream.cc)
set_target_properties(libcx_io PROPERTIES OUTPUT_NAME cx_io)
target_include_directories(libcx_io PUBLIC include)
target_compile_features(libcx_io PUBLIC cxx_std_23)
target_compile_options(libcx_io PRIVATE ${CFLAGS})

add_library(libcx_str STATIC lib/str/string.cc)
set_target_properties(libcx_str PROPERTIES OUTPUT_NAME cx_str)
target_include_directories(libcx_str PUBLIC include)
target_compile_features(libcx_str PUBLIC cxx_std_23)
target_compile_options(libcx_str PRIVATE ${CFLAGS})

add_library(libcx_fmt STATIC lib/fmt/fmt.cc lib/fmt/number.cc)
set_target_properties(libcx_fmt PROPERTIES OUTPUT_NAME cx_fmt)
target_link_libraries(libcx_fmt PUBLIC libcx_str libcx_io)
target_compile_options(libcx_fmt PRIVATE ${CFLAGS})

add_custom_target(libs DEPENDS libcx_io libcx_str libcx_fmt)

add_executable(bench_fmt EXCLUDE_FROM_ALL bench/bench_fmt.cc)
target_link_libraries(bench_fmt PRIVATE libcx_fmt)
target_compile_options(bench_fmt PRIVATE ${CFLAGS})

#-- TESTS --#

if(BUILD_TESTING)
  add_custom_target(tests)

  function(libcx_add_test name source)
    add_executable(${name} ${source})
    target_include_directories(${name} PRIVATE include)
    if(MSVC)
      target_compile_options(${name} PRIVATE /W4 /permissive- /GR-)
    else()
      target_compile_options(${name} PRIVATE -Wall -Wextra -fno-exceptions -fno-rtti)
    endif()
    use_llvm_libcxx(${name})
    add_dependencies(tests ${name})
    add_test(NAME ${name} COMMAND ${name})
  endfunction()

  libcx_add_test(test_memory test/test_memory.cc)
  libcx_add_test(test_dynamic_array test/test_dynamic_array.cc)
  libcx_add_test(test_io test/test_io.cc)
  target_link_libraries(test_io PRIVATE libcx_io)
  libcx_add_test(test_string test/test_string.cc)
  target_link_libraries(test_string PRIVATE libcx_str)
  libcx_add_test(test_fmt test/test_fmt.cc)
  target_link_libraries(test_fmt PRIVATE libcx_fmt)
  set_tests_properties(test_io PROPERTIES TIMEOUT 30)
  libcx_add_test(test_array_local include/libcx/arr/test_array.cc)
  target_compile_definitions(test_array_local PRIVATE
    CX_TEST_DYNAMIC_ARRAY CX_TEST_INLINE_ARRAY CX_TEST_STATIC_ARRAY
    CX_TEST_SLICE CX_TEST_MULTI_ARRAY
  )
endif()
