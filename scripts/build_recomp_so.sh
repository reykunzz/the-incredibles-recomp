#!/usr/bin/env bash
set -euo pipefail

# Build all generated C chunks from DolRecomp into libGIQE78_recomp.so (arm64-v8a).
# Usage: bash scripts/build_recomp_so.sh [jobs]

GEN_DIR="build/recomp_c/generated"
CHUNKS_DIR="$GEN_DIR/chunks"
OBJ_DIR="build/recomp_obj"
OUT_DIR="build/recomp_out"
OUT_SO="$OUT_DIR/libGIQE78_recomp.so"
JOBS="${1:-$(nproc 2>/dev/null || echo 4)}"

if [ ! -d "$CHUNKS_DIR" ]; then
  echo "Error: $CHUNKS_DIR tidak ditemukan. Jalankan dolrecomp dulu."
  exit 1
fi

mkdir -p "$OBJ_DIR" "$OUT_DIR"

CFLAGS=(-O2 -fPIC -Wno-everything -Ilib/DolRecomp/src -I"$GEN_DIR")

echo "=== Compiling ABI shim ==="
clang "${CFLAGS[@]}" -c standalone/src/recomp_abi.c -o "$OBJ_DIR/recomp_abi.o"

echo "=== Compiling generated.c ==="
if [ -f "$GEN_DIR/generated.c" ]; then
  clang "${CFLAGS[@]}" -c "$GEN_DIR/generated.c" -o "$OBJ_DIR/generated.o" ||     echo "Warning: generated.c skipped (may require full runtime dispatch symbols)"
fi

echo "=== Compiling 177 chunks with $JOBS jobs (incremental) ==="
export OBJ_DIR GEN_DIR
find "$CHUNKS_DIR" -maxdepth 1 -name "*.c" | sort | xargs -P "$JOBS" -I {} bash -c '
  src="$1"
  base="$(basename "$src" .c)"
  obj="$OBJ_DIR/$base.o"
  if [ -f "$obj" ] && [ "$obj" -nt "$src" ]; then
    exit 0
  fi
  clang -O2 -fPIC -Wno-everything -Ilib/DolRecomp/src -I"$GEN_DIR" -c "$src" -o "$obj"
  echo "  [OK] $base.o"
' _ {}

echo "=== Linking $OUT_SO ==="
OBJS=("$OBJ_DIR"/recomp_abi.o)
[ -f "$OBJ_DIR/generated.o" ] && OBJS+=("$OBJ_DIR/generated.o")
while IFS= read -r -d '' f; do
  OBJS+=("$f")
done < <(find "$OBJ_DIR" -maxdepth 1 -name "chunk_*.o" -print0 | sort -z)

# Note: undefined runtime dispatch/hardware symbols are intentionally allowed
# here until ModernGekko/GXRuntime host symbols are linked in.
clang -shared -fPIC -Wl,--unresolved-symbols=ignore-all "${OBJS[@]}" -lm -o "$OUT_SO"

ls -lh "$OUT_SO"
file "$OUT_SO" 2>/dev/null || true
echo ""
echo "Selesai! Copy ke folder Download agar bisa di-import dari Android Launcher:"
echo "  cp $OUT_SO ~/storage/downloads/"
