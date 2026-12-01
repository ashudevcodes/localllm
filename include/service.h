#ifndef LOCALLLM_SERVICE_H
#define LOCALLLM_SERVICE_H

#include <stdbool.h>

#include "config.h"
#include "state.h"

bool process_matches(pid_t pid, enum LocalLLMService type,
                     const LocalLLMState *state);
int service_run_control(const struct Config *cfg, const LocalLLMState *state);

#endif
