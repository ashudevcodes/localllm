#ifndef LOCALLLM_OPENCODE_H
#define LOCALLLM_OPENCODE_H

#include "config.h"
#include "state.h"

/* Returns a malloc'd pairing URL, or NULL when none could be extracted. */
char *opencode_setup(const struct Config *cfg, const LocalLLMState *state);

#endif
