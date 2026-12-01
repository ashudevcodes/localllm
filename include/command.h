#ifndef LOCALLLM_COMMAND_H
#define LOCALLLM_COMMAND_H

#include <stdbool.h>

bool command_exists(const char *name);
char *resolve_command(const char *name);

#endif
