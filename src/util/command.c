#include "platform.h"

#include "command.h"
#include "process.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool command_exists(const char *name)
{
    const char *path = getenv("PATH");
    char *copy, *save = NULL, *part;
    if (!path)
        return false;
    copy = strdup(path);
    if (!copy)
        return false;
    for (part = strtok_r(copy, ":", &save); part;
         part = strtok_r(NULL, ":", &save))
    {
        char candidate[PATH_MAX];
        if (*part == '\0')
            part = ".";
        if (snprintf(candidate, sizeof(candidate), "%s/%s", part, name) <
                (int)sizeof(candidate) &&
            access(candidate, X_OK) == 0)
        {
            free(copy);
            return true;
        }
    }
    free(copy);
    return false;
}

char *resolve_command(const char *name)
{
    char command[PATH_MAX];
    char resolved[PATH_MAX] = {0};
    if (snprintf(command, sizeof(command), "command -v %s", name) >=
        (int)sizeof(command))
        return NULL;
    char *which[] = {"sh", "-c", command, NULL};
    if (capture_command(which, resolved, sizeof(resolved)) != 0)
        return NULL;
    resolved[strcspn(resolved, "\r\n")] = '\0';
    if (!resolved[0] || access(resolved, X_OK) != 0)
        return NULL;
    return strdup(resolved);
}
