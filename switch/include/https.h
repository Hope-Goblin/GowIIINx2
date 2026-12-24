/* A file over HTTPS, following redirects (source/https.c): enough for a release on GitHub, nothing more */
#pragma once
#include <stddef.h>
#include <stdint.h>
enum { HTTPS_OK, HTTPS_NO_NETWORK, HTTPS_NOT_TRUSTED, HTTPS_NOT_FOUND, HTTPS_BROKEN, HTTPS_STOPPED };
/* the file's bytes as they come; total 0: not known. Returns 0 to stop */
typedef int (*HttpsSink)(void *user, const uint8_t *data, size_t size, uint64_t done, uint64_t total);
/* *detail: the HTTP status, or a library's error number: for the log */
int https_get(const char *url, const char *ca_pem, size_t ca_size, HttpsSink sink, void *user, int *detail);
