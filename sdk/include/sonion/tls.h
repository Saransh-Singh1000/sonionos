#ifndef SONION_TLS_H
#define SONION_TLS_H
#include <stddef.h>
int sonion_https_get(const char *host, const char *path, char *out, size_t max_out);
#endif
