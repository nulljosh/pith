#!/bin/sh
# Puts pith into a Joshua Tree checkout: apply.sh ../joshuatree
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "$1"
git apply "$here/joshuatree.patch"
mkdir -p third_party/pith
cp "$here"/include/* "$here"/../src/*.hpp "$here/archive.hpp" third_party/pith/
cp "$here/pith_pi.cpp" user/
