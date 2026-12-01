#ifndef LOCALLLM_DOCTOR_H
#define LOCALLLM_DOCTOR_H

#include "config.h"
#include "state.h"

/*
 * Read-only environment and component diagnostics. Doctor never installs,
 * starts, or stops anything. It returns EXIT_SUCCESS when no check failed.
 * Component flags narrow the report to the selected components.
 */
int doctor_run(const struct Config *cfg, const LocalLLMState *state);

#endif
