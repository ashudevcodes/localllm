#ifndef LOCALAI_FS_H
#define LOCALAI_FS_H

#include <stdbool.h>

bool path_exists(const char *path);
char *read_entire_file(const char *path);

#endif
