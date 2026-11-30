#ifndef LOCALAI_BUN_H
#define LOCALAI_BUN_H

#include "state.h"

/*
 * Returns a malloc'd path to the bun executable, installing Bun when it is
 * missing. Returns NULL when Bun cannot be set up.
 */
char *bun_resolve(const LocalAIState *state);

#endif
