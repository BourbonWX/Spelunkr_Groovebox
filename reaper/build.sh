#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Spelunkr Lofi Suite for Reaper: builds spelunkr-lofi (Linux, static) and spelunkr-lofi.exe (Windows, MinGW, static) from
# the Web App's engine and packs each with the script and the guide:
#   sh reaper/build.sh        -> build/lofi/spelunkr-lofi-suite-{linux,windows}.zip
# Needs gcc, x86_64-w64-mingw32-gcc, zip, and build/gen (tools/build.py's generate step, as for the site).
set -e
cd "$(dirname "$0")/.."
[ -f build/gen/felucca_tables.h ] || { echo "lofi: no build/gen (run the generate step first)"; exit 1; }
VERSION=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' firmware/src/felucca.c | head -n 1)
OUT=build/lofi
STUB=$OUT/stub
mkdir -p "$STUB/sys"
# Windows has no processes to fork: hostsim.c's helpers for the tests are never called here
cat > "$STUB/sys/wait.h" <<'EOF'
#pragma once
static inline int fork(void) { return -1; }
static inline int waitpid(int p, int *s, int o) { (void)p; (void)o; if (s) *s = 0; return -1; }
static inline int pipe(int f[2]) { (void)f; return -1; }
#define WIFEXITED(s) 1
#define WEXITSTATUS(s) 0
EOF
FLAGS="-O2 -std=gnu99 -w -ffp-contract=off -static -Ibuild/gen -Ifirmware/src"
gcc $FLAGS "-DFELUCCA_VERSION=\"$VERSION\"" -o "$OUT/spelunkr-lofi" reaper/lofi_cli.c -lm &
x86_64-w64-mingw32-gcc $FLAGS -I"$STUB" "-DFELUCCA_VERSION=\"$VERSION\"" -o "$OUT/spelunkr-lofi.exe" reaper/lofi_cli.c -lm &
wait
for os in linux windows; do
    d="$OUT/pack-$os/Spelunkr Lofi Suite"
    rm -rf "$OUT/pack-$os" "$OUT/spelunkr-lofi-suite-$os.zip"
    mkdir -p "$d"
    cp "reaper/Spelunkr Lofi Suite.lua" reaper/README.md LICENSE "$d/"
    if [ $os = linux ]; then cp "$OUT/spelunkr-lofi" "$d/"; else cp "$OUT/spelunkr-lofi.exe" "$d/"; fi
    (cd "$OUT/pack-$os" && zip -qr "../spelunkr-lofi-suite-$os.zip" "Spelunkr Lofi Suite")
done
ls -la "$OUT"/*.zip
