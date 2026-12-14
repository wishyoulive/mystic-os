/* ============================================================
 *  Mystic OS host test - TLS 1.3 client handshake + HTTP GET
 *
 *  Built and run by tools/tests/tls13.sh against a local
 *  `openssl s_server` (TLS 1.3 and TLS 1.2). It includes the whole
 *  src/client/tls.c translation unit (without HOST_TEST, so the
 *  TLS 1.2 host main in that file is not compiled) and drives the
 *  public tls13_connect() / tls_connect() API over a real socket.
 *
 *  Usage: tls13 <connect-host> <port> [server-name]
 *  CA bundle: $MYSTIC_CA_BUNDLE, else stage/etc/ssl/certs/ca-bundle.crt
 * ============================================================ */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET tsock;
#define TSOCK_BAD INVALID_SOCKET
#define tclose closesocket
#else
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int tsock;
#define TSOCK_BAD (-1)
#define tclose close
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/tls.c"

static long test_read(void *ctx, void *buf, size_t len) {
    tsock s = *(tsock *)ctx;
#ifdef _WIN32
    if (len > 0x40000000u) len = 0x40000000u;
    int n = recv(s, (char *)buf, (int)len, 0);
#else
    ssize_t n = recv(s, buf, len, 0);
#endif
    return (long)n;
}

static long test_write(void *ctx, const void *buf, size_t len) {
    tsock s = *(tsock *)ctx;
#ifdef _WIN32
    if (len > 0x40000000u) len = 0x40000000u;
    int n = send(s, (const char *)buf, (int)len, 0);
#else
    ssize_t n = send(s, buf, len, MSG_NOSIGNAL);
#endif
    return (long)n;
}

static tsock test_connect(const char *host, const char *port) {
    struct addrinfo hints, *res = NULL, *ai;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0) return TSOCK_BAD;
    tsock s = TSOCK_BAD;
    for (ai = res; ai; ai = ai->ai_next) {
        s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == TSOCK_BAD) continue;
        if (connect(s, ai->ai_addr, (int)ai->ai_addrlen) == 0) break;
        tclose(s);
        s = TSOCK_BAD;
    }
    freeaddrinfo(res);
    if (s != TSOCK_BAD) {
#ifdef _WIN32
        DWORD tv = 15000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
#else
        struct timeval tv = {15, 0};
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
    }
    return s;
}

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "example.com";
    const char *port = argc > 2 ? argv[2] : "443";
    const char *name = argc > 3 ? argv[3] : host;
    const char *ca = getenv("MYSTIC_CA_BUNDLE");
    if (!ca || !*ca) ca = "stage/etc/ssl/certs/ca-bundle.crt";
    char err[256];

    printf("ca: %s\n", ca);
    if (tls_load_ca_bundle(ca) != 0) {
        printf("FAIL: cannot load CA bundle %s\n", ca);
        return 2;
    }
    printf("trust: %s (%d roots)\n", tls_trust_path(), tls_trust_count());

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("FAIL: winsock startup\n");
        return 2;
    }
#endif

    tsock s = test_connect(host, port);
    if (s == TSOCK_BAD) {
        printf("FAIL: cannot connect to %s:%s\n", host, port);
        return 2;
    }

    err[0] = 0;
    TlsConn *t = tls13_connect(&s, test_read, test_write, name, err, sizeof(err));
    if (!t && strncmp(err, "TLS12:", 6) == 0) {
        printf("fallback marker: %.6s\n", err);
        printf("tls13 refused: %s\n", err);
        tclose(s);
        s = test_connect(host, port);
        if (s == TSOCK_BAD) {
            printf("FAIL: cannot reconnect to %s:%s for TLS 1.2 fallback\n", host, port);
            return 2;
        }
        char err2[256];
        err2[0] = 0;
        t = tls_connect(&s, test_read, test_write, name, err2, sizeof(err2));
        if (!t) {
            printf("FAIL: TLS 1.2 fallback handshake: %s\n", err2);
            tclose(s);
            return 1;
        }
    } else if (!t) {
        if (getenv("EXPECT_REFUSAL")) {
            printf("refused as expected: %s\n", err);
            tclose(s);
            return 0;
        }
        printf("FAIL: handshake: %s\n", err);
        tclose(s);
        return 1;
    }
    if (getenv("EXPECT_REFUSAL")) {
        printf("FAIL: handshake was accepted but should have been refused\n");
        tls_close(t);
        tclose(s);
        return 1;
    }

    const TlsInfo *in = tls_info(t);
    printf("version: %s\n", in->version);
    printf("cipher: %s\n", in->cipher);
    printf("chain_ok=%d\n", in->chain_ok);
    printf("sni=%d\n", in->sni);
    printf("cn: %s\n", in->cn);
    printf("subject: %s\n", in->subject);
    printf("issuer: %s\n", in->issuer);
    printf("valid: %s .. %s\n", in->not_before, in->not_after);

    int failures = 0;
    if (!in->chain_ok) {
        printf("FAIL: chain_ok is 0\n");
        failures++;
    }
    if (!in->sni) {
        printf("FAIL: SNI flag is 0\n");
        failures++;
    }

    char req[512];
    int rn = snprintf(req, sizeof(req),
                      "GET / HTTP/1.0\r\nHost: %s\r\n"
                      "User-Agent: mystic-web/1.0 (TLS host test)\r\n"
                      "Accept: */*\r\nConnection: close\r\n\r\n", name);
    if (rn <= 0 || (size_t)rn >= sizeof(req) ||
        tls_write(t, req, (size_t)rn, err, sizeof(err)) != 0) {
        printf("FAIL: request write: %s\n", err);
        failures++;
    } else {
        static char resp[131072];
        long total = 0;
        for (;;) {
            long n = tls_read(t, resp + total, sizeof(resp) - 1 - (size_t)total,
                              err, sizeof(err));
            if (n < 0) {
                printf("FAIL: read: %s\n", err);
                failures++;
                break;
            }
            if (n == 0) break;
            total += n;
            if ((size_t)total >= sizeof(resp) - 1) break;
        }
        resp[total] = 0;
        if (total > 0) {
            long e = 0;
            while (e < total && resp[e] != '\n' && resp[e] != '\r') e++;
            printf("status: %.*s\n", (int)e, resp);
            printf("body: %ld bytes\n", total);
            if (strncmp(resp, "HTTP/1.", 7) != 0) {
                printf("FAIL: first bytes are not an HTTP status line\n");
                failures++;
            }
        } else {
            printf("FAIL: no HTTP response bytes\n");
            failures++;
        }
    }

    tls_close(t);
    tclose(s);
#ifdef _WIN32
    WSACleanup();
#endif
    printf(failures ? "RESULT: FAIL\n" : "RESULT: PASS\n");
    return failures ? 1 : 0;
}
