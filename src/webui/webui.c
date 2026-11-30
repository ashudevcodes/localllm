#include "platform.h"

#include "command.h"
#include "config.h"
#include "fs.h"
#include "log.h"
#include "net.h"
#include "process.h"
#include "secret.h"
#include "state.h"
#include "webui.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool file_contains_case_insensitive(const char *path, const char *needle)
{
    char *data = read_entire_file(path);
    bool found = false;
    if (!data)
        return false;
    size_t nlen = strlen(needle);
    for (char *p = data; *p; ++p)
    {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) ==
                   tolower((unsigned char)needle[i]))
            ++i;
        if (i == nlen)
        {
            found = true;
            break;
        }
    }
    free(data);
    return found;
}

static bool existing_libre_webui(const LocalAIState *state, int port)
{
    char url[128];
    char temp_path[PATH_MAX];
    if (snprintf(url, sizeof(url), "http://127.0.0.1:%d/", port) >=
        (int)sizeof(url))
        return false;
    if (snprintf(temp_path, sizeof(temp_path), "%s/webui-probe-%d.html",
                 state_dir(state), port) >= (int)sizeof(temp_path))
        return false;
    char *argv[] = {"curl", "-fsS",    "--max-time", "3",
                    "-o",   temp_path, url,          NULL};
    if (run_quiet(argv) != 0)
        return false;
    return file_contains_case_insensitive(temp_path, "libre") ||
           file_contains_case_insensitive(temp_path, "libre-webui");
}

static int parse_node_version(const char *version)
{
    int major = 0, minor = 0, patch = 0;
    const char *p = version;
    while (*p && !isdigit((unsigned char)*p))
        ++p;
    if (sscanf(p, "%d.%d.%d", &major, &minor, &patch) < 2)
        return 0;
    if (major > 22 || (major == 22 && minor >= 22))
        return 1;
    return 0;
}

static char *find_npx_from_node_path(const char *node_path)
{
    char *copy = strdup(node_path);
    char *slash;
    char *result;
    if (!copy)
        return NULL;
    slash = strrchr(copy, '/');
    if (!slash)
    {
        free(copy);
        return NULL;
    }
    *slash = '\0';
    result = malloc(strlen(copy) + 5);
    if (result)
        sprintf(result, "%s/npx", copy);
    free(copy);
    if (result && access(result, X_OK) != 0)
    {
        free(result);
        return NULL;
    }
    return result;
}

/*
 * npx is normally a Node.js script with an `#!/usr/bin/env node` shebang.
 * Executing npx by absolute path is not enough: env still searches PATH for
 * node. NVM's bin directory may be absent when localai is launched from a
 * non-interactive shell, even though resolve_npx() found the absolute npx
 * path. Put that directory at the front of the child process PATH.
 */
static void prepend_executable_directory_to_path(const char *executable)
{
    const char *slash = strrchr(executable, '/');
    const char *old_path = getenv("PATH");
    char directory[PATH_MAX];
    size_t directory_length;
    size_t old_length = old_path ? strlen(old_path) : 0;
    size_t total_length;
    char *combined;

    if (!slash)
        return;

    directory_length = (size_t)(slash - executable);
    if (directory_length == 0)
        directory_length = 1; /* executable is directly under /. */
    if (directory_length >= sizeof(directory))
        return;

    memcpy(directory, executable, directory_length);
    directory[directory_length] = '\0';

    /* Avoid adding the same leading PATH entry more than once. */
    if (old_path && strncmp(old_path, directory, directory_length) == 0 &&
        (old_path[directory_length] == ':' ||
         old_path[directory_length] == '\0'))
        return;

    if (directory_length > SIZE_MAX - old_length - 2)
        return;
    total_length = directory_length + 1 + old_length + 1;
    combined = malloc(total_length);
    if (!combined)
        return;

    if (old_path && *old_path)
        (void)snprintf(combined, total_length, "%s:%s", directory, old_path);
    else
        (void)snprintf(combined, total_length, "%s", directory);

    (void)setenv("PATH", combined, 1);
    free(combined);
}

static char *resolve_npx(const LocalAIState *state)
{
    char version[256] = {0};
    char *node_argv[] = {"node", "--version", NULL};
    int rc = capture_command(node_argv, version, sizeof(version));
    if (rc == 0 && parse_node_version(version))
    {
        char *node_path = NULL;
        char pathbuf[PATH_MAX] = {0};
        char *which_node[] = {"sh", "-c", "command -v node", NULL};
        if (capture_command(which_node, pathbuf, sizeof(pathbuf)) == 0)
        {
            pathbuf[strcspn(pathbuf, "\r\n")] = '\0';
            node_path = find_npx_from_node_path(pathbuf);
        }
        if (node_path)
        {
            OK("Compatible Node.js found: %s", version);
            return node_path;
        }
        if (command_exists("npx"))
        {
            OK("Compatible Node.js found: %s", version);
            return strdup("npx");
        }
    }

    INFO("Libre WebUI needs Node.js 22.22+. Installing Node 22 with NVM.");
    char nvm_script[PATH_MAX];
    if (snprintf(nvm_script, sizeof(nvm_script), "%s/nvm-install.sh",
                 state_dir(state)) >= (int)sizeof(nvm_script))
        fail("NVM installer path is too long.");
    char *curl_argv[] = {"curl", "-fsSL",    NVM_INSTALL_URL,
                         "-o",   nvm_script, NULL};
    if (run_command("curl", curl_argv) != 0)
        fail("Could not download the NVM installer.");
    char *bash_install[] = {"bash", nvm_script, NULL};
    if (run_command("bash", bash_install) != 0)
        fail("NVM installation failed.");

    char *bash_node[] = {
        "bash", "-c",
        "export NVM_DIR=\"$HOME/.nvm\"; "
        ". \"$NVM_DIR/nvm.sh\"; "
        "nvm install 22 >&2; nvm alias default 22 >&2; nvm which 22",
        NULL};
    char node_path[PATH_MAX] = {0};
    if (capture_command(bash_node, node_path, sizeof(node_path)) != 0)
        fail("Could not install Node.js 22 through NVM.");
    node_path[strcspn(node_path, "\r\n")] = '\0';
    char *npx_path = find_npx_from_node_path(node_path);
    if (!npx_path)
        fail("Node 22 was installed, but its npx executable was not found.");
    OK("Node.js 22 is ready.");
    return npx_path;
}

static bool webui_ready(int port)
{
    char url[128];
    if (snprintf(url, sizeof(url), "http://127.0.0.1:%d/", port) >=
        (int)sizeof(url))
        return false;
    return http_probe(url, 2);
}

struct WebuiChild
{
    const char *npx_path;
    int port;
    const char *jwt_secret;
    const char *searxng_url;
};

static void webui_child_setup(void *ctx)
{
    struct WebuiChild *child = ctx;
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", child->port);
    setenv("WEBUI_HOST", "127.0.0.1", 1);
    setenv("PORT", port_text, 1);
    setenv("OLLAMA_BASE_URL", OLLAMA_API, 1);
    setenv("JWT_SECRET", child->jwt_secret, 1);
    if (child->searxng_url && *child->searxng_url)
        setenv("SEARXNG_URL", child->searxng_url, 1);
    prepend_executable_directory_to_path(child->npx_path);
}

static pid_t spawn_webui(const LocalAIState *state, const char *npx_path,
                         const char *model, int port, const char *jwt_secret,
                         const char *searxng_url)
{
    struct WebuiChild child = {.npx_path = npx_path,
                               .port = port,
                               .jwt_secret = jwt_secret,
                               .searxng_url = searxng_url};
    char *args[] = {(char *)npx_path, "--yes",       "libre-webui@latest",
                    "--model",        (char *)model, "--ollama-url",
                    OLLAMA_API,       "--no-open",   NULL};
    return spawn_detached(state_log_path(state, LOCALAI_SERVICE_WEBUI), NULL,
                          webui_child_setup, &child, args);
}

static int choose_webui_port(const LocalAIState *state, int preferred,
                             bool *already_running)
{
    *already_running = false;
    for (int port = preferred; port < preferred + 20 && port <= 65535; ++port)
    {
        if (existing_libre_webui(state, port))
        {
            *already_running = true;
            return port;
        }
        if (port_is_free(port))
            return port;
    }
    return -1;
}

int webui_setup(const struct Config *cfg, const LocalAIState *state)
{
    bool already_running = false;
    char secret[80] = {0};
    char *npx_path;
    int port;

    INFO("Preparing Libre WebUI.");
    port = choose_webui_port(state, cfg->web_port, &already_running);
    if (port < 0)
    {
        WARN("No free WebUI port in the requested range.");
        return -1;
    }

    if (already_running)
    {
        OK("Reusing the Libre WebUI already running on port %d.", port);
        if (cfg->searxng)
            WARN("The running WebUI will not get the new SearXNG URL. Set "
                 "http://127.0.0.1:%d in Settings > Connections > Search.",
                 cfg->searxng_port);
        return port;
    }

    if (port != cfg->web_port)
        WARN("Port %d is busy. Using free port %d.", cfg->web_port, port);

    npx_path = resolve_npx(state);
    if (!npx_path)
        fail("Could not resolve npx.");

    write_or_read_secret(state_asset(state, LOCALAI_ASSET_JWT), secret,
                         sizeof(secret));
    INFO("Starting Libre WebUI on 127.0.0.1:%d.", port);
    char searxng_url[128] = {0};
    if (cfg->searxng)
        snprintf(searxng_url, sizeof(searxng_url), "http://127.0.0.1:%d",
                 cfg->searxng_port);
    pid_t pid = spawn_webui(state, npx_path, cfg->model, port, secret,
                            cfg->searxng ? searxng_url : NULL);
    free(npx_path);
    if (pid < 0)
        fail("Could not launch Libre WebUI: %s", strerror(errno));
    state_write_pid(state, LOCALAI_SERVICE_WEBUI, pid);

    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/", port);
    INFO("Waiting for Libre WebUI (first launch may download npm packages).");
    if (wait_for_ready(webui_ready, port, 90, 2, pid))
    {
        OK("Libre WebUI is responding at %s", url);
        return port;
    }
    WARN("Libre WebUI did not start. Check %s",
         state_log_path(state, LOCALAI_SERVICE_WEBUI));
    WARN("Ollama is still available at %s", OLLAMA_API);
    return -1;
}
