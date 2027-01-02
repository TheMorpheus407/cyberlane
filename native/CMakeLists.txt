# The C++ game without the engine: every module of native/ as a static library, every test file as its own program.
#
#   native/build.sh                 configure, build and run all tests (see the script for options)
#   port/check.sh <file>            compile and check one file alone, in seconds
#
# Flags are in cmake/flags.txt and the modules with their dependencies in cmake/modules.txt; port/check.sh reads the
# same two files, so that a file is checked exactly as it is built.
cmake_minimum_required(VERSION 3.24)
project(cyberlane_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(CL_TIDY "Run clang-tidy on every file while building" OFF)
option(CL_SANITIZE "Build with the address and undefined-behaviour sanitizers" OFF)
option(CL_LINE_DEBUG_INFO "Debug information of RelWithDebInfo holds functions, files and lines only (-g1), no variables" OFF)
set(CL_LINKER "" CACHE STRING "The linker of the programs, as -fuse-ld takes it (lld, mold); empty: the compiler's own")
# How much more time a test may take than in an ordinary build: its limit in CTest and every budget it checks on the
# machine's clock (test::timeLimit in base/test.h) are multiplied by it. Ordinary builds keep their limits.
set(CL_TEST_TIME_FACTOR 1)
if(CL_SANITIZE)
  set(CL_TEST_TIME_FACTOR 10)
endif()
math(EXPR CL_TEST_TIMEOUT "600 * ${CL_TEST_TIME_FACTOR}")
set(CL_CONTENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../content" CACHE PATH "The content/ directory the tests read")

# ---- a compiler cache ----------------------------------------------------------------------------------------------
# With ccache in front of the compiler (build.sh, or CMAKE_CXX_COMPILER_LAUNCHER) the debug information names the files
# from the root of the repository: the same object then serves every checkout, and none names the files of another one.
if(CMAKE_CXX_COMPILER_LAUNCHER MATCHES "ccache" AND NOT MSVC)
  get_filename_component(CL_REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
  add_compile_options("-ffile-prefix-map=${CL_REPO_DIR}=.")
endif()

# ---- debug information and linker ------------------------------------------------------------------------------------
# What build.sh asks for; whoever configures this directory himself (the package builds) gets neither. 270 programs hold
# the whole game each, and nearly all of their bytes, and of the linker's time, are debug information.
if(CL_LINE_DEBUG_INFO AND NOT MSVC)
  add_compile_options("$<$<CONFIG:RelWithDebInfo>:-g1>")
endif()
if(CL_LINKER AND NOT MSVC)
  add_link_options("-fuse-ld=${CL_LINKER}")
endif()

# ---- flags ---------------------------------------------------------------------------------------------------------
file(STRINGS cmake/flags.txt CL_FLAG_LINES)
set(CL_FLAGS "")
foreach(line IN LISTS CL_FLAG_LINES)
  string(STRIP "${line}" line)
  if(line AND NOT line MATCHES "^#" AND NOT line MATCHES "^-std=")
    list(APPEND CL_FLAGS "${line}")
  endif()
endforeach()

if(MSVC)
  # MSVC (cl.exe) takes none of the flags of flags.txt. Windows builds use Clang with flags.txt instead
  # (Build/ship/windows/build.ps1): MSVC's front end ran out of memory (over 160 GB) on the deeply nested initialiser
  # lists of league/search/genome.cpp and three test files. For MSVC the same rules in its words: floating point as JavaScript rounds it with /fp:precise, under which MSVC 17 fuses no multiply and
  # add (a*b+c is rounded twice: checked on 2026-11-25 with 19.44, no fmadd for ARM64 and no vfmadd for x64 with
  # AVX2; only /fp:contract would fuse them, and /fp:fast is never used); C++20 in conforming mode; sources in UTF-8.
  # The warnings are MSVC's level 3; Clang with flags.txt stays the compiler of record for warnings.
  set(CL_FLAGS /fp:precise /utf-8 /permissive- /Zc:__cplusplus /Zc:preprocessor /EHsc /bigobj /W3)
endif()
add_library(cl_flags INTERFACE)
target_compile_options(cl_flags INTERFACE ${CL_FLAGS})
if(WIN32)
  # Windows, with Clang (Build/ship/windows/build.ps1) or MSVC: plain C library functions (getenv, fopen) without the
  # "use the _s variant" deprecations, which Clang reports as warnings, and windows.h without its min and max macros.
  target_compile_definitions(cl_flags INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # GCC reports the destructor of a std::variant inside a std::vector as "may be used uninitialized" when it
  # inlines deeply (GCC 16, -O2); Clang's flow analysis of the same code is clean. The check stays on for Clang,
  # which is the compiler of the per-file check.
  target_compile_options(cl_flags INTERFACE -Wno-maybe-uninitialized)
  # GCC wants a return after a switch that names every enumerator (a value outside the enum could fall through);
  # the translation writes the switch as the TypeScript has it. Clang checks the same thing and knows the enum.
  target_compile_options(cl_flags INTERFACE -Wno-return-type)
endif()
target_include_directories(cl_flags INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
# Only base/host.cpp reads it. As a flag of every file it would differ between two checkouts, and a compiler cache
# could share nothing between them.
set_source_files_properties(base/host.cpp PROPERTIES COMPILE_DEFINITIONS "CL_CONTENT_DIR=\"${CL_CONTENT_DIR}\"")
if(CL_SANITIZE)
  target_compile_options(cl_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(cl_flags INTERFACE -fsanitize=address,undefined)
endif()
if(CL_TIDY)
  find_program(CL_CLANG_TIDY clang-tidy REQUIRED)
  set(CMAKE_CXX_CLANG_TIDY "${CL_CLANG_TIDY}")
endif()

# ---- third-party code ----------------------------------------------------------------------------------------------
# Lua (C, for native/script) is built without the warnings of cl_flags; native/third_party/CMakeLists.txt defines cl_lua.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/CMakeLists.txt")
  # With the engine's toolchain (no default libraries on the link line) a C program cannot be linked on its own;
  # C is only compiled into libraries here, so the compiler is tried with a library.
  if(CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  endif()
  enable_language(C)
  add_subdirectory(third_party)
endif()

# ---- modules -------------------------------------------------------------------------------------------------------
# The rules core is built with and without its state hasher: the oracle's replayer links a hasher of its own that also
# records the words it is fed (native/oracle/README.md, "The words of the state hash"). Everything else of the core is
# compiled once, for both libraries.
file(GLOB_RECURSE sim_sources CONFIGURE_DEPENDS "sim/*.cpp")
set(sim_sources_without_hash ${sim_sources})
list(FILTER sim_sources_without_hash EXCLUDE REGEX "/sim/math/hash\\.cpp$")
if(sim_sources_without_hash)
  add_library(cl_sim_objects OBJECT ${sim_sources_without_hash})
  target_link_libraries(cl_sim_objects PRIVATE cl_flags)
  add_library(cl_sim_without_hash STATIC $<TARGET_OBJECTS:cl_sim_objects>)
  target_link_libraries(cl_sim_without_hash PUBLIC cl_flags cl_base)
endif()

# A module without a source file yet is an interface library, so that the tree always configures.
file(STRINGS cmake/modules.txt CL_MODULE_LINES)
set(CL_MODULES "")
foreach(line IN LISTS CL_MODULE_LINES)
  if(line MATCHES "^([a-z]+):(.*)$")
    set(module "${CMAKE_MATCH_1}")
    separate_arguments(dependencies UNIX_COMMAND "${CMAKE_MATCH_2}")
    list(APPEND CL_MODULES "${module}")

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${module}/*.cpp")
    list(FILTER sources EXCLUDE REGEX "/base/testMain\\.cpp$")
    # A file that holds a program's `main` is no part of a library (the league's command line).
    list(FILTER sources EXCLUDE REGEX "/league/cli/main\\.cpp$")
    list(TRANSFORM dependencies PREPEND cl_ OUTPUT_VARIABLE dependency_targets)
    if(module STREQUAL "sim" AND TARGET cl_sim_objects)
      list(REMOVE_ITEM sources ${sim_sources_without_hash})
      list(APPEND sources $<TARGET_OBJECTS:cl_sim_objects>)
    endif()
    if(sources)
      add_library(cl_${module} STATIC ${sources})
      target_link_libraries(cl_${module} PUBLIC cl_flags ${dependency_targets})
    else()
      add_library(cl_${module} INTERFACE)
      target_link_libraries(cl_${module} INTERFACE cl_flags ${dependency_targets})
    endif()
  endif()
endforeach()

# Winsock (native/net/platform.cpp on Windows) and the list of network adapters (native/net/lan.cpp).
if(WIN32 AND TARGET cl_net)
  get_target_property(net_type cl_net TYPE)
  if(net_type STREQUAL "INTERFACE_LIBRARY")
    target_link_libraries(cl_net INTERFACE ws2_32 iphlpapi)
  else()
    target_link_libraries(cl_net PUBLIC ws2_32 iphlpapi)
  endif()
endif()

if(TARGET cl_lua AND TARGET cl_script)
  get_target_property(script_type cl_script TYPE)
  if(script_type STREQUAL "INTERFACE_LIBRARY")
    target_link_libraries(cl_script INTERFACE cl_lua)
  else()
    target_link_libraries(cl_script PUBLIC cl_lua)
  endif()
endif()

# The seam to the Unreal client (native/client/view): headers only until native/client is written. Each header must
# compile on its own with the flags of the core.
file(GLOB view_headers CONFIGURE_DEPENDS "client/view/*.h")
set(view_check "${CMAKE_BINARY_DIR}/client_view_check.cpp")
set(view_includes "")
foreach(header IN LISTS view_headers)
  file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}" "${header}")
  string(APPEND view_includes "#include \"${relative}\"\n")
endforeach()
file(GENERATE OUTPUT "${view_check}" CONTENT "${view_includes}")
add_library(cl_client_view_check OBJECT "${view_check}")
target_link_libraries(cl_client_view_check PRIVATE cl_flags)

add_subdirectory(oracle)

# The match server as a program (native/server/program.cc, which no module takes as its own, holds its entry point).
if(TARGET cl_server AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/server/program.cc" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/server/main.cpp")
  add_executable(cyberlane_server server/program.cc)
  target_link_libraries(cyberlane_server PRIVATE cl_server)
endif()

# The league's tools as one program (port/design/port-league.md).
if(TARGET cl_league AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/league/cli/main.cpp")
  add_executable(cl-league league/cli/main.cpp)
  target_link_libraries(cl-league PRIVATE cl_league)
endif()

# The `main` of the test programs.
add_library(cl_test_main STATIC base/testMain.cpp)
target_link_libraries(cl_test_main PUBLIC cl_base)
target_compile_definitions(cl_test_main PUBLIC CL_TEST_TIME_FACTOR=${CL_TEST_TIME_FACTOR})

# ---- tests ---------------------------------------------------------------------------------------------------------
add_executable(cl-desk-fixture tests/client/deskFixture.cc)
target_link_libraries(cl-desk-fixture PRIVATE cl_client)

# native/tests/<module>/**/<name>.test.cpp is one program each. Any other .cpp below native/tests/<module> is shared
# test support (helpers.ts and the like) and is linked into every test of that module.
enable_testing()
foreach(module IN LISTS CL_MODULES)
  file(GLOB_RECURSE test_files CONFIGURE_DEPENDS "tests/${module}/*.cpp")
  set(support_files ${test_files})
  list(FILTER support_files EXCLUDE REGEX "\\.test\\.cpp$")
  list(FILTER test_files INCLUDE REGEX "\\.test\\.cpp$")
  if(support_files)
    add_library(cl_tests_${module}_support STATIC ${support_files})
    target_link_libraries(cl_tests_${module}_support PUBLIC cl_${module} cl_test_main)
    # Test support may use modules above its own too (the client's lagLink loads content through the league's
    # loader): every module one of its includes names is linked after it, for every test that links the support.
    foreach(support_file IN LISTS support_files)
      file(STRINGS "${support_file}" support_includes REGEX "^#include \"[a-z_]+/")
      foreach(line IN LISTS support_includes)
        string(REGEX REPLACE "^#include \"([a-z_]+)/.*" "\\1" used "${line}")
        if(TARGET cl_${used} AND NOT used STREQUAL module)
          target_link_libraries(cl_tests_${module}_support PUBLIC cl_${used})
        endif()
        # And the test support of another module it includes (the client's tape recorder runs the server's test clock).
        if(line MATCHES "^#include \"tests/([a-z_]+)/")
          set(used "${CMAKE_MATCH_1}")
          if(TARGET cl_tests_${used}_support AND NOT used STREQUAL module)
            target_link_libraries(cl_tests_${module}_support PUBLIC cl_tests_${used}_support)
          endif()
        endif()
      endforeach()
    endforeach()
  endif()
  foreach(test_file IN LISTS test_files)
    file(RELATIVE_PATH name "${CMAKE_CURRENT_SOURCE_DIR}/tests" "${test_file}")
    string(REGEX REPLACE "\\.test\\.cpp$" "" name "${name}")
    string(REPLACE "/" "." name "${name}")
    add_executable(t.${name} "${test_file}")
    target_link_libraries(t.${name} PRIVATE cl_${module} cl_test_main)
    if(support_files)
      target_link_libraries(t.${name} PRIVATE cl_tests_${module}_support)
    endif()
    # A test may use modules above its own: every module one of its includes names is linked too.
    file(STRINGS "${test_file}" test_includes REGEX "^#include \"[a-z_]+/")
    foreach(line IN LISTS test_includes)
      string(REGEX REPLACE "^#include \"([a-z_]+)/.*" "\\1" used "${line}")
      if(TARGET cl_${used} AND NOT used STREQUAL module)
        target_link_libraries(t.${name} PRIVATE cl_${used})
        if(TARGET cl_tests_${used}_support)
          target_link_libraries(t.${name} PRIVATE cl_tests_${used}_support)
        endif()
      endif()
    endforeach()
    # Test support of the modules below (the bots' tests use the scenes of the core's tests).
    foreach(lower IN LISTS CL_MODULES)
      if(TARGET cl_tests_${lower}_support AND NOT lower STREQUAL module)
        get_target_property(uses cl_${module} LINK_LIBRARIES)
        get_target_property(uses_interface cl_${module} INTERFACE_LINK_LIBRARIES)
        if("cl_${lower}" IN_LIST uses OR "cl_${lower}" IN_LIST uses_interface)
          target_link_libraries(t.${name} PRIVATE cl_tests_${lower}_support)
        endif()
      endif()
    endforeach()
    set_target_properties(t.${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    # Tests run from the repository root: paths in them are relative to it.
    add_test(NAME ${name} COMMAND t.${name} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "CL_CONTENT=${CL_CONTENT_DIR}" TIMEOUT ${CL_TEST_TIMEOUT})
  endforeach()
endforeach()

# The writer of the protocol fixtures; its test holds the committed files against what it writes now.
add_executable(cl-protocol-fixtures tests/protocol/writeFixtures.cc)
target_link_libraries(cl-protocol-fixtures PRIVATE cl_protocol cl_league)
add_test(NAME protocol.fixtures.writer COMMAND cl-protocol-fixtures --check)

# ---- formatter -----------------------------------------------------------------------------------------------------
find_program(CL_CLANG_FORMAT clang-format)
if(CL_CLANG_FORMAT)
  file(GLOB_RECURSE format_files CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "*.h" "*.cpp")
  list(FILTER format_files EXCLUDE REGEX "(^|/)(out|third_party|vendor|external)/")
  # The embedded Lua source is generated byte for byte by script/embed.py (see script/platform.txt).
  list(REMOVE_ITEM format_files "script/stdlib.generated.cpp")
  # In parts of 24 files, which run side by side. A part that was in order is checked again when one of its files, the
  # rules or the formatter changed.
  set(format_parts "")
  set(format_stamps "")
  set(format_number 0)
  while(format_files)
    list(SUBLIST format_files 0 24 part_files)
    list(REMOVE_ITEM format_files ${part_files})
    math(EXPR format_number "${format_number} + 1")
    list(APPEND format_parts "format-part-${format_number}")
    add_custom_command(OUTPUT "format-part-${format_number}" COMMAND "${CL_CLANG_FORMAT}" -i ${part_files}
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" COMMENT "Formatting native/, part ${format_number}" VERBATIM)
    set(stamp "${CMAKE_BINARY_DIR}/format/${format_number}.stamp")
    list(APPEND format_stamps "${stamp}")
    list(TRANSFORM part_files PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
    add_custom_command(OUTPUT "${stamp}" COMMAND "${CL_CLANG_FORMAT}" --dry-run -Werror ${part_files}
      COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
      DEPENDS ${part_files} "${CMAKE_CURRENT_SOURCE_DIR}/.clang-format" "${CL_CLANG_FORMAT}"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" COMMENT "Checking the format of native/, part ${format_number}" VERBATIM)
  endwhile()
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/format")
  set_source_files_properties(${format_parts} PROPERTIES SYMBOLIC TRUE)
  add_custom_target(format DEPENDS ${format_parts})
  add_custom_target(format-check DEPENDS ${format_stamps})
endif()
