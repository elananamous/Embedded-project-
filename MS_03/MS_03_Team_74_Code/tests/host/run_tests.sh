#!/bin/bash
# Build and run the PC unit tests (needs gcc, e.g. MSYS2). Run from anywhere.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
OUT="$ROOT/build_host"
mkdir -p "$OUT"
CFLAGS="-std=c11 -Wall -Wextra -Werror -I$ROOT/app -I$ROOT -DGRIP_TARGET_UNITS=180"   # tests check the real game target
status=0
gcc $CFLAGS -o "$OUT/test_game_logic" "$HERE/test_game_logic.c" "$ROOT/app/game_logic.c" && "$OUT/test_game_logic" || status=1
gcc $CFLAGS -o "$OUT/test_wav" "$HERE/test_wav.c" "$ROOT/app/wav.c" && "$OUT/test_wav" || status=1
cmake -DIN="$ROOT/net/web_page.html" -DOUT="$OUT/web_page.h" -P "$ROOT/cmake/embed_page.cmake"   && gcc $CFLAGS -I"$OUT" -o "$OUT/test_page_embed" "$HERE/test_page_embed.c" && "$OUT/test_page_embed" "$ROOT/net/web_page.html" || status=1
exit $status
