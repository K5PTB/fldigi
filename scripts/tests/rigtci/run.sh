#!/bin/sh

# Builds and runs the tci_macro_check() test with the system C++ compiler.
# Not part of "make check". Exit status 0 = every case passed.
# Usage: scripts/tests/rigtci/run.sh

set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../.." && pwd)
out=${TMPDIR:-/tmp}/tci_macro_check_test.$$
trap 'rm -f "$out"' EXIT

${CXX:-g++} -std=c++11 -Wall -Wextra -I"$top/src/include" \
	"$top/src/rigcontrol/tci_macro.cxx" "$here/tci_macro_check_test.cpp" \
	-o "$out"
"$out"
