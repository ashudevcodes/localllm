#include "platform.h"

#include "bun.h"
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
    const char *bun_path;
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
}

static pid_t spawn_webui(const LocalAIState *state, const char *bun_path,
                         const char *model, int port, const char *jwt_secret,
                         const char *searxng_url)
{
    struct WebuiChild child = {.bun_path = bun_path,
                               .port = port,
                               .jwt_secret = jwt_secret,
                               .searxng_url = searxng_url};
    char *args[] = {(char *)bun_path, "x",
                    "--bun",          "libre-webui@latest",
                    "--model",        (char *)model,
                    "--ollama-url",   OLLAMA_API,
                    "--no-open",      NULL};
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
    char *bun_path;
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

    bun_path = bun_resolve(state);
    if (!bun_path)
        fail("Could not set up Bun for Libre WebUI.");

    write_or_read_secret(state_asset(state, LOCALAI_ASSET_JWT), secret,
                         sizeof(secret));
    INFO("Starting Libre WebUI on 127.0.0.1:%d.", port);
    char searxng_url[128] = {0};
    if (cfg->searxng)
        snprintf(searxng_url, sizeof(searxng_url), "http://127.0.0.1:%d",
                 cfg->searxng_port);
    pid_t pid = spawn_webui(state, bun_path, cfg->model, port, secret,
                            cfg->searxng ? searxng_url : NULL);
    free(bun_path);
    if (pid < 0)
        fail("Could not launch Libre WebUI: %s", strerror(errno));
    state_write_pid(state, LOCALAI_SERVICE_WEBUI, pid);

    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/", port);
    INFO("Waiting for Libre WebUI (first launch may download packages).");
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
