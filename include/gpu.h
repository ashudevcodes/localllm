#ifndef LOCALLLM_GPU_H
#define LOCALLLM_GPU_H

#include <stdbool.h>

enum GpuBackend
{
    GPU_BACKEND_CPU = 0,
    GPU_BACKEND_NVIDIA,
    GPU_BACKEND_AMD
};

enum GpuBackend gpu_detect(bool force_cpu);
const char *gpu_backend_name(enum GpuBackend backend);
void gpu_configure_environment(enum GpuBackend backend);

#endif
