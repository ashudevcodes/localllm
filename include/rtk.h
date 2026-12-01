#ifndef LOCALLLM_RTK_H
#define LOCALLLM_RTK_H

#include "config.h"
#include "state.h"

/* Returns a malloc'd version string, or NULL when none was reported. */
char *rtk_setup(const struct Config *cfg, const LocalLLMState *state);

#endif
