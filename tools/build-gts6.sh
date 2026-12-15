#!/usr/bin/env bash
# Build "Grand Theft Simple 6" - the no-libc game bundle.
#
# Not a normal mkapp bundle: gts6 links no SDK, no libc and no libm at all.
# It is a bare -nostdlib static ELF that talks to the window server through
# src/ipc.h's text protocol with raw x86-64 syscalls, and brings its own
# memset/memcpy/sin/cos table. Built for bytes: -Oz -fno-inline -fno-builtin
# with a stripped, garbage-collected link.
#
#   tools/build-gts6.sh          build + stage the bundle
#   tools/build-gts6.sh size     print the byte count only
set -eu
cd "$(dirname "$0")/.."
ZIG=${ZIG:-}
if [ -z "$ZIG" ]; then
    if command -v zig >/dev/null 2>&1; then ZIG=zig
    else
        for c in /c/Users/saket/AppData/Local/Microsoft/WinGet/Packages/zig.zig_*/zig-x86_64-windows-*/zig.exe; do
            [ -x "$c" ] && ZIG="$c" && break
        done
    fi
fi
[ -n "$ZIG" ] || { echo "error: zig not found" >&2; exit 1; }
DEST=stage/usr/share/mystic/apps/gts6
mkdir -p "$DEST"
"$ZIG" cc -target x86_64-linux-musl -Oz -fno-inline -fno-builtin \
    -fno-ident -fmerge-all-constants \
    -ffunction-sections -fdata-sections -nostdlib -static \
    -fno-stack-protector -fomit-frame-pointer \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -mllvm -enable-machine-outliner=always \
    -Isrc -Isrc/client -Wl,--gc-sections -Wl,-s -Wl,--build-id=none \
    -o "$DEST/bin" src/client/apps/gts6.c
chmod +x "$DEST/bin"
[ -f "$DEST/manifest" ] || cat > "$DEST/manifest" <<'M'
name = Grand Theft Simple 6
desc = Top-down crime game, its own process
exec = bin
M
size=$(stat -c %s "$DEST/bin" 2>/dev/null || wc -c < "$DEST/bin")
echo "gts6: $size bytes -> $DEST/bin"
