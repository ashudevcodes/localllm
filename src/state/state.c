#include "platform.h"

#include "log.h"
#include "state.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct LocalAIState
{
    char dir[PATH_MAX];
    char logs[LOCALAI_SERVICE_COUNT][PATH_MAX];
    char pids[LOCALAI_SERVICE_COUNT][PATH_MAX];
    char assets[LOCALAI_ASSET_COUNT][PATH_MAX];
};

static void join_path(char *dst, size_t size, const char *base,
                      const char *name)
{
    if (snprintf(dst, size, "%s/%s", base, name) >= (int)size)
        fail("State path is too long.");
}

static LocalAIState *state_build(bool create)
{
    static const char *const log_names[LOCALAI_SERVICE_COUNT] = {
        [LOCALAI_SERVICE_OLLAMA] = "ollama.log",
        [LOCALAI_SERVICE_WEBUI] = "webui.log",
        [LOCALAI_SERVICE_COMFYUI] = "comfyui.log",
        [LOCALAI_SERVICE_SEARXNG] = "searxng.log",
        [LOCALAI_SERVICE_OPENCODE] = "opencode.log",
        [LOCALAI_SERVICE_RTK] = "rtk.log",
        [LOCALAI_SERVICE_HUMANIZER] = "humanizer.log",
    };
    static const char *const pid_names[LOCALAI_SERVICE_COUNT] = {
        [LOCALAI_SERVICE_OLLAMA] = "ollama.pid",
        [LOCALAI_SERVICE_WEBUI] = "webui.pid",
        [LOCALAI_SERVICE_COMFYUI] = "comfyui.pid",
        [LOCALAI_SERVICE_SEARXNG] = "searxng.pid",
    };
    static const char *const asset_names[LOCALAI_ASSET_COUNT] = {
        [LOCALAI_ASSET_COMFYUI_DIR] = "ComfyUI",
        [LOCALAI_ASSET_COMFYUI_PYTHON] = "ComfyUI/.venv/bin/python",
        [LOCALAI_ASSET_COMFYUI_VENV_DIR] = "ComfyUI/.venv",
        [LOCALAI_ASSET_SEARXNG_DIR] = "searxng-src",
        [LOCALAI_ASSET_SEARXNG_PYTHON] = "searxng-venv/bin/python",
        [LOCALAI_ASSET_SEARXNG_VENV_DIR] = "searxng-venv",
        [LOCALAI_ASSET_SEARXNG_SETTINGS] = "searxng-settings.yml",
        [LOCALAI_ASSET_SEARXNG_LIMITER] = "limiter.toml",
        [LOCALAI_ASSET_JWT] = "jwt_secret",
        [LOCALAI_ASSET_SEARXNG_SECRET] = "searxng_secret",
        [LOCALAI_ASSET_INFERENCE_REQUEST] = "inference-request.json",
        [LOCALAI_ASSET_INFERENCE_RESPONSE] = "inference-response.json",
        [LOCALAI_ASSET_GPU_MARKER] = "ollama-gpu-install-checked",
        [LOCALAI_ASSET_CPU_MODELFILE] = "cpu.Modelfile",
    };
    const char *home = getenv("HOME");
    LocalAIState *state;

    if (!home || !*home)
        fail("HOME is not set.");

    state = calloc(1, sizeof(*state));
    if (!state)
        fail("Cannot allocate LocalAI state.");

    join_path(state->dir, sizeof(state->dir), home, ".localai");
    if (create && mkdir(state->dir, 0700) != 0 && errno != EEXIST)
        fail("Cannot create %s: %s", state->dir, strerror(errno));

    for (int i = 0; i < LOCALAI_SERVICE_COUNT; ++i)
    {
        if (log_names[i])
            join_path(state->logs[i], sizeof(state->logs[i]), state->dir,
                      log_names[i]);
        if (pid_names[i])
            join_path(state->pids[i], sizeof(state->pids[i]), state->dir,
                      pid_names[i]);
    }

    for (int i = 0; i < LOCALAI_ASSET_COUNT; ++i)
        join_path(state->assets[i], sizeof(state->assets[i]), state->dir,
                  asset_names[i]);

    if (create)
        (void)chmod(state->dir, 0700);
    return state;
}

LocalAIState *state_create(void) { return state_build(true); }
LocalAIState *state_create_readonly(void) { return state_build(false); }

void state_destroy(LocalAIState *state) { free(state); }

const char *state_dir(const LocalAIState *state)
{
    return state ? state->dir : NULL;
}

const char *state_log_path(const LocalAIState *state,
                           enum LocalAIService service)
{
    if (!state || (unsigned)service >= LOCALAI_SERVICE_COUNT)
        return NULL;
    return state->logs[service];
}

const char *state_pid_path(const LocalAIState *state,
                           enum LocalAIService service)
{
    if (!state || (unsigned)service >= LOCALAI_SERVICE_COUNT)
        return NULL;
    return state->pids[service];
}

const char *state_asset(const LocalAIState *state, enum LocalAIAsset asset)
{
    if (!state || (unsigned)asset >= LOCALAI_ASSET_COUNT)
        return NULL;
    return state->assets[asset];
}

void state_write_pid(const LocalAIState *state, enum LocalAIService service,
                     pid_t pid)
{
    const char *path = state_pid_path(state, service);
    FILE *fp;

    if (!path || !*path)
        return;

    fp = fopen(path, "w");
    if (!fp)
    {
        WARN("Cannot write PID file %s: %s", path, strerror(errno));
        return;
    }
    fprintf(fp, "%ld\n", (long)pid);
    fclose(fp);
    (void)chmod(path, 0600);
}
