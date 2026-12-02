#ifndef LOCALLLM_SUPERPOWERS_H
#define LOCALLLM_SUPERPOWERS_H

#include "config.h"
#include "state.h"

/*
 * Installs and sets up the Superpowers OpenCode plugin
 * (superpowers@git+https://github.com/obra/superpowers.git), which bundles
 * the `brainstorming` skill, using `bun`. Idempotent and non-destructive.
 */
void superpowers_setup(const struct Config *cfg, const LocalLLMState *state);

#endif
