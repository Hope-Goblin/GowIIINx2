/* HTTPS with Mbed TLS (include/https.h). The server has to prove who it is with the certificates of third_party/cacert.pem; its
 * dates are not looked at, since a console kept away from Nintendo's servers often has the wrong time. */
#ifdef GOW3_SW2
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include "../include/https.h"

static int net_send(void *user, const unsigned char *data, size_t size) {
    const ssize_t n = send(*(int *)user, data, size, 0);
    return n < 0 ? (errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : -1) : (int)n;
}
static int net_recv(void *user, unsigned char *data, size_t size) {
    const ssize_t n = recv(*(int *)user, data, size, 0);
    return n < 0 ? (errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ : -1) : (int)n;
}
#ifdef HTTPS_TEST_PROXY /* switch2/test/https_test.c, where the way out is a proxy */
int https_test_connect(const char *host);
#define net_open https_test_connect
#else
static int net_open(const char *host) {
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *list = NULL;
    if (getaddrinfo(host, "443", &hints, &list) != 0 || !list) return -1;
    int fd = -1;
    for (struct addrinfo *a = list; a && fd < 0; a = a->ai_next) {
        if ((fd = socket(a->ai_family, a->ai_socktype, 0)) < 0) continue;
        const struct timeval wait = {.tv_sec = 20};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
        if (connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            close(fd);
            fd = -1;
        }
    }
    freeaddrinfo(list);
    return fd;
}
#endif
static int forget_dates(void *user, mbedtls_x509_crt *crt, int depth, uint32_t *flags) {
    (void)user, (void)crt, (void)depth;
    *flags &= ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE);
    return 0;
}

typedef struct {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    mbedtls_x509_crt ca;
    mbedtls_ssl_config config;
} Shared;

static int write_all(mbedtls_ssl_context *ssl, const char *text, size_t size) {
    while (size) {
        const int n = mbedtls_ssl_write(ssl, (const unsigned char *)text, size);
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (n <= 0) return 0;
        text += n, size -= (size_t)n;
    }
    return 1;
}
static int read_some(mbedtls_ssl_context *ssl, uint8_t *to, size_t size) {
    for (;;) {
        const int n = mbedtls_ssl_read(ssl, to, size);
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
        if (n == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
#endif
        return n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? 0 : n;
    }
}
/* the value of a header in `head`, or NULL */
static const char *header(char *head, const char *name) {
    const size_t n = strlen(name);
    for (char *line = strstr(head, "\r\n"); line; line = strstr(line, "\r\n")) {
        line += 2;
        if (!strncasecmp(line, name, n) && line[n] == ':') {
            line += n + 1;
            while (*line == ' ') line++;
            return line;
        }
    }
    return NULL;
}

/* one request. next: where a redirect leads ("" none) */
static int request(Shared *shared, const char *url, char *next, size_t next_size, HttpsSink sink, void *user, int *detail) {
    char host[128];
    next[0] = 0;
    if (strncmp(url, "https://", 8)) return HTTPS_BROKEN;
    const char *path = strchr(url + 8, '/');
    const size_t n = path ? (size_t)(path - url - 8) : 0;
    if (!n || n >= sizeof(host)) return HTTPS_BROKEN;
    memcpy(host, url + 8, n);
    host[n] = 0;
    int fd = net_open(host);
    if (fd < 0) return HTTPS_NO_NETWORK;

    int result = HTTPS_BROKEN;
    const size_t room = 32768;
    uint8_t *buffer = malloc(room + 1);
    mbedtls_ssl_context ssl;
    mbedtls_ssl_init(&ssl);
    int rc = buffer ? mbedtls_ssl_setup(&ssl, &shared->config) : -1;
    if (!rc) rc = mbedtls_ssl_set_hostname(&ssl, host);
    if (rc) goto done;
    mbedtls_ssl_set_bio(&ssl, &fd, net_send, net_recv, NULL);
    while ((rc = mbedtls_ssl_handshake(&ssl)) == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {}
    if (rc || mbedtls_ssl_get_verify_result(&ssl)) {
        result = rc == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED || !rc ? HTTPS_NOT_TRUSTED : HTTPS_NO_NETWORK;
        goto done;
    }
    {
        static const char Rest[] = "\r\nUser-Agent: GowIIINx2\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";
        if (!write_all(&ssl, "GET ", 4) || !write_all(&ssl, path, strlen(path)) || !write_all(&ssl, " HTTP/1.1\r\nHost: ", 17) ||
            !write_all(&ssl, host, n) || !write_all(&ssl, Rest, sizeof(Rest) - 1))
            goto done;
    }
    size_t have = 0;
    char *body = NULL;
    while (!body && have < room) {
        rc = read_some(&ssl, buffer + have, room - have);
        if (rc <= 0) goto done;
        have += (size_t)rc;
        buffer[have] = 0;
        body = strstr((char *)buffer, "\r\n\r\n");
    }
    if (!body || strncmp((char *)buffer, "HTTP/1.", 7)) goto done;
    *body = 0, body += 4;
    char *head = (char *)buffer;
    const int status = atoi(head + 9);
    *detail = status;
    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
        const char *to = header(head, "location");
        const size_t length = to ? strcspn(to, "\r\n") : 0;
        if (!length || length >= next_size) goto done;
        memcpy(next, to, length);
        next[length] = 0;
        result = HTTPS_OK;
        goto done;
    }
    if (status != 200) {
        result = status == 404 ? HTTPS_NOT_FOUND : HTTPS_BROKEN;
        goto done;
    }
    const char *length_text = header(head, "content-length");
    if (!length_text || header(head, "transfer-encoding")) goto done; /* GitHub always says a release file's length */
    const uint64_t total = strtoull(length_text, NULL, 10);
    uint64_t done = have - (size_t)((uint8_t *)body - buffer);
    if (done > total) goto done;
    if (done && !sink(user, (uint8_t *)body, (size_t)done, done, total)) {
        result = HTTPS_STOPPED;
        goto done;
    }
    while (done < total) {
        rc = read_some(&ssl, buffer, total - done < room ? (size_t)(total - done) : room);
        if (rc <= 0) goto done;
        done += (uint64_t)rc;
        if (!sink(user, buffer, (size_t)rc, done, total)) {
            result = HTTPS_STOPPED;
            goto done;
        }
    }
    rc = 0;
    result = HTTPS_OK;
done:
    if (rc < 0) *detail = rc;
    mbedtls_ssl_free(&ssl);
    free(buffer);
    close(fd);
    return result;
}

int https_get(const char *url, const char *ca_pem, size_t ca_size, HttpsSink sink, void *user, int *detail) {
    *detail = 0;
    Shared *s = calloc(1, sizeof(*s));
    char *here = malloc(4096), *next = malloc(4096);
    int result = HTTPS_BROKEN;
    if (s && here && next && strlen(url) < 4096) {
        mbedtls_entropy_init(&s->entropy);
        mbedtls_ctr_drbg_init(&s->random);
        mbedtls_x509_crt_init(&s->ca);
        mbedtls_ssl_config_init(&s->config);
        int rc = mbedtls_ctr_drbg_seed(&s->random, mbedtls_entropy_func, &s->entropy, NULL, 0);
        if (!rc && mbedtls_x509_crt_parse(&s->ca, (const unsigned char *)ca_pem, ca_size) < 0) rc = -1; /* above 0: some it does not know */
        if (!rc) rc = mbedtls_ssl_config_defaults(&s->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        if (!rc) {
            mbedtls_ssl_conf_authmode(&s->config, MBEDTLS_SSL_VERIFY_REQUIRED);
            mbedtls_ssl_conf_ca_chain(&s->config, &s->ca, NULL);
            mbedtls_ssl_conf_verify(&s->config, forget_dates, NULL);
            mbedtls_ssl_conf_rng(&s->config, mbedtls_ctr_drbg_random, &s->random);
            strcpy(here, url);
            for (int hops = 0; hops < 6; hops++) {
                result = request(s, here, next, 4096, sink, user, detail);
                if (result != HTTPS_OK || !next[0]) break;
                strcpy(here, next);
                result = HTTPS_BROKEN; /* too many redirects */
            }
        } else *detail = rc;
        mbedtls_ssl_config_free(&s->config);
        mbedtls_x509_crt_free(&s->ca);
        mbedtls_ctr_drbg_free(&s->random);
        mbedtls_entropy_free(&s->entropy);
    }
    free(s), free(here), free(next);
    return result;
}
#endif
