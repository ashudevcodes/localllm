#include "platform.h"

#include "config.h"
#include "fs.h"
#include "log.h"
#include "opencode.h"
#include "process.h"
#include "state.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *resolve_opencode(void)
{
    char resolved[PATH_MAX] = {0};
    char *which[] = {"sh", "-c", "command -v opencode", NULL};
    const char *home = getenv("HOME");
    const char *fallbacks[3];
    char home_opencode[PATH_MAX];
    char home_local[PATH_MAX];
    size_t count = 0;

    if (capture_command(which, resolved, sizeof(resolved)) == 0)
    {
        resolved[strcspn(resolved, "\r\n")] = '\0';
        if (resolved[0] && access(resolved, X_OK) == 0)
            return strdup(resolved);
    }

    if (home)
    {
        if (snprintf(home_opencode, sizeof(home_opencode),
                     "%s/.opencode/bin/opencode",
                     home) < (int)sizeof(home_opencode))
            fallbacks[count++] = home_opencode;
        if (snprintf(home_local, sizeof(home_local), "%s/.local/bin/opencode",
                     home) < (int)sizeof(home_local))
            fallbacks[count++] = home_local;
    }
    fallbacks[count++] = "/usr/local/bin/opencode";

    for (size_t i = 0; i < count; ++i)
    {
        if (access(fallbacks[i], X_OK) == 0)
            return strdup(fallbacks[i]);
    }
    return NULL;
}

static void install_opencode(const LocalLLMState *state, char *installer_path,
                             size_t capacity)
{
    INFO("Installing OpenCode.");
    if (snprintf(installer_path, capacity, "%s/opencode-install.sh",
                 state_dir(state)) >= (int)capacity)
        fail("OpenCode installer path is too long.");

    char *curl_argv[] = {"curl", "-fsSL",        OPENCODE_INSTALL_URL,
                         "-o",   installer_path, NULL};
    if (run_command("curl", curl_argv) != 0)
        fail("Could not download the OpenCode installer.");

    char *bash_argv[] = {"bash", installer_path, NULL};
    if (run_command("bash", bash_argv) != 0)
        fail("OpenCode installation failed.");
}

/* Run `opencode pair` with a hard timeout, writing its output to the log. */
static int run_pair(const LocalLLMState *state, const char *opencode_path)
{
    pid_t pid = fork();
    int rc;

    if (pid < 0)
    {
        WARN("Could not start 'opencode pair': %s", strerror(errno));
        return -1;
    }
    if (pid == 0)
    {
        const char *log_path = state_log_path(state, LOCALLLM_SERVICE_OPENCODE);
        int fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0)
        {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
        close(STDIN_FILENO);
        char *args[] = {"timeout", "120", (char *)opencode_path, "pair", NULL};
        execvp("timeout", args);
        _exit(127);
    }
    rc = wait_child(pid);
    (void)chmod(state_log_path(state, LOCALLLM_SERVICE_OPENCODE), 0600);
    return rc;
}

static char *first_url(char *text)
{
    char *http = strstr(text, "http://");
    char *https = strstr(text, "https://");

    if (!http || (https && https < http))
        return https;
    return http;
}

char *opencode_setup(const struct Config *cfg, const LocalLLMState *state)
{
    char installer_path[PATH_MAX];
    char *opencode_path;
    char *output;
    char *url;
    char *result;
    size_t len;
    int rc;

    (void)cfg;

    opencode_path = resolve_opencode();
    if (!opencode_path)
    {
        install_opencode(state, installer_path, sizeof(installer_path));
        opencode_path = resolve_opencode();
        if (!opencode_path)
            fail("Installer finished but the opencode executable was not "
                 "found.");
        OK("OpenCode installed at %s.", opencode_path);
    }
    else
    {
        OK("OpenCode is already installed.");
    }

    INFO("Generating an OpenCode pairing link with 'opencode pair'.");
    rc = run_pair(state, opencode_path);
    free(opencode_path);

    if (rc != 0)
        WARN("'opencode pair' exited with status %d. Checking its output.", rc);

    output = read_entire_file(state_log_path(state, LOCALLLM_SERVICE_OPENCODE));
    if (!output)
    {
        WARN("Could not read %s.",
             state_log_path(state, LOCALLLM_SERVICE_OPENCODE));
        return NULL;
    }

    url = first_url(output);
    if (!url)
    {
        WARN("Could not find a pairing URL in 'opencode pair' output.");
        WARN("Raw output was saved to %s",
             state_log_path(state, LOCALLLM_SERVICE_OPENCODE));
        free(output);
        return NULL;
    }

    len = strcspn(url, " \t\r\n");
    result = malloc(len + 1);
    if (!result)
    {
        free(output);
        fail("Could not allocate the OpenCode pairing URL.");
    }
    memcpy(result, url, len);
    result[len] = '\0';

    OK("OpenCode pairing URL: %s", result);
    INFO("The link works once and expires in about 5 minutes.");
    INFO("Pairing details were saved to %s",
         state_log_path(state, LOCALLLM_SERVICE_OPENCODE));
    free(output);
    return result;
}
