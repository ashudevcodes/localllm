#include "platform.h"

#include "comfyui.h"
#include "command.h"
#include "config.h"
#include "git.h"
#include "gpu.h"
#include "log.h"
#include "net.h"
#include "process.h"
#include "python.h"
#include "state.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool comfyui_ready(int port)
{
    char url[128];
    if (snprintf(url, sizeof(url), "http://127.0.0.1:%d/system_stats", port) >=
        (int)sizeof(url))
        return false;
    return http_probe(url, 2);
}

struct ComfyChild
{
    enum GpuBackend backend;
};

static void comfyui_child_setup(void *ctx)
{
    struct ComfyChild *child = ctx;
    setenv("PYTHONUNBUFFERED", "1", 1);
    if (child->backend == GPU_BACKEND_CPU)
    {
        setenv("CUDA_VISIBLE_DEVICES", "-1", 1);
        setenv("HIP_VISIBLE_DEVICES", "-1", 1);
        setenv("ROCR_VISIBLE_DEVICES", "-1", 1);
    }
    else
    {
        unsetenv("CUDA_VISIBLE_DEVICES");
        unsetenv("HIP_VISIBLE_DEVICES");
        unsetenv("ROCR_VISIBLE_DEVICES");
    }
}

static pid_t spawn_comfyui(const LocalLLMState *state, int port,
                           enum GpuBackend backend)
{
    struct ComfyChild child = {.backend = backend};
    const char *comfyui_dir = state_asset(state, LOCALLLM_ASSET_COMFYUI_DIR);
    char port_text[16];
    char main_script[PATH_MAX];
    snprintf(port_text, sizeof(port_text), "%d", port);
    if (snprintf(main_script, sizeof(main_script), "%s/main.py", comfyui_dir) >=
        (int)sizeof(main_script))
        return -1;
    char *args[] = {(char *)state_asset(state, LOCALLLM_ASSET_COMFYUI_PYTHON),
                    main_script,
                    "--listen",
                    "127.0.0.1",
                    "--port",
                    port_text,
                    NULL};
    return spawn_detached(state_log_path(state, LOCALLLM_SERVICE_COMFYUI),
                          comfyui_dir, comfyui_child_setup, &child, args);
}

bool comfyui_setup(const struct Config *cfg, const LocalLLMState *state,
                   enum GpuBackend backend)
{
    char *comfy_deps[] = {"apt-get",      "install",     "-y",
                          "curl",         "git",         "python3",
                          "python3-venv", "python3-pip", NULL};
    const char *comfyui_dir = state_asset(state, LOCALLLM_ASSET_COMFYUI_DIR);
    const char *python = state_asset(state, LOCALLLM_ASSET_COMFYUI_PYTHON);
    const char *venv_dir = state_asset(state, LOCALLLM_ASSET_COMFYUI_VENV_DIR);

    INFO("Installing ComfyUI system packages.");
    if (run_privileged(comfy_deps) != 0)
        fail("Could not install ComfyUI system packages.");
    char *git_check[] = {"git", "--version", NULL};
    char *python_check[] = {"python3", "--version", NULL};
    if (!command_exists("git") || run_quiet(git_check) != 0)
        fail("ComfyUI requires git.");
    if (!command_exists("python3") || run_quiet(python_check) != 0)
        fail("ComfyUI requires Python 3.10 or newer.");

    run_git_sync(comfyui_dir, COMFYUI_REPO, "ComfyUI");

    /*
     * --system-site-packages is intentional so an existing system PyTorch
     * installation remains visible inside ComfyUI's isolated environment.
     */
    setup_python_venv(state_dir(state), venv_dir, python, "ComfyUI", true,
                      "comfyui-get-pip.py");

    char requirements[PATH_MAX];
    if (snprintf(requirements, sizeof(requirements), "%s/requirements.txt",
                 comfyui_dir) >= (int)sizeof(requirements))
        fail("ComfyUI requirements path is too long.");
    char *pip[] = {(char *)python, "-m",         "pip", "install",
                   "-r",           requirements, NULL};
    INFO("Installing ComfyUI Python requirements (this can take several "
         "minutes).");
    if (run_command(python, pip) != 0)
        fail("ComfyUI dependency installation failed. See the pip output "
             "above.");

    char *torch_check[] = {
        (char *)python, "-c",
        "import torch; print('PyTorch:', torch.__version__); print('CUDA:', "
        "torch.cuda.is_available()); print('ROCm:', getattr(torch.version, "
        "'hip', None))",
        NULL};
    INFO("Checking the PyTorch install.");
    if (run_command(python, torch_check) != 0)
        fail("PyTorch is not importable in ComfyUI's environment. Install a "
             "PyTorch build matching your CPU/GPU first.");

    if (comfyui_ready(cfg->comfyui_port))
    {
        OK("ComfyUI is already responding at http://127.0.0.1:%d.",
           cfg->comfyui_port);
        return true;
    }
    if (!port_is_free(cfg->comfyui_port))
        fail("ComfyUI port %d is occupied by another service.",
             cfg->comfyui_port);

    INFO("Starting ComfyUI on 127.0.0.1:%d using %s.", cfg->comfyui_port,
         gpu_backend_name(backend));
    pid_t pid = spawn_comfyui(state, cfg->comfyui_port, backend);
    if (pid < 0)
        fail("Could not start ComfyUI: %s", strerror(errno));
    state_write_pid(state, LOCALLLM_SERVICE_COMFYUI, pid);

    if (wait_for_ready(comfyui_ready, cfg->comfyui_port, 90, 2, pid))
    {
        OK("ComfyUI is responding at http://127.0.0.1:%d.", cfg->comfyui_port);
        return true;
    }
    WARN("ComfyUI did not start. Check %s",
         state_log_path(state, LOCALLLM_SERVICE_COMFYUI));
    return false;
}
