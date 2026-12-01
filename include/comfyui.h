#ifndef LOCALLLM_COMFYUI_H
#define LOCALLLM_COMFYUI_H

#include <stdbool.h>

#include "config.h"
#include "gpu.h"
#include "state.h"

/* Returns true when ComfyUI is responding after setup. */
bool comfyui_setup(const struct Config *cfg, const LocalLLMState *state,
                   enum GpuBackend backend);

#endif
