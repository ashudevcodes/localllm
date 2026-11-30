#ifndef LOCALAI_COMFYUI_H
#define LOCALAI_COMFYUI_H

#include <stdbool.h>

#include "config.h"
#include "gpu.h"
#include "state.h"

/* Returns true when ComfyUI is responding after setup. */
bool comfyui_setup(const struct Config *cfg, const LocalAIState *state,
                   enum GpuBackend backend);

#endif
