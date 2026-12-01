#include "platform.h"

#include "bun.h"
#include "config.h"
#include "log.h"
#include "process.h"
#include "state.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *resolve_bun(void)
{
    char resolved[PATH_MAX] = {0};
    char *which[] = {"sh", "-c", "command -v bun", NULL};
    const char *home = getenv("HOME");
    char home_bun[PATH_MAX];

    if (capture_command(which, resolved, sizeof(resolved)) == 0)
    {
        resolved[strcspn(resolved, "\r\n")] = '\0';
        if (resolved[0] && access(resolved, X_OK) == 0)
            return strdup(resolved);
    }

    /* The official installer defaults to $HOME/.bun/bin, often not on PATH. */
    if (home &&
        snprintf(home_bun, sizeof(home_bun), "%s/.bun/bin/bun", home) <
            (int)sizeof(home_bun) &&
        access(home_bun, X_OK) == 0)
        return strdup(home_bun);

    if (access("/usr/local/bin/bun", X_OK) == 0)
        return strdup("/usr/local/bin/bun");

    return NULL;
}

char *bun_resolve(const LocalLLMState *state)
{
    char installer[PATH_MAX];
    char *bun = resolve_bun();

    if (bun)
        return bun;

    INFO("Bun is required. Installing Bun.");
    if (snprintf(installer, sizeof(installer), "%s/bun-install.sh",
                 state_dir(state)) >= (int)sizeof(installer))
    {
        ERROR("Bun installer path is too long.");
        return NULL;
    }

    char *curl_argv[] = {"curl", "-fsSL",   BUN_INSTALL_URL,
                         "-o",   installer, NULL};
    if (run_command("curl", curl_argv) != 0)
    {
        ERROR("Could not download the Bun installer.");
        return NULL;
    }

    char *bash_argv[] = {"bash", installer, NULL};
    if (run_command("bash", bash_argv) != 0)
    {
        ERROR("Bun installation failed.");
        return NULL;
    }

    bun = resolve_bun();
    if (!bun)
        ERROR("Bun installer finished, but the bun executable was not found.");
    else
        OK("Bun is ready.");
    return bun;
}
