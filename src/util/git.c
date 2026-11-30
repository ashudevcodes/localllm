#include "platform.h"

#include "fs.h"
#include "git.h"
#include "log.h"
#include "process.h"

#include <limits.h>
#include <stdio.h>

void run_git_sync(const char *dir, const char *repo, const char *label)
{
    if (!path_exists(dir))
    {
        char *clone[] = {"git",        "clone",     "--depth", "1",
                         (char *)repo, (char *)dir, NULL};
        INFO("Cloning %s into %s.", label, dir);
        if (run_command("git", clone) != 0)
            fail("Could not clone %s.", label);
        return;
    }

    char git_dir[PATH_MAX];
    if (snprintf(git_dir, sizeof(git_dir), "%s/.git", dir) >=
            (int)sizeof(git_dir) ||
        !path_exists(git_dir))
        fail("%s exists but is not a Git checkout; move it and rerun.", dir);

    char *pull[] = {"git", "-C", (char *)dir, "pull", "--ff-only", NULL};
    INFO("Updating existing %s checkout.", label);
    if (run_command("git", pull) != 0)
        fail("Could not update %s. Resolve local Git changes before retrying.",
             label);
}
