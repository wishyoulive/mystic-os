#!/usr/bin/env bash
# ============================================================
#  tools/tests/tls13.sh - prove the TLS 1.3 client against openssl
#
#  Generates a throwaway CA and a certificate for test.example,
#  runs `openssl s_server` locally and drives tools/tests/tls13.c
#  against it:
#    - TLS 1.3 with each of the three supported cipher suites
#    - a wrong host name is refused by the certificate check
#    - an `openssl s_server -tls1_2` proves the "TLS12:" fallback marker
#      and that the existing TLS 1.2 engine completes the connection
#    - example.com:443 with the bundled CA store if the network is reachable
#
#  Everything is built inside .work/ in the repository and removed on exit.
#  Exits non-zero on any failure.
# ============================================================
set -u
cd "$(dirname "$0")/../.." || exit 1

fail=0
tmp=".work/tls13.$$"
cleanup() {
    if [ -n "${SRV_PID:-}" ]; then
        kill "$SRV_PID" 2>/dev/null
        wait "$SRV_PID" 2>/dev/null
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
mkdir -p "$tmp" || { echo "tls13: cannot create $tmp" >&2; exit 2; }

if ! command -v openssl >/dev/null 2>&1; then
    echo "tls13: openssl not found; skipped"
    exit 0
fi

ZIG="${ZIG:-}"
if [ -z "$ZIG" ]; then
    if command -v zig >/dev/null 2>&1; then ZIG=zig
    elif command -v zig.exe >/dev/null 2>&1; then ZIG=zig.exe
    fi
fi
CC="${CC:-}"
if [ -z "$CC" ] && [ -n "$ZIG" ]; then CC="$ZIG cc"; fi
if [ -z "$CC" ]; then
    echo "tls13: no C compiler found" >&2
    exit 2
fi

LIBS=""
case "$(uname -s 2>/dev/null)" in
    MINGW*|MSYS*|CYGWIN*) LIBS="-lws2_32 -lbcrypt" ;;
esac
# shellcheck disable=SC2086
if ! $CC -Os -Isrc -Isrc/client -o "$tmp/tls13" tools/tests/tls13.c $LIBS 2>"$tmp/cc.log"; then
    echo "FAIL: cannot build tools/tests/tls13.c"
    cat "$tmp/cc.log"
    exit 2
fi

SUBJ_CA='//CN=Mystic TLS13 Test CA'
SUBJ_LEAF='//CN=test.example'
case "$(uname -s 2>/dev/null)" in
    MINGW*|MSYS*|CYGWIN*) ;;
    *) SUBJ_CA='/CN=Mystic TLS13 Test CA'; SUBJ_LEAF='/CN=test.example' ;;
esac

if ! openssl req -x509 -newkey rsa:2048 -nodes \
        -keyout "$tmp/ca.key" -out "$tmp/ca.crt" -days 2 -sha256 \
        -subj "$SUBJ_CA" \
        -addext 'basicConstraints=critical,CA:TRUE' \
        -addext 'keyUsage=critical,keyCertSign,cRLSign' \
        >/dev/null 2>&1; then
    echo "FAIL: cannot generate test CA"
    exit 2
fi
if ! openssl req -new -newkey rsa:2048 -nodes \
        -keyout "$tmp/server.key" -out "$tmp/server.csr" -sha256 \
        -subj "$SUBJ_LEAF" >/dev/null 2>&1; then
    echo "FAIL: cannot generate server CSR"
    exit 2
fi
cat > "$tmp/ext.cnf" <<'EOF'
basicConstraints=CA:FALSE
keyUsage=critical,digitalSignature,keyEncipherment
extendedKeyUsage=serverAuth
subjectAltName=DNS:test.example
EOF
if ! openssl x509 -req -in "$tmp/server.csr" -CA "$tmp/ca.crt" \
        -CAkey "$tmp/ca.key" -CAcreateserial -out "$tmp/server.crt" \
        -days 2 -sha256 -extfile "$tmp/ext.cnf" >/dev/null 2>&1; then
    echo "FAIL: cannot sign server certificate"
    exit 2
fi
if ! openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
        -keyout "$tmp/server_ec.key" -out "$tmp/server_ec.csr" -sha256 \
        -subj "$SUBJ_LEAF" >/dev/null 2>&1; then
    echo "FAIL: cannot generate ECDSA server CSR"
    exit 2
fi
cat > "$tmp/ext_ec.cnf" <<'EOF'
basicConstraints=CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=serverAuth
subjectAltName=DNS:test.example
EOF
if ! openssl x509 -req -in "$tmp/server_ec.csr" -CA "$tmp/ca.crt" \
        -CAkey "$tmp/ca.key" -CAcreateserial -out "$tmp/server_ec.crt" \
        -days 2 -sha256 -extfile "$tmp/ext_ec.cnf" >/dev/null 2>&1; then
    echo "FAIL: cannot sign ECDSA server certificate"
    exit 2
fi

pick_port() {
    if command -v python3 >/dev/null 2>&1; then
        python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()' 2>/dev/null && return
    fi
    if command -v python >/dev/null 2>&1; then
        python -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()' 2>/dev/null && return
    fi
    echo $((20000 + RANDOM % 20000))
}

SRV_CERT="$tmp/server.crt"
SRV_KEY="$tmp/server.key"
start_server() {
    port=$(pick_port)
    openssl s_server -accept "127.0.0.1:$port" \
        -cert "$SRV_CERT" -key "$SRV_KEY" -www "$@" \
        >"$tmp/server.log" 2>&1 &
    SRV_PID=$!
    sleep 0.5
    if ! kill -0 "$SRV_PID" 2>/dev/null; then
        echo "FAIL: openssl s_server did not start ($*)"
        cat "$tmp/server.log"
        SRV_PID=""
        return 1
    fi
    return 0
}

stop_server() {
    if [ -n "${SRV_PID:-}" ]; then
        kill "$SRV_PID" 2>/dev/null
        wait "$SRV_PID" 2>/dev/null
        SRV_PID=""
    fi
}

expect_text() { # label text pattern
    if printf '%s\n' "$2" | grep -q "$3"; then
        return 0
    fi
    echo "FAIL: $1: expected output matching: $3"
    fail=1
    return 1
}

echo "== TLS 1.3 cipher suites =="
for cs in TLS_AES_128_GCM_SHA256 TLS_AES_256_GCM_SHA384 TLS_CHACHA20_POLY1305_SHA256; do
    if start_server -tls1_3 -ciphersuites "$cs"; then
        out=$(MYSTIC_CA_BUNDLE="$tmp/ca.crt" "$tmp/tls13" 127.0.0.1 "$port" test.example 2>&1)
        rc=$?
        stop_server
        printf '%s\n' "$out"
        if [ "$rc" -ne 0 ]; then
            echo "FAIL: TLS 1.3 $cs: client exited $rc"
            fail=1
        fi
        expect_text "$cs version" "$out" "version: TLS 1.3"
        expect_text "$cs chosen" "$out" "cipher: $cs"
        expect_text "$cs chain" "$out" "chain_ok=1"
        expect_text "$cs http" "$out" "status: HTTP/1\."
    else
        fail=1
    fi
done

echo "== TLS 1.3 P-256 key exchange =="
if start_server -tls1_3 -groups P-256; then
    out=$(MYSTIC_CA_BUNDLE="$tmp/ca.crt" "$tmp/tls13" 127.0.0.1 "$port" test.example 2>&1)
    rc=$?
    stop_server
    printf '%s\n' "$out"
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: TLS 1.3 P-256: client exited $rc"
        fail=1
    fi
    expect_text "p256 version" "$out" "version: TLS 1\\.3"
    expect_text "p256 chain" "$out" "chain_ok=1"
    expect_text "p256 http" "$out" "status: HTTP/1\\."
else
    fail=1
fi

echo "== TLS 1.3 ECDSA CertificateVerify =="
SRV_CERT="$tmp/server_ec.crt"
SRV_KEY="$tmp/server_ec.key"
if start_server -tls1_3; then
    out=$(MYSTIC_CA_BUNDLE="$tmp/ca.crt" "$tmp/tls13" 127.0.0.1 "$port" test.example 2>&1)
    rc=$?
    stop_server
    printf '%s\n' "$out"
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: TLS 1.3 ECDSA: client exited $rc"
        fail=1
    fi
    expect_text "ecdsa version" "$out" "version: TLS 1\\.3"
    expect_text "ecdsa chain" "$out" "chain_ok=1"
    expect_text "ecdsa http" "$out" "status: HTTP/1\\."
else
    fail=1
fi
SRV_CERT="$tmp/server.crt"
SRV_KEY="$tmp/server.key"

echo "== TLS 1.3 wrong host name refused =="
if start_server -tls1_3; then
    out=$(EXPECT_REFUSAL=1 MYSTIC_CA_BUNDLE="$tmp/ca.crt" "$tmp/tls13" 127.0.0.1 "$port" wrong.example 2>&1)
    rc=$?
    stop_server
    printf '%s\n' "$out"
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: a certificate for test.example was accepted for wrong.example"
        fail=1
    fi
    expect_text "wrong name reason" "$out" "not valid for wrong.example"
else
    fail=1
fi

echo "== TLS 1.2 fallback marker and engine =="
if start_server -tls1_2; then
    out=$(MYSTIC_CA_BUNDLE="$tmp/ca.crt" "$tmp/tls13" 127.0.0.1 "$port" test.example 2>&1)
    rc=$?
    stop_server
    printf '%s\n' "$out"
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: TLS 1.2 fallback: client exited $rc"
        fail=1
    fi
    expect_text "fallback marker" "$out" "fallback marker: TLS12:"
    expect_text "fallback version" "$out" "version: TLS 1.2"
    expect_text "fallback chain" "$out" "chain_ok=1"
    expect_text "fallback http" "$out" "status: HTTP/1\."
else
    fail=1
fi

echo "== example.com:443 (optional, if network reachable) =="
net_ok=0
if command -v python3 >/dev/null 2>&1; then
    python3 -c 'import socket; socket.create_connection(("example.com",443),3).close()' >/dev/null 2>&1 && net_ok=1
elif command -v python >/dev/null 2>&1; then
    python -c 'import socket; socket.create_connection(("example.com",443),3).close()' >/dev/null 2>&1 && net_ok=1
fi
if [ "$net_ok" = 1 ]; then
    out=$(MYSTIC_CA_BUNDLE="stage/etc/ssl/certs/ca-bundle.crt" "$tmp/tls13" example.com 443 example.com 2>&1)
    rc=$?
    printf '%s\n' "$out"
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: example.com:443 client exited $rc"
        fail=1
    fi
    expect_text "example.com version" "$out" "version: TLS 1\.3"
    expect_text "example.com chain" "$out" "chain_ok=1"
    expect_text "example.com http" "$out" "status: HTTP/1\."
else
    echo "example.com: skipped (network unreachable)"
fi

if [ "$fail" = 0 ]; then
    echo "tls13: all checks passed"
    exit 0
fi
echo "tls13: FAILURES above"
exit 1
