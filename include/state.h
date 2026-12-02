#ifndef LOCALLLM_STATE_H
#define LOCALLLM_STATE_H

#include <sys/types.h>

/*
 * Opaque state object. The full definition lives in src/state/state.c so
 * modules cannot reach into the path table directly.
 */
typedef struct LocalLLMState LocalLLMState;

enum LocalLLMService
{
    LOCALLLM_SERVICE_OLLAMA,
    LOCALLLM_SERVICE_WEBUI,
    LOCALLLM_SERVICE_COMFYUI,
    LOCALLLM_SERVICE_SEARXNG,
    LOCALLLM_SERVICE_OPENCODE,
    LOCALLLM_SERVICE_RTK,
    LOCALLLM_SERVICE_HUMANIZER,
    LOCALLLM_SERVICE_SUPERPOWERS,
    LOCALLLM_SERVICE_COUNT
};

enum LocalLLMAsset
{
    LOCALLLM_ASSET_COMFYUI_DIR,
    LOCALLLM_ASSET_COMFYUI_PYTHON,
    LOCALLLM_ASSET_COMFYUI_VENV_DIR,
    LOCALLLM_ASSET_SEARXNG_DIR,
    LOCALLLM_ASSET_SEARXNG_PYTHON,
    LOCALLLM_ASSET_SEARXNG_VENV_DIR,
    LOCALLLM_ASSET_SEARXNG_SETTINGS,
    LOCALLLM_ASSET_SEARXNG_LIMITER,
    LOCALLLM_ASSET_JWT,
    LOCALLLM_ASSET_SEARXNG_SECRET,
    LOCALLLM_ASSET_INFERENCE_REQUEST,
    LOCALLLM_ASSET_INFERENCE_RESPONSE,
    LOCALLLM_ASSET_GPU_MARKER,
    LOCALLLM_ASSET_CPU_MODELFILE,
    LOCALLLM_ASSET_COUNT
};

LocalLLMState *state_create(void);
LocalLLMState *state_create_readonly(void);
void state_destroy(LocalLLMState *state);

const char *state_dir(const LocalLLMState *state);
const char *state_log_path(const LocalLLMState *state,
                           enum LocalLLMService service);
const char *state_pid_path(const LocalLLMState *state,
                           enum LocalLLMService service);
const char *state_asset(const LocalLLMState *state, enum LocalLLMAsset asset);

void state_write_pid(const LocalLLMState *state, enum LocalLLMService service,
                     pid_t pid);

#endif
