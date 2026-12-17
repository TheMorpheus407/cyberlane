# What port/check.sh needs to know of native/third_party (sourced by it; kept by port-host with the directory).
# Lua is built as C++ (its errors unwind the host's C++ frames), musl's math as C; both without our warnings and with
# the floating-point flags of native/. native/third_party/CMakeLists.txt does the same for the main build.

# Every file may meet lua.h through native/script/vm.h's users: the paths cost nothing where they are not used.
third_party_flags() {  # <module> <the modules it builds on>
  echo "-DCL_LUACONF -isystem native/third_party/lua -isystem native/third_party/cl"
}

# A test of a module that uses the script host links Lua and musl's math.
third_party_sources() {  # <module> <the modules it builds on>
  case " $2 $1 " in
    *" script "*) find native/third_party/lua native/third_party/musl-math -name '*.c' ;;
  esac
}

third_party_compile() {  # <source> <object>
  case "$1" in
    native/third_party/lua/*.c)
      "${CL_CHECK_CXX:-clang++}" -x c++ -std=c++20 -O1 -w -ffp-contract=off -fno-fast-math -DCL_LUACONF -Inative/third_party/lua -Inative/third_party/cl -c "$1" -o "$2" ;;
    native/third_party/musl-math/*.c)
      "${CC:-clang}" -std=c11 -O1 -w -ffp-contract=off -fno-fast-math -Dhidden= -Inative/third_party/cl -c "$1" -o "$2" ;;
    *) echo "native/third_party/check.inc.sh does not know how to compile $1" >&2; return 1 ;;
  esac
}
