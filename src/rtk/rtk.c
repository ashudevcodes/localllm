#include "platform.h"

#include "command.h"
#include "config.h"
#include "log.h"
#include "process.h"
#include "rtk.h"
#include "state.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *resolve_rtk(void)
{
    char resolved[PATH_MAX] = {0};
    char *which[] = {"sh", "-c", "command -v rtk", NULL};
    const char *home = getenv("HOME");
    const char *fallbacks[2];
    char home_local[PATH_MAX];
    size_t count = 0;

    if (capture_command(which, resolved, sizeof(resolved)) == 0)
    {
        resolved[strcspn(resolved, "\r\n")] = '\0';
        if (resolved[0] && access(resolved, X_OK) == 0)
            return strdup(resolved);
    }

    /* install.sh defaults to $HOME/.local/bin, which is often not on PATH. */
    if (home && snprintf(home_local, sizeof(home_local), "%s/.local/bin/rtk",
                         home) < (int)sizeof(home_local))
        fallbacks[count++] = home_local;
    fallbacks[count++] = "/usr/local/bin/rtk";

    for (size_t i = 0; i < count; ++i)
    {
        if (access(fallbacks[i], X_OK) == 0)
            return strdup(fallbacks[i]);
    }
    return NULL;
}

static void install_rtk(const LocalLLMState *state, char *installer_path,
                        size_t capacity)
{
    INFO("Installing RTK.");
    if (snprintf(installer_path, capacity, "%s/rtk-install.sh",
                 state_dir(state)) >= (int)capacity)
        fail("RTK installer path is too long.");

    char *curl_argv[] = {"curl", "-fsSL",        RTK_INSTALL_URL,
                         "-o",   installer_path, NULL};
    if (run_command("curl", curl_argv) != 0)
        fail("Could not download the RTK installer.");

    char *sh_argv[] = {"sh", installer_path, NULL};
    if (run_command("sh", sh_argv) != 0)
        fail("RTK installation failed.");
}

static char *read_rtk_version(const char *rtk_path)
{
    char version[128] = {0};
    char *version_argv[] = {(char *)rtk_path, "--version", NULL};

    if (capture_command(version_argv, version, sizeof(version)) != 0)
        return NULL;
    version[strcspn(version, "\r\n")] = '\0';
    if (!version[0])
        return NULL;
    return strdup(version);
}

/* Run `rtk init` without a TTY: prompts fall back to their defaults, and
   --auto-patch applies the hook/plugin changes that would otherwise ask. */
static int run_init(const LocalLLMState *state, const char *rtk_path)
{
    pid_t pid = fork();
    int rc;

    if (pid < 0)
    {
        WARN("Could not start 'rtk init': %s", strerror(errno));
        return -1;
    }
    if (pid == 0)
    {
        const char *log_path = state_log_path(state, LOCALLLM_SERVICE_RTK);
        int fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0)
        {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
        close(STDIN_FILENO);
        char *args[] = {(char *)rtk_path, "init",         "-g",
                        "--opencode",     "--auto-patch", NULL};
        execvp(rtk_path, args);
        _exit(127);
    }
    rc = wait_child(pid);
    (void)chmod(state_log_path(state, LOCALLLM_SERVICE_RTK), 0600);
    return rc;
}

char *rtk_setup(const struct Config *cfg, const LocalLLMState *state)
{
    char installer_path[PATH_MAX];
    char *rtk_path;
    char *version;
    int rc;

    (void)cfg;

    rtk_path = resolve_rtk();
    if (!rtk_path)
    {
        install_rtk(state, installer_path, sizeof(installer_path));
        rtk_path = resolve_rtk();
        if (!rtk_path)
            fail("Installer finished but the rtk executable was not found.");
        OK("RTK installed at %s.", rtk_path);
    }
    else
    {
        OK("RTK is already installed at %s.", rtk_path);
    }

    version = read_rtk_version(rtk_path);
    if (version)
        INFO("RTK version: %s", version);

    INFO("Registering RTK's Claude Code hook and OpenCode plugin.");
    rc = run_init(state, rtk_path);
    free(rtk_path);

    if (rc != 0)
        WARN("'rtk init' exited with status %d. Check %s.", rc,
             state_log_path(state, LOCALLLM_SERVICE_RTK));
    else
        OK("RTK hooks registered (Claude Code + OpenCode).");

    if (!command_exists("rtk"))
        WARN("rtk is not on PATH. Add $HOME/.local/bin to PATH so agent "
             "hooks can find it.");

    INFO("RTK telemetry consent was left unchanged (opt in with "
         "'rtk telemetry enable').");
    INFO("Init details were saved to %s",
         state_log_path(state, LOCALLLM_SERVICE_RTK));
    return version;
}
