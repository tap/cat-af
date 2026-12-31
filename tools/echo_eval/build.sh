#!/bin/sh
set -eu
src=$(cd "$(dirname "$0")"/../.. && pwd)
b=${BUILD:-/tmp/build}
dep=${CATENAE:-$src/../catenae}
"${CXX:-g++}" -O3 -std=c++17 -DNDEBUG -fno-exceptions -fno-rtti -ffp-contract=off -I"$b/catenae/generated/include" -I"$dep/include" -I"$src/include" "$src/tools/echo_eval/${1:-run}.cpp" "$b"/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o "$b"/libcat_af.a "$b"/catenae/libcatenae.a -o "${2:-./echo-eval}"
