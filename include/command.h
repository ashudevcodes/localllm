#ifndef LOCALAI_COMMAND_H
#define LOCALAI_COMMAND_H

#include <stdbool.h>

bool command_exists(const char *name);
char *resolve_command(const char *name);

#endif
