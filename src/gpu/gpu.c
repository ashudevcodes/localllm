#include "platform.h"

#include "fs.h"
#include "gpu.h"
#include "log.h"
#include "process.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool command_has_output(char *const argv[], char *output,
                               size_t capacity)
{
    if (capture_command(argv, output, capacity) != 0)
        return false;
    output[strcspn(output, "\r\n")] = '\0';
    return output[0] != '\0';
}

static bool has_render_device(void)
{
    DIR *dir = opendir("/dev/dri");
    struct dirent *entry;
    bool found = false;

    if (!dir)
        return false;
    while ((entry = readdir(dir)) != NULL)
    {
        if (strncmp(entry->d_name, "renderD", 7) == 0)
        {
            char device[PATH_MAX];
            if (snprintf(device, sizeof(device), "/dev/dri/%s", entry->d_name) <
                    (int)sizeof(device) &&
                access(device, R_OK | W_OK) == 0)
            {
                found = true;
                break;
            }
        }
    }
    closedir(dir);
    return found;
}

static bool detect_pci_vendor(const char *vendor, char *output, size_t capacity)
{
    char selector[32];
    char *argv[] = {"lspci", "-d", selector, NULL};
    if (snprintf(selector, sizeof(selector), "%s:", vendor) >=
        (int)sizeof(selector))
        return false;
    return command_has_output(argv, output, capacity);
}

enum GpuBackend gpu_detect(bool force_cpu)
{
    char output[2048] = {0};
    enum GpuBackend backend = GPU_BACKEND_CPU;
    bool gpu_hardware_detected = false;

    INFO("Detecting GPU hardware and drivers.");

    if (detect_pci_vendor("10de", output, sizeof(output)))
    {
        gpu_hardware_detected = true;
        INFO("NVIDIA PCI hardware found: %s", output);
    }

    if (command_has_output(
            (char *const[]){"nvidia-smi",
                            "--query-gpu=name,memory.total,driver_version",
                            "--format=csv,noheader", NULL},
            output, sizeof(output)))
    {
        backend = GPU_BACKEND_NVIDIA;
        gpu_hardware_detected = true;
        OK("NVIDIA GPU and driver detected:");
        printf("       %s\n", output);
    }
    else
    {
        memset(output, 0, sizeof(output));
        if (detect_pci_vendor("1002", output, sizeof(output)))
        {
            gpu_hardware_detected = true;
            INFO("AMD PCI hardware found: %s", output);
            if (path_exists("/dev/kfd") && has_render_device())
            {
                backend = GPU_BACKEND_AMD;
                OK("AMD GPU detected. Using ROCm.");
                printf("       %s\n", output);
            }
            else
            {
                WARN("AMD GPU hardware is present, but /dev/kfd or a usable "
                     "DRM render device is missing.");
                WARN("Using CPU. The host needs a working ROCm/amdgpu driver.");
            }
        }
    }

    if (force_cpu)
    {
        backend = GPU_BACKEND_CPU;
        INFO("--cpu-only: GPU acceleration is off for this run.");
    }
    else if (backend == GPU_BACKEND_CPU && !gpu_hardware_detected)
    {
        WARN("No supported NVIDIA/AMD GPU detected. Ollama will use CPU.");
    }
    else if (backend == GPU_BACKEND_CPU && gpu_hardware_detected)
    {
        WARN("GPU hardware is present, but its driver or device nodes are "
             "unavailable.");
        WARN("Ollama will use CPU. In Colab, select a GPU runtime and verify "
             "nvidia-smi.");
    }

    OK("Selected inference backend: %s", gpu_backend_name(backend));
    return backend;
}

const char *gpu_backend_name(enum GpuBackend backend)
{
    switch (backend)
    {
    case GPU_BACKEND_NVIDIA:
        return "NVIDIA GPU";
    case GPU_BACKEND_AMD:
        return "AMD GPU (ROCm)";
    case GPU_BACKEND_CPU:
    default:
        return "CPU";
    }
}

void gpu_configure_environment(enum GpuBackend backend)
{
    if (backend == GPU_BACKEND_CPU)
    {
        setenv("CUDA_VISIBLE_DEVICES", "-1", 1);
        setenv("HIP_VISIBLE_DEVICES", "-1", 1);
        setenv("ROCR_VISIBLE_DEVICES", "-1", 1);
        setenv("GGML_VK_VISIBLE_DEVICES", "-1", 1);
        setenv("OLLAMA_VULKAN", "0", 1);
    }
    else
    {
        /* Do not inherit stale CPU-only masks from an earlier setup. */
        unsetenv("CUDA_VISIBLE_DEVICES");
        unsetenv("HIP_VISIBLE_DEVICES");
        unsetenv("ROCR_VISIBLE_DEVICES");
        unsetenv("GGML_VK_VISIBLE_DEVICES");
        unsetenv("OLLAMA_VULKAN");
    }
}
