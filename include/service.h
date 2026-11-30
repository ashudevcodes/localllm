#ifndef LOCALAI_SERVICE_H
#define LOCALAI_SERVICE_H

#include <stdbool.h>

#include "config.h"
#include "state.h"

bool process_matches(pid_t pid, enum LocalAIService type,
                     const LocalAIState *state);
int service_run_control(const struct Config *cfg, const LocalAIState *state);

#endif
