#ifndef LOCALAI_CLI_H
#define LOCALAI_CLI_H

#include "config.h"
#include "gpu.h"
#include "results.h"
#include "state.h"

void usage(const char *program);
void parse_args(int argc, char **argv, struct Config *cfg);
void print_summary(const struct Config *cfg, const LocalAIState *state,
                   enum GpuBackend backend, const struct RunResults *results);

#endif
