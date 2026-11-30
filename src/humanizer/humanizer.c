#include "platform.h"

#include "config.h"
#include "humanizer.h"
#include "log.h"
#include "process.h"
#include "state.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *resolve_humanizer(void)
{
    char resolved[PATH_MAX] = {0};
    char *which[] = {"sh", "-c", "command -v humanizer", NULL};
    const char *home = getenv("HOME");
    const char *fallbacks[2];
    char home_humanizer[PATH_MAX];
    size_t count = 0;

    if (capture_command(which, resolved, sizeof(resolved)) == 0)
    {
        resolved[strcspn(resolved, "\r\n")] = '\0';
        if (resolved[0] && access(resolved, X_OK) == 0)
            return strdup(resolved);
    }

    if (home)
    {
        if (snprintf(home_humanizer, sizeof(home_humanizer),
                     "%s/.local/bin/humanizer",
                     home) < (int)sizeof(home_humanizer))
            fallbacks[count++] = home_humanizer;
    }
    fallbacks[count++] = "/usr/local/bin/humanizer";

    for (size_t i = 0; i < count; ++i)
    {
        if (access(fallbacks[i], X_OK) == 0)
            return strdup(fallbacks[i]);
    }
    return NULL;
}

static void install_humanizer(const LocalAIState *state, char *installer_path,
                              size_t capacity)
{
    INFO("Installing Humanizer.");
    if (snprintf(installer_path, capacity, "%s/humanizer-install.sh",
                 state_dir(state)) >= (int)capacity)
        fail("Humanizer installer path is too long.");

    char *curl_argv[] = {
        "curl", "-fsSL",        "https://www.skills.sh/blader/humanizer",
        "-o",   installer_path, NULL};
    if (run_command("curl", curl_argv) != 0)
        fail("Could not download the humanizer installer.");

    char *sh_argv[] = {"sh", installer_path, NULL};
    if (run_command("sh", sh_argv) != 0)
        fail("Humanizer installation failed.");
}

char *humanizer_setup(const struct Config *cfg, const LocalAIState *state)
{
    char installer_path[PATH_MAX];
    char *humanizer_path;
    char version[128] = {0};

    (void)cfg;

    humanizer_path = resolve_humanizer();
    if (!humanizer_path)
    {
        install_humanizer(state, installer_path, sizeof(installer_path));
        humanizer_path = resolve_humanizer();
        if (!humanizer_path)
            fail("Installer finished but the humanizer executable was not "
                 "found.");
        OK("Humanizer installed at %s.", humanizer_path);
    }
    else
    {
        OK("Humanizer is already installed at %s.", humanizer_path);
    }

    char *version_argv[] = {(char *)humanizer_path, "--version", NULL};
    if (capture_command(version_argv, version, sizeof(version)) == 0)
        version[strcspn(version, "\r\n")] = '\0';
    if (version[0])
        INFO("Humanizer version: %s", version);

    free(humanizer_path);
    OK("Humanizer is ready.");
    return version[0] ? strdup(version) : NULL;
}
