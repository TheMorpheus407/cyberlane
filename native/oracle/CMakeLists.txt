# The oracle's replayer. Included from native/CMakeLists.txt with add_subdirectory(oracle).
# The self-test (check.sh) builds the same sources with plain g++ and does not need this file.
# The replayer's own files are not translated code and are built without the warnings of cl_flags; what includes
# headers of the rules core (sim_core.cpp) gets the floating-point flags, because those headers hold arithmetic.

add_library(cl_oracle STATIC replay.cpp json.cpp)
target_include_directories(cl_oracle PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cl_oracle PUBLIC cxx_std_20)
if(WIN32)
  # fopen and getenv without the C library's "use the _s variant" deprecations (warnings with Clang on Windows).
  target_compile_definitions(cl_oracle PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

# The toy core: what the replayer is tested with, independent of the rules core.
add_executable(oracle_replay_toy toy_core.cpp)
target_link_libraries(oracle_replay_toy PRIVATE cl_oracle)

add_executable(oracle_json_test json_test.cpp)
target_link_libraries(oracle_json_test PRIVATE cl_oracle)

# The replayer of the rules core. It links the rules core WITHOUT sim/math/hash.cpp: sim_core.cpp defines
# createHasher itself, with a tap. Bots and the script host are linked when their modules exist.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sim_core.cpp AND TARGET cl_sim_without_hash)
  add_executable(oracle_replay sim_core.cpp)
  target_include_directories(oracle_replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
  if(MSVC)
    target_compile_options(oracle_replay PRIVATE /fp:precise /utf-8 /permissive- /EHsc /bigobj)
  else()
    target_compile_options(oracle_replay PRIVATE -fno-fast-math -ffp-contract=off)
  endif()
  target_link_libraries(oracle_replay PRIVATE cl_oracle cl_sim_without_hash)
endif()
