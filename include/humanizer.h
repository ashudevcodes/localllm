#ifndef LOCALAI_HUMANIZER_H
#define LOCALAI_HUMANIZER_H

#include "config.h"
#include "state.h"

/* Returns a malloc'd version string, or NULL when none was reported. */
char *humanizer_setup(const struct Config *cfg, const LocalAIState *state);

#endif
