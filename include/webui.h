#ifndef LOCALLLM_WEBUI_H
#define LOCALLLM_WEBUI_H

#include "config.h"
#include "state.h"

/* Returns the port the WebUI is (or was already) listening on, or -1. */
int webui_setup(const struct Config *cfg, const LocalLLMState *state);

#endif
