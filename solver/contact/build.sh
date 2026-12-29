#!/usr/bin/env bash
# Build against the same optimized MOOSE tree and active libMesh environment as hc_moose.
set -euo pipefail
: "${MOOSE_DIR:?Set MOOSE_DIR to the built MOOSE source tree}"
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-"$here/build"}
mkdir -p "$out"
incs=("-I$MOOSE_DIR/framework/contrib/gtest")
for dir in framework modules/contact modules/solid_mechanics modules/ray_tracing; do
  incs+=("-I$MOOSE_DIR/$dir/build/header_symlinks")
done
for dir in "$MOOSE_DIR"/framework/contrib/*/include; do incs+=("-I$dir"); done
# MOOSE can retain registered factories after closing the dynamic library.
# Keep their code mapped until process exit, including on MPI ranks.
read -ra flags <<<"$(libmesh-config --cppflags --include)"
"$(libmesh-config --cxx)" -std=c++17 -include MooseConfig.h -fPIC -O2 -shared -Wl,-z,nodelete "${incs[@]}" "${flags[@]}" \
  "$here/GmpContact.C" -o "$out/libgmp_contact-opt.so" \
  -L"$MOOSE_DIR/modules/contact/lib" -lcontact-opt -L"$MOOSE_DIR/framework" -lmoose-opt
printf "dlname='libgmp_contact-opt.so'\n" >"$out/libgmp_contact-opt.la"
