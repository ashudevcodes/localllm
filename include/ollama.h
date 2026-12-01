#ifndef LOCALAI_OLLAMA_H
#define LOCALAI_OLLAMA_H

#include "gpu.h"
#include "state.h"

#include <stddef.h>

void ollama_install_if_needed(const LocalAIState *state,
                              enum GpuBackend backend);
void ollama_setup_server(const LocalAIState *state, int context,
                         enum GpuBackend backend);
void ollama_pull_model(const char *model);
void ollama_apply_cpu_profile(const LocalAIState *state, const char *model,
                              int context, char *result, size_t result_size);
void ollama_test_inference(const LocalAIState *state, const char *model);
void ollama_report_placement(enum GpuBackend backend);

#endif
