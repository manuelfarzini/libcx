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
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

### compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

### Compiler flags
set(CFLAGS "")
set(CFLAGS_DEBUG -g -O0 -D_DEBUG)
set(CFLAGS_RELEASE -O3 -DNDEBUG)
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

### Define source files
file(GLOB CXX_SOURCES "src/*.cpp" "src/*.cc")

### Define target
add_executable(${PROJECT_NAME} ${CXX_SOURCES})

### Include headers
target_include_directories(${PROJECT_NAME} PRIVATE include)
target_include_directories(${PROJECT_NAME} PRIVATE extern)
target_include_directories(${PROJECT_NAME} PRIVATE /opt/homebrew/include)
target_include_directories(${PROJECT_NAME} PRIVATE /Users/manuelfarzini/Personal/dev/opt)

### Apply cflags to target
target_compile_options(${PROJECT_NAME} PRIVATE ${CFLAGS})
target_compile_options(${PROJECT_NAME} PRIVATE
  $<$<CONFIG:Debug>:${CFLAGS_DEBUG}>
  $<$<CONFIG:Release>:${CFLAGS_RELEASE}>
)

### Apply LLVM libc++ config (macOS+Clang)
use_llvm_libcxx(${PROJECT_NAME})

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
  libcx_add_test(test_array_local include/libcx/arr/test_array.cc)
  target_compile_definitions(test_array_local PRIVATE
    CX_TEST_DYNAMIC_ARRAY CX_TEST_INLINE_ARRAY CX_TEST_STATIC_ARRAY
    CX_TEST_SLICE CX_TEST_MULTI_ARRAY
  )
endif()
