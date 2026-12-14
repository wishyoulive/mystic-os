#!/usr/bin/env bash
# ============================================================
#  tools/ci.sh - the checks that need no VM
#
#    ./tools/ci.sh        (or: bash tools/ci.sh)
#
#  Everything here runs on a build host with python3 and a C compiler. It is the
#  same set the GitHub workflow runs, kept in a script so it can be run locally
#  and from CI without duplicating the list:
#
#    1. every python tool parses
#    2. every shell tool passes bash -n
#    3. the desktop and the main apps compile for the musl target (needs zig)
#    4. the host harnesses pass: window geometry, YUV conversion, the document
#       editing core, RFC 3986 URL resolution, the signing self-test
#
#  What it deliberately does NOT do is boot: guest behaviour is checked by
#  tools/smoke.sh, which needs QEMU.
# ============================================================
set -u
cd "$(dirname "$0")/.." || exit 1

PY=${PYTHON:-python3}
command -v "$PY" >/dev/null 2>&1 || PY=python
fail=0
step() { printf '\n==> %s\n' "$*"; }
bad()  { printf 'FAIL: %s\n' "$*"; fail=1; }

step "python tools parse"
for f in tools/*.py; do
    "$PY" -m py_compile "$f" || bad "$f does not parse"
done

step "shell tools parse"
for f in tools/*.sh tools/tests/*.sh image.sh run.sh stage/init; do
    [ -f "$f" ] || continue
    bash -n "$f" || bad "$f has a syntax error"
done

ZIG="${ZIG:-}"
if [ -z "$ZIG" ]; then
    if command -v zig >/dev/null 2>&1; then ZIG=zig
    elif command -v zig.exe >/dev/null 2>&1; then ZIG=zig.exe
    fi
fi

if [ -n "$ZIG" ]; then
    step "desktop and apps compile for x86_64-linux-musl"
    tmp=$(mktemp -d)
    for src in src/main.c src/wmsrv.c src/font.c src/office.c src/img.c \
               src/client/apps/web.c src/client/apps/docview.c \
               src/client/apps/vlcplay.c; do
        "$ZIG" cc -target x86_64-linux-musl -Os -Isrc -Isrc/client \
            -Wall -Wextra -Wno-unused-parameter -c "$src" -o "$tmp/x.o" \
            || bad "$src does not compile"
    done
    rm -rf "$tmp"
else
    echo "==> zig not found: compile step skipped (set ZIG= to run it)"
fi

CC=${CC:-}
if [ -z "$CC" ]; then
    if [ -n "$ZIG" ]; then CC="$ZIG cc"
    elif command -v cc >/dev/null 2>&1; then CC=cc
    fi
fi

run_test() {
    name=$1; src=$2; shift 2
    if [ -z "$CC" ]; then echo "  (no compilers: $name skipped)"; return; fi
    out=$(mktemp -d)
    # shellcheck disable=SC2086
    $CC -Os -Isrc -Isrc/client -o "$out/t" "$src" "$@" 2>/dev/null || {
        echo "  FAIL  $name (does not build)"; fail=1; rm -rf "$out"; return; }
    line=$("$out/t" 2>&1 | tail -1)
    echo "  $name: $line"
    case "$line" in
        *"0 failures"*) ;;
        *) echo "  FAIL  $name: $line"; fail=1 ;;
    esac
    rm -rf "$out"
}

step "host harnesses"
run_test "window geometry" tools/tests/wmgeom.c
run_test "YUV conversion"  tools/tests/yuv.c
run_test "doc editing"     tools/tests/docedit.c
run_test "URL resolution"  tools/tests/weburl.c

step "signing self-test"
"$PY" tools/sign-index.py selftest >/dev/null && echo "  ok" || bad "sign-index selftest"

step "TLS 1.3 client (local openssl s_server)"
if command -v openssl >/dev/null 2>&1; then
    tlog=$(mktemp -d)
    if bash tools/tests/tls13.sh >"$tlog/log" 2>&1; then
        tail -n 1 "$tlog/log"
    else
        cat "$tlog/log"
        bad "tools/tests/tls13.sh failed"
    fi
    rm -rf "$tlog"
else
    echo "  (openssl not found: TLS 1.3 host test skipped)"
fi

echo
if [ "$fail" = 0 ]; then
    echo "ci: all host checks passed"
else
    echo "ci: FAILURES above"
fi
exit "$fail"
