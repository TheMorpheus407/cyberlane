# native/script and native/server in the build of the host's modules (CMakeLists.txt here), until the main build has
# them. What is not written yet is left out: viewDecoder.cpp needs schema.cpp's body.
file(GLOB script_sources CONFIGURE_DEPENDS "${NATIVE}/script/*.cpp")
if(NOT EXISTS "${NATIVE}/script/schema.cpp")
  list(FILTER script_sources EXCLUDE REGEX "/viewDecoder\\.cpp$")
endif()
add_library(cl_script STATIC ${script_sources})
target_link_libraries(cl_script PUBLIC cl_base cl_lua)

cl_host_tests(script cl_script)

# native/server: what can be built before the declarations of native/sim, protocol, bots and league exist (the
# client of the accounts service).
add_library(cl_server STATIC "${NATIVE}/server/accounts.cpp")
target_link_libraries(cl_server PUBLIC cl_net cl_base)
cl_host_tests(server cl_server)
