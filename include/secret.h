#ifndef LOCALLLM_SECRET_H
#define LOCALLLM_SECRET_H

#include <stddef.h>

void write_or_read_secret(const char *path, char *secret, size_t capacity);

#endif
