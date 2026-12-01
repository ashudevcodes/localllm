#ifndef LOCALAI_STATE_H
#define LOCALAI_STATE_H

#include <sys/types.h>

/*
 * Opaque state object. The full definition lives in src/state/state.c so
 * modules cannot reach into the path table directly.
 */
typedef struct LocalAIState LocalAIState;

enum LocalAIService
{
    LOCALAI_SERVICE_OLLAMA,
    LOCALAI_SERVICE_WEBUI,
    LOCALAI_SERVICE_COMFYUI,
    LOCALAI_SERVICE_SEARXNG,
    LOCALAI_SERVICE_OPENCODE,
    LOCALAI_SERVICE_RTK,
    LOCALAI_SERVICE_HUMANIZER,
    LOCALAI_SERVICE_COUNT
};

enum LocalAIAsset
{
    LOCALAI_ASSET_COMFYUI_DIR,
    LOCALAI_ASSET_COMFYUI_PYTHON,
    LOCALAI_ASSET_COMFYUI_VENV_DIR,
    LOCALAI_ASSET_SEARXNG_DIR,
    LOCALAI_ASSET_SEARXNG_PYTHON,
    LOCALAI_ASSET_SEARXNG_VENV_DIR,
    LOCALAI_ASSET_SEARXNG_SETTINGS,
    LOCALAI_ASSET_SEARXNG_LIMITER,
    LOCALAI_ASSET_JWT,
    LOCALAI_ASSET_SEARXNG_SECRET,
    LOCALAI_ASSET_INFERENCE_REQUEST,
    LOCALAI_ASSET_INFERENCE_RESPONSE,
    LOCALAI_ASSET_GPU_MARKER,
    LOCALAI_ASSET_CPU_MODELFILE,
    LOCALAI_ASSET_COUNT
};

LocalAIState *state_create(void);
LocalAIState *state_create_readonly(void);
void state_destroy(LocalAIState *state);

const char *state_dir(const LocalAIState *state);
const char *state_log_path(const LocalAIState *state,
                           enum LocalAIService service);
const char *state_pid_path(const LocalAIState *state,
                           enum LocalAIService service);
const char *state_asset(const LocalAIState *state, enum LocalAIAsset asset);

void state_write_pid(const LocalAIState *state, enum LocalAIService service,
                     pid_t pid);

#endif
