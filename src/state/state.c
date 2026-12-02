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

struct LocalLLMState
{
    char dir[PATH_MAX];
    char logs[LOCALLLM_SERVICE_COUNT][PATH_MAX];
    char pids[LOCALLLM_SERVICE_COUNT][PATH_MAX];
    char assets[LOCALLLM_ASSET_COUNT][PATH_MAX];
};

static void join_path(char *dst, size_t size, const char *base,
                      const char *name)
{
    if (snprintf(dst, size, "%s/%s", base, name) >= (int)size)
        fail("State path is too long.");
}

static LocalLLMState *state_build(bool create)
{
    static const char *const log_names[LOCALLLM_SERVICE_COUNT] = {
        [LOCALLLM_SERVICE_OLLAMA] = "ollama.log",
        [LOCALLLM_SERVICE_WEBUI] = "webui.log",
        [LOCALLLM_SERVICE_COMFYUI] = "comfyui.log",
        [LOCALLLM_SERVICE_SEARXNG] = "searxng.log",
        [LOCALLLM_SERVICE_OPENCODE] = "opencode.log",
        [LOCALLLM_SERVICE_RTK] = "rtk.log",
        [LOCALLLM_SERVICE_HUMANIZER] = "humanizer.log",
        [LOCALLLM_SERVICE_SUPERPOWERS] = "superpowers.log",
    };
    static const char *const pid_names[LOCALLLM_SERVICE_COUNT] = {
        [LOCALLLM_SERVICE_OLLAMA] = "ollama.pid",
        [LOCALLLM_SERVICE_WEBUI] = "webui.pid",
        [LOCALLLM_SERVICE_COMFYUI] = "comfyui.pid",
        [LOCALLLM_SERVICE_SEARXNG] = "searxng.pid",
    };
    static const char *const asset_names[LOCALLLM_ASSET_COUNT] = {
        [LOCALLLM_ASSET_COMFYUI_DIR] = "ComfyUI",
        [LOCALLLM_ASSET_COMFYUI_PYTHON] = "ComfyUI/.venv/bin/python",
        [LOCALLLM_ASSET_COMFYUI_VENV_DIR] = "ComfyUI/.venv",
        [LOCALLLM_ASSET_SEARXNG_DIR] = "searxng-src",
        [LOCALLLM_ASSET_SEARXNG_PYTHON] = "searxng-venv/bin/python",
        [LOCALLLM_ASSET_SEARXNG_VENV_DIR] = "searxng-venv",
        [LOCALLLM_ASSET_SEARXNG_SETTINGS] = "searxng-settings.yml",
        [LOCALLLM_ASSET_SEARXNG_LIMITER] = "limiter.toml",
        [LOCALLLM_ASSET_JWT] = "jwt_secret",
        [LOCALLLM_ASSET_SEARXNG_SECRET] = "searxng_secret",
        [LOCALLLM_ASSET_INFERENCE_REQUEST] = "inference-request.json",
        [LOCALLLM_ASSET_INFERENCE_RESPONSE] = "inference-response.json",
        [LOCALLLM_ASSET_GPU_MARKER] = "ollama-gpu-install-checked",
        [LOCALLLM_ASSET_CPU_MODELFILE] = "cpu.Modelfile",
    };
    const char *home = getenv("HOME");
    LocalLLMState *state;

    if (!home || !*home)
        fail("HOME is not set.");

    state = calloc(1, sizeof(*state));
    if (!state)
        fail("Cannot allocate LocalLLM state.");

    join_path(state->dir, sizeof(state->dir), home, ".localllm");
    if (create && mkdir(state->dir, 0700) != 0 && errno != EEXIST)
        fail("Cannot create %s: %s", state->dir, strerror(errno));

    for (int i = 0; i < LOCALLLM_SERVICE_COUNT; ++i)
    {
        if (log_names[i])
            join_path(state->logs[i], sizeof(state->logs[i]), state->dir,
                      log_names[i]);
        if (pid_names[i])
            join_path(state->pids[i], sizeof(state->pids[i]), state->dir,
                      pid_names[i]);
    }

    for (int i = 0; i < LOCALLLM_ASSET_COUNT; ++i)
        join_path(state->assets[i], sizeof(state->assets[i]), state->dir,
                  asset_names[i]);

    if (create)
        (void)chmod(state->dir, 0700);
    return state;
}

LocalLLMState *state_create(void) { return state_build(true); }
LocalLLMState *state_create_readonly(void) { return state_build(false); }

void state_destroy(LocalLLMState *state) { free(state); }

const char *state_dir(const LocalLLMState *state)
{
    return state ? state->dir : NULL;
}

const char *state_log_path(const LocalLLMState *state,
                           enum LocalLLMService service)
{
    if (!state || (unsigned)service >= LOCALLLM_SERVICE_COUNT)
        return NULL;
    return state->logs[service];
}

const char *state_pid_path(const LocalLLMState *state,
                           enum LocalLLMService service)
{
    if (!state || (unsigned)service >= LOCALLLM_SERVICE_COUNT)
        return NULL;
    return state->pids[service];
}

const char *state_asset(const LocalLLMState *state, enum LocalLLMAsset asset)
{
    if (!state || (unsigned)asset >= LOCALLLM_ASSET_COUNT)
        return NULL;
    return state->assets[asset];
}

void state_write_pid(const LocalLLMState *state, enum LocalLLMService service,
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
