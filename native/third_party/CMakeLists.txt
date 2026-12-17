# Code of others, vendored (README.md here). Included from the build of native/ with add_subdirectory(third_party).
#
#   cl_lua    Lua (native/third_party/lua) with musl's inexact math (native/third_party/musl-math). Lua is compiled as
#             C++, as it is written to allow: its errors are then exceptions and unwind the C++ frames of the host (the
#             count hook, the view reader, the host function) properly. musl's files stay C. Both are built without the
#             warnings of cl_flags (not our code) and with the floating-point flags of native/ (no contraction, no
#             fast-math): musl's polynomials and Lua's arithmetic must round as they did in WebAssembly.
enable_language(C)

file(GLOB cl_lua_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lua/*.c")
file(GLOB cl_musl_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/musl-math/*.c")
set_source_files_properties(${cl_lua_sources} PROPERTIES LANGUAGE CXX)
# musl marks its internal names `hidden` (features.h of musl, not of the system's C library).
set_source_files_properties(${cl_musl_sources} PROPERTIES COMPILE_DEFINITIONS "hidden=")
add_library(cl_lua STATIC ${cl_lua_sources} ${cl_musl_sources})
set_target_properties(cl_lua PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF CXX_STANDARD 20 CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
# SYSTEM: the macros of lua.h and lauxlib.h use C casts, which the warnings of cl_flags refuse in our files.
target_include_directories(cl_lua SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lua" "${CMAKE_CURRENT_SOURCE_DIR}/cl")
target_compile_definitions(cl_lua PUBLIC CL_LUACONF)
if(WIN32)
  # Windows has no <features.h>, which musl's data headers include: an empty one stands in (cl/windows/features.h).
  target_include_directories(cl_lua PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/cl/windows")
endif()
if(MSVC)
  # /fp:precise does not fuse a multiply and an add in MSVC 17 (native/CMakeLists.txt); MSVC knows no /fp:contract-.
  target_compile_options(cl_lua PRIVATE /fp:precise /w)
else()
  # -U__FP_FAST_FMA: Clang predefines it where the processor fuses (ARM64), and musl's log_data.h and log2_data.h lay
  # out their tables by it. libm.h undefines it ("WebAssembly has no fused multiply-add"), but log_data.c and
  # log2_data.c include no libm.h: on ARM64 the tables were defined without the part log.c and log2.c read, and
  # math.log gave log(2) = 1.04 (seen on ARM64 Windows). On x86-64 nothing predefines it.
  target_compile_options(cl_lua PRIVATE -fno-fast-math -ffp-contract=off -U__FP_FAST_FMA -w)
endif()
if(UNIX)
  target_link_libraries(cl_lua PUBLIC m)
endif()
