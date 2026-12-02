#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
OUT="$ROOT/build/aux-controller-615"
mkdir -p "$ROOT/build"

xcrun clang \
  -arch x86_64 \
  -mmacosx-version-min=15.0 \
  -O2 -Wall -Wextra \
  -DNVIDIA_RM_615=1 \
  "$ROOT/source/aux-controller-display.c" \
  -framework IOKit \
  -framework CoreFoundation \
  -o "$OUT"
codesign --force --sign - "$OUT"

BUILT="$(shasum -a 256 "$OUT" | awk '{print $1}')"
SHIPPED="$(shasum -a 256 "$ROOT/payload/aux-controller-615" | awk '{print $1}')"
echo "built:   $BUILT"
echo "shipped: $SHIPPED"
[[ "$BUILT" == "$SHIPPED" ]] || { echo "Reproducible build mismatch."; exit 2; }
echo "Reproducible controller build passed."
