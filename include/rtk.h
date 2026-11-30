#ifndef LOCALAI_RTK_H
#define LOCALAI_RTK_H

#include "config.h"
#include "state.h"

/* Returns a malloc'd version string, or NULL when none was reported. */
char *rtk_setup(const struct Config *cfg, const LocalAIState *state);

#endif
