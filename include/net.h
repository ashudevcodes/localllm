#ifndef LOCALAI_NET_H
#define LOCALAI_NET_H

#include <stdbool.h>

bool http_probe(const char *url, long max_time);
bool port_is_free(int port);

#endif
