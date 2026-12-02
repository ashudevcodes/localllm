#ifndef LOCALLLM_OPENCODE_H
#define LOCALLLM_OPENCODE_H

#include "config.h"
#include "state.h"

/* Returns a malloc'd pairing URL, or NULL when none could be extracted. */
char *opencode_setup(const struct Config *cfg, const LocalLLMState *state);

/* Returns a malloc'd path to the opencode executable, or NULL. */
char *opencode_resolve(void);

#endif
