# The host's modules (net, script, server) built and tested on their own, until native/cmake/modules.txt lists
# them and the main build takes them. Then this file is deleted.
#
#   native/tests/net/build.sh --remote <host>        configure, build and run these tests on the build machine
cmake_minimum_required(VERSION 3.24)
project(cyberlane_host LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
get_filename_component(NATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(CL_CONTENT_DIR "${NATIVE}/../content" CACHE PATH "The content/ directory the tests read")
option(CL_SANITIZE "Build with the address and undefined-behaviour sanitizers" OFF)

file(STRINGS "${NATIVE}/cmake/flags.txt" CL_FLAG_LINES)
set(CL_FLAGS "")
foreach(line IN LISTS CL_FLAG_LINES)
  string(STRIP "${line}" line)
  if(line AND NOT line MATCHES "^#" AND NOT line MATCHES "^-std=")
    list(APPEND CL_FLAGS "${line}")
  endif()
endforeach()
add_library(cl_flags INTERFACE)
target_compile_options(cl_flags INTERFACE $<$<COMPILE_LANGUAGE:CXX>:${CL_FLAGS}>)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(cl_flags INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-Wno-maybe-uninitialized>)
endif()
target_include_directories(cl_flags INTERFACE "${NATIVE}")
# Only base/host.cpp reads it (native/CMakeLists.txt says why it is no flag of every file).
set_source_files_properties("${NATIVE}/base/host.cpp" PROPERTIES COMPILE_DEFINITIONS "CL_CONTENT_DIR=\"${CL_CONTENT_DIR}\"")
if(CL_SANITIZE)
  target_compile_options(cl_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(cl_flags INTERFACE -fsanitize=address,undefined)
endif()

file(GLOB base_sources CONFIGURE_DEPENDS "${NATIVE}/base/*.cpp")
list(FILTER base_sources EXCLUDE REGEX "/testMain\\.cpp$")
add_library(cl_base STATIC ${base_sources})
target_link_libraries(cl_base PUBLIC cl_flags)

file(GLOB net_sources CONFIGURE_DEPENDS "${NATIVE}/net/*.cpp")
add_library(cl_net STATIC ${net_sources})
target_link_libraries(cl_net PUBLIC cl_base)
if(WIN32)
  target_link_libraries(cl_net PUBLIC ws2_32)
endif()

if(EXISTS "${NATIVE}/third_party/CMakeLists.txt")
  add_subdirectory("${NATIVE}/third_party" third_party)
endif()

add_library(cl_test_main STATIC "${NATIVE}/base/testMain.cpp")
target_link_libraries(cl_test_main PUBLIC cl_base)
# As in native/CMakeLists.txt: instrumented tests have ten times the time.
set(CL_TEST_TIME_FACTOR 1)
if(CL_SANITIZE)
  set(CL_TEST_TIME_FACTOR 10)
endif()
math(EXPR CL_TEST_TIMEOUT "600 * ${CL_TEST_TIME_FACTOR}")
target_compile_definitions(cl_test_main PUBLIC CL_TEST_TIME_FACTOR=${CL_TEST_TIME_FACTOR})

enable_testing()
function(cl_host_tests module)
  file(GLOB tests CONFIGURE_DEPENDS "${NATIVE}/tests/${module}/*.test.cpp")
  foreach(test_file IN LISTS tests)
    get_filename_component(name "${test_file}" NAME_WE)
    add_executable(t.${module}.${name} "${test_file}")
    target_link_libraries(t.${module}.${name} PRIVATE ${ARGN} cl_test_main)
    set_target_properties(t.${module}.${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    add_test(NAME ${module}.${name} COMMAND t.${module}.${name} WORKING_DIRECTORY "${NATIVE}/..")
    set_tests_properties(${module}.${name} PROPERTIES ENVIRONMENT "CL_CONTENT=${CL_CONTENT_DIR}" TIMEOUT ${CL_TEST_TIMEOUT})
  endforeach()
endfunction()

cl_host_tests(net cl_net)

# The proof programs against the TypeScript game (native/tests/net/proof/README.md). Their files end in .cc so that the
# main build, which takes every .cpp below native/tests/net as test support, leaves them alone.
add_executable(proof_client "${NATIVE}/tests/net/proof/client.cc")
target_link_libraries(proof_client PRIVATE cl_net)
add_executable(proof_server "${NATIVE}/tests/net/proof/server.cc")
target_link_libraries(proof_server PRIVATE cl_net)

if(EXISTS "${NATIVE}/tests/net/script.cmake")
  include("${NATIVE}/tests/net/script.cmake")
endif()
