# CMake toolchain: native/ built with the compiler, sysroot and C++ library that Unreal links the game with, so that
# its static libraries can be linked into the Unreal modules. The flags of native/ itself (native/cmake/flags.txt)
# are added by native/CMakeLists.txt as always; this file only says which compiler and which standard library.
#
#   cmake -S native -B <out> -G Ninja -DCMAKE_TOOLCHAIN_FILE=<this file> -DUE_ROOT=<engine>
#
# Unreal 5.8 on Linux compiles with its bundled clang 20 against the libc++ inside that toolchain's sysroot
# (UnrealBuildTool, Platform/Linux/LinuxToolChain.cs: -nostdinc++, the sysroot's include/c++/v1, and libc++.a and
# libc++abi.a from its lib64 at link time). A library built against libstdc++ would not link with it: std::string and
# the containers are other types there. The sysroot's C library is old (Rocky Linux 8), so a program built with it
# also runs on machines whose own libraries are older or laid out differently (NixOS, for one).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT UE_ROOT)
  set(UE_ROOT "$ENV{UE_ROOT}")
endif()
file(GLOB UE_CLANG_DIRS "${UE_ROOT}/Engine/Extras/ThirdPartyNotUE/SDKs/HostLinux/Linux_x64/*_clang-*")
list(LENGTH UE_CLANG_DIRS UE_CLANG_COUNT)
if(NOT UE_CLANG_COUNT EQUAL 1)
  message(FATAL_ERROR "expected exactly one bundled clang toolchain below ${UE_ROOT}, found: ${UE_CLANG_DIRS}")
endif()
set(UE_SYSROOT "${UE_CLANG_DIRS}/x86_64-unknown-linux-gnu")
# Kept for try_compile, which runs in a project of its own.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES UE_ROOT)

set(CMAKE_SYSROOT "${UE_SYSROOT}")
set(CMAKE_C_COMPILER "${UE_SYSROOT}/bin/clang")
set(CMAKE_CXX_COMPILER "${UE_SYSROOT}/bin/clang++")
set(CMAKE_C_COMPILER_TARGET x86_64-unknown-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-unknown-linux-gnu)
set(CMAKE_AR "${UE_SYSROOT}/bin/llvm-ar")
set(CMAKE_RANLIB "${UE_SYSROOT}/bin/llvm-ranlib")

set(CMAKE_CXX_FLAGS_INIT "-nostdinc++ -isystem ${UE_SYSROOT}/include -isystem ${UE_SYSROOT}/include/c++/v1 -fPIC")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld -nodefaultlibs")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld -nodefaultlibs")
# At the end of every link line, in the order UnrealBuildTool uses.
set(CMAKE_CXX_STANDARD_LIBRARIES "${UE_SYSROOT}/lib64/libc++.a ${UE_SYSROOT}/lib64/libc++abi.a -lm -lc -lpthread -lgcc_s -lgcc")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# CMake's compiler checks build a static library, not a program: with -nodefaultlibs a C program (native/ enables C
# for Lua) has no C library on its link line and the check fails (__libc_start_main undefined). The libraries the
# game links and the C++ programs (which carry CMAKE_CXX_STANDARD_LIBRARIES) are not affected.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
