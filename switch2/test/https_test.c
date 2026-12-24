/* source/https.c on a PC: https_test <ca.pem> <url>...   writes each file's length and SHA-256.
 *   gcc -DGOW3_SW2 -DHTTPS_TEST_PROXY -o https_test switch2/test/https_test.c switch/source/https.c -lmbedtls -lmbedx509 -lmbedcrypto
 * With HTTPS_PROXY=http://host:port the connections go through it. */
#include <mbedtls/sha256.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../switch/include/https.h"
static int open_to(const char *host, const char *port) {
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *a = NULL;
    if (getaddrinfo(host, port, &hints, &a)) return -1;
    int fd = socket(a->ai_family, a->ai_socktype, 0);
    if (connect(fd, a->ai_addr, a->ai_addrlen)) close(fd), fd = -1;
    freeaddrinfo(a);
    return fd;
}
int https_test_connect(const char *host) {
    const char *proxy = getenv("HTTPS_PROXY");
    char name[200], port[16], line[1024];
    if (!proxy || sscanf(proxy, "http://%199[^:/]:%15[0-9]", name, port) != 2) return open_to(host, "443");
    int fd = open_to(name, port), n = snprintf(line, sizeof(line), "CONNECT %s:443 HTTP/1.1\r\nHost: %s:443\r\n\r\n", host, host), got = 0;
    if (fd < 0 || write(fd, line, (size_t)n) != n) return -1;
    while (got < (int)sizeof(line) - 1 && read(fd, line + got, 1) == 1) {
        line[++got] = 0;
        if (strstr(line, "\r\n\r\n")) return strstr(line, " 200") ? fd : (close(fd), -1);
    }
    close(fd);
    return -1;
}
static mbedtls_sha256_context s_sha;
static uint64_t s_size;
static int sink(void *user, const uint8_t *data, size_t size, uint64_t done, uint64_t total) {
    (void)user, (void)done, (void)total;
    mbedtls_sha256_update(&s_sha, data, size);
    s_size += size;
    return 1;
}
int main(int argc, char **argv) {
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
    static char ca[1 << 20];
    const size_t n = f ? fread(ca, 1, sizeof(ca) - 1, f) : 0;
    for (int i = 2; i < argc; i++) {
        unsigned char out[32];
        int detail;
        s_size = 0;
        mbedtls_sha256_init(&s_sha);
        mbedtls_sha256_starts(&s_sha, 0);
        const int rc = https_get(argv[i], ca, n + 1, sink, NULL, &detail);
        mbedtls_sha256_finish(&s_sha, out);
        printf("%d (%d) %llu ", rc, detail, (unsigned long long)s_size);
        for (int k = 0; k < 32; k++) printf("%02x", out[k]);
        printf("  %s\n", argv[i]);
    }
}
