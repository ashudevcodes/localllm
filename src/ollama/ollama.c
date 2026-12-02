#include "platform.h"

#include "command.h"
#include "config.h"
#include "fs.h"
#include "gpu.h"
#include "log.h"
#include "net.h"
#include "ollama.h"
#include "process.h"
#include "service.h"
#include "state.h"
#include "system.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool stop_managed_ollama(const LocalLLMState *state);

static bool api_ready(int ignored)
{
    (void)ignored;
    return http_probe(OLLAMA_API "/api/version", 2);
}

static void mark_gpu_installer_checked(const LocalLLMState *state)
{
    const char *marker = state_asset(state, LOCALLLM_ASSET_GPU_MARKER);
    int fd = open(marker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
    {
        WARN("Could not create GPU installer marker: %s", strerror(errno));
        return;
    }
    (void)!write(fd, "checked\n", 8);
    close(fd);
    (void)chmod(marker, 0600);
}

void ollama_install_if_needed(const LocalLLMState *state,
                              enum GpuBackend backend)
{
    bool installed = command_exists("ollama");
    const char *marker = state_asset(state, LOCALLLM_ASSET_GPU_MARKER);
    bool gpu_refresh_needed =
        installed && backend != GPU_BACKEND_CPU && !path_exists(marker);

    if (installed && !gpu_refresh_needed)
    {
        OK("Ollama is already installed.");
        return;
    }

    if (gpu_refresh_needed)
    {
        INFO("Detected %s. Rerunning the installer to enable GPU support.",
             gpu_backend_name(backend));
        if (!systemd_is_running() && api_ready(0))
        {
            if (!stop_managed_ollama(state))
            {
                WARN("An Ollama server is already running but is not managed "
                     "by LocalLLM.");
                WARN("Run './localllm --stop-ollama' to stop it, then rerun "
                     "LocalLLM to refresh GPU support.");
                return;
            }
            for (int attempt = 0; attempt < 30 && api_ready(0); ++attempt)
            {
                struct timespec delay = {.tv_sec = 0, .tv_nsec = 200000000L};
                nanosleep(&delay, NULL);
            }
            if (api_ready(0))
                fail("The previous Ollama server did not stop; refusing to "
                     "replace its installation.");
        }
    }
    else
    {
        INFO("Installing Ollama.");
    }

    char installer_path[PATH_MAX];
    if (snprintf(installer_path, sizeof(installer_path), "%s/ollama-install.sh",
                 state_dir(state)) >= (int)sizeof(installer_path))
        fail("Ollama installer path is too long.");
    char *curl_argv[] = {"curl", "-fsSL",        OLLAMA_INSTALL_URL,
                         "-o",   installer_path, NULL};
    if (run_command("curl", curl_argv) != 0)
        fail("Could not download the Ollama installer.");

    char *sh_argv[] = {"sh", installer_path, NULL};
    if (run_privileged(sh_argv) != 0)
        fail("Ollama installation failed. Check that zstd is installed.");
    if (!command_exists("ollama"))
        fail("Installer finished but the ollama executable is not on PATH.");
    if (backend != GPU_BACKEND_CPU)
        mark_gpu_installer_checked(state);
    OK("Ollama is installed.");
}

static int write_systemd_override(const LocalLLMState *state, int context,
                                  enum GpuBackend backend)
{
    char temp_file[PATH_MAX];
    const char *destination =
        "/etc/systemd/system/ollama.service.d/override.conf";
    if (snprintf(temp_file, sizeof(temp_file), "%s/ollama-override.conf",
                 state_dir(state)) >= (int)sizeof(temp_file))
        return -1;

    FILE *fp = fopen(temp_file, "w");
    if (!fp)
        return -1;

    fprintf(fp,
            "[Service]\n"
            "Environment=\"OLLAMA_HOST=127.0.0.1:11434\"\n"
            "Environment=\"OLLAMA_CONTEXT_LENGTH=%d\"\n"
            "Environment=\"OLLAMA_NUM_PARALLEL=1\"\n"
            "Environment=\"OLLAMA_MAX_LOADED_MODELS=1\"\n"
            "Environment=\"OLLAMA_KEEP_ALIVE=5m\"\n",
            context);

    if (backend == GPU_BACKEND_CPU)
    {
        fprintf(fp, "Environment=\"CUDA_VISIBLE_DEVICES=-1\"\n"
                    "Environment=\"HIP_VISIBLE_DEVICES=-1\"\n"
                    "Environment=\"ROCR_VISIBLE_DEVICES=-1\"\n"
                    "Environment=\"GGML_VK_VISIBLE_DEVICES=-1\"\n"
                    "Environment=\"OLLAMA_VULKAN=0\"\n");
    }
    else
    {
        /* Clear CPU masks possibly left by an older LocalLLM configuration. */
        fprintf(fp,
                "UnsetEnvironment=CUDA_VISIBLE_DEVICES HIP_VISIBLE_DEVICES "
                "ROCR_VISIBLE_DEVICES GGML_VK_VISIBLE_DEVICES OLLAMA_VULKAN\n");
    }

    if (fclose(fp) != 0)
        return -1;
    chmod(temp_file, 0600);

    char *mkdir_argv[] = {
        "install", "-d", "-m", "0755", "/etc/systemd/system/ollama.service.d",
        NULL};
    char *install_argv[] = {"install",           "-m", "0644", temp_file,
                            (char *)destination, NULL};
    if (run_privileged(mkdir_argv) != 0 || run_privileged(install_argv) != 0)
        return -1;
    return 0;
}

struct OllamaChild
{
    int context;
    enum GpuBackend backend;
};

static void ollama_child_setup(void *ctx)
{
    struct OllamaChild *child = ctx;
    char context_text[16];
    gpu_configure_environment(child->backend);
    setenv("OLLAMA_HOST", "127.0.0.1:11434", 1);
    snprintf(context_text, sizeof(context_text), "%d", child->context);
    setenv("OLLAMA_CONTEXT_LENGTH", context_text, 1);
    setenv("OLLAMA_NUM_PARALLEL", "1", 1);
    setenv("OLLAMA_MAX_LOADED_MODELS", "1", 1);
    setenv("OLLAMA_KEEP_ALIVE", "5m", 1);
}

static pid_t spawn_ollama_server(const LocalLLMState *state, int context,
                                 enum GpuBackend backend)
{
    struct OllamaChild child = {.context = context, .backend = backend};
    char *args[] = {"ollama", "serve", NULL};
    return spawn_detached(state_log_path(state, LOCALLLM_SERVICE_OLLAMA), NULL,
                          ollama_child_setup, &child, args);
}

static bool managed_ollama_pidfile(const char *path, const LocalLLMState *state)
{
    FILE *fp = fopen(path, "r");
    long pid_value;
    if (!fp)
        return false;
    if (fscanf(fp, "%ld", &pid_value) != 1 || pid_value <= 1 ||
        pid_value > INT_MAX)
    {
        fclose(fp);
        return false;
    }
    fclose(fp);
    return process_matches((pid_t)pid_value, LOCALLLM_SERVICE_OLLAMA, state);
}

static bool stop_managed_ollama(const LocalLLMState *state)
{
    char legacy_pid[PATH_MAX];
    const char *home = getenv("HOME");
    char legacy_generic[PATH_MAX];
    const char *candidates[4];
    size_t count = 0;

    if (home && snprintf(legacy_pid, sizeof(legacy_pid), "%s/ollama-cpu.pid",
                         home) < (int)sizeof(legacy_pid))
        candidates[count++] = legacy_pid;
    if (home && snprintf(legacy_generic, sizeof(legacy_generic),
                         "%s/ollama.pid", home) < (int)sizeof(legacy_generic))
        candidates[count++] = legacy_generic;
    candidates[count++] = state_pid_path(state, LOCALLLM_SERVICE_OLLAMA);

    for (size_t i = 0; i < count; ++i)
    {
        FILE *fp = fopen(candidates[i], "r");
        long pid_value;
        if (!fp)
            continue;
        if (fscanf(fp, "%ld", &pid_value) != 1 || pid_value <= 1)
        {
            fclose(fp);
            continue;
        }
        fclose(fp);

        if (!managed_ollama_pidfile(candidates[i], state))
            continue;

        INFO("Restarting the previous Ollama process (PID %ld) with the new "
             "backend settings.",
             pid_value);
        if (kill((pid_t)pid_value, SIGTERM) != 0 && errno != ESRCH)
            WARN("Could not stop old Ollama PID %ld: %s", pid_value,
                 strerror(errno));
        for (int attempt = 0; attempt < 10; ++attempt)
        {
            if (kill((pid_t)pid_value, 0) != 0 && errno == ESRCH)
                break;
            {
                struct timespec delay = {.tv_sec = 0, .tv_nsec = 200000000L};
                nanosleep(&delay, NULL);
            }
        }
        if (kill((pid_t)pid_value, 0) == 0)
            (void)kill((pid_t)pid_value, SIGKILL);
        unlink(candidates[i]);
        return true;
    }
    return false;
}

void ollama_setup_server(const LocalLLMState *state, int context,
                         enum GpuBackend backend)
{
    if (systemd_is_running())
    {
        INFO("Configuring the Ollama systemd service for %s.",
             gpu_backend_name(backend));
        if (write_systemd_override(state, context, backend) != 0)
            fail("Could not write the Ollama systemd override: %s",
                 strerror(errno));
        char *reload[] = {"systemctl", "daemon-reload", NULL};
        char *restart[] = {"systemctl", "restart", "ollama.service", NULL};
        if (run_privileged(reload) != 0 || run_privileged(restart) != 0)
            fail("Could not restart the Ollama systemd service.");
        OK("Ollama systemd service is running with %s settings.",
           gpu_backend_name(backend));
    }
    else
    {
        if (api_ready(0))
        {
            if (stop_managed_ollama(state))
            {
                for (int attempt = 0; attempt < 20 && api_ready(0); ++attempt)
                {
                    struct timespec delay = {.tv_sec = 0,
                                             .tv_nsec = 200000000L};
                    nanosleep(&delay, NULL);
                }
            }
            else
            {
                OK("Ollama is already running; reusing it.");
                WARN("LocalLLM did not start this server, so it cannot change "
                     "its CPU/GPU settings.");
                WARN("Stop it manually and rerun LocalLLM to change modes.");
                return;
            }
        }

        INFO("systemd is not PID 1 (Colab); starting Ollama as a detached "
             "process.");
        pid_t pid = spawn_ollama_server(state, context, backend);
        if (pid < 0)
            fail("Could not start Ollama: %s", strerror(errno));
        state_write_pid(state, LOCALLLM_SERVICE_OLLAMA, pid);
    }

    INFO("Waiting for Ollama API at %s.", OLLAMA_API);
    if (wait_for_ready(api_ready, 0, 60, 2, -1))
    {
        OK("Ollama API is responding.");
        return;
    }
    fail("Ollama API did not become ready. Check %s",
         state_log_path(state, LOCALLLM_SERVICE_OLLAMA));
}

void ollama_pull_model(const char *model)
{
    char *argv[] = {"ollama", "pull", (char *)model, NULL};
    INFO("Pulling model %s (cached layers will be reused).", model);
    if (run_command("ollama", argv) != 0)
        fail("ollama pull failed for %s.", model);
    OK("Model is available: %s", model);
}

void ollama_apply_cpu_profile(const LocalLLMState *state, const char *model,
                              int context, char *result, size_t result_size)
{
    const char *modelfile = state_asset(state, LOCALLLM_ASSET_CPU_MODELFILE);
    FILE *fp;

    if (snprintf(result, result_size, "%s%s", model, CPU_MODEL_SUFFIX) >=
        (int)result_size)
        fail("Derived CPU model name is too long.");

    fp = fopen(modelfile, "w");
    if (!fp)
        fail("Cannot write the CPU Modelfile: %s", strerror(errno));
    fprintf(fp,
            "FROM %s\n"
            "PARAMETER num_ctx %d\n",
            model, context);
    if (fclose(fp) != 0)
        fail("Cannot write the CPU Modelfile: %s", strerror(errno));
    (void)chmod(modelfile, 0600);

    INFO("Deriving %s with num_ctx=%d for CPU inference (Ollama selects "
         "threads).",
         result, context);
    char *argv[] = {"ollama", "create", result, "-f", (char *)modelfile, NULL};
    if (run_command("ollama", argv) != 0)
        fail("Could not create the CPU model %s.", result);
    OK("CPU model ready: %s", result);
}

static void write_inference_request(const LocalLLMState *state,
                                    const char *model)
{
    const char *request_path =
        state_asset(state, LOCALLLM_ASSET_INFERENCE_REQUEST);
    FILE *fp = fopen(request_path, "w");
    if (!fp)
        fail("Cannot write inference request: %s", strerror(errno));
    fprintf(fp,
            "{\"model\":\"%s\",\"messages\":[{\"role\":\"user\","
            "\"content\":\"Reply exactly with this token: "
            "LOCALLLM_INFERENCE_OK\"}],"
            "\"think\":false,\"stream\":false,"
            "\"options\":{\"num_predict\":64}}\n",
            model);
    fclose(fp);
}

void ollama_test_inference(const LocalLLMState *state, const char *model)
{
    const char *request_path =
        state_asset(state, LOCALLLM_ASSET_INFERENCE_REQUEST);
    const char *response_path =
        state_asset(state, LOCALLLM_ASSET_INFERENCE_RESPONSE);
    char *argv[] = {"curl",
                    "-fsS",
                    "--max-time",
                    "600",
                    "http://127.0.0.1:11434/api/chat",
                    "-H",
                    "Content-Type: application/json",
                    "--data-binary",
                    NULL,
                    "-o",
                    (char *)response_path,
                    NULL};
    char data_arg[PATH_MAX + 2];
    char *response;

    write_inference_request(state, model);
    snprintf(data_arg, sizeof(data_arg), "@%s", request_path);
    argv[8] = data_arg;

    INFO("Testing chat inference (think=false).");
    if (run_command("curl", argv) != 0)
        fail("Inference request failed. Check the model, API and %s",
             state_log_path(state, LOCALLLM_SERVICE_OLLAMA));

    response = read_entire_file(response_path);
    if (!response)
        fail("Could not read the inference response.");

    if (!strstr(response, "LOCALLLM_INFERENCE_OK"))
    {
        fprintf(stderr, "\nRaw response:\n%s\n", response);
        free(response);
        fail("The API returned JSON, but the expected test token was not "
             "found.");
    }

    free(response);
    OK("Inference test passed: model generated LOCALLLM_INFERENCE_OK.");
}

void ollama_report_placement(enum GpuBackend backend)
{
    char ps_output[4096] = {0};
    char *ps_argv[] = {"ollama", "ps", NULL};

    INFO("Checking Ollama's loaded-model placement:");
    if (capture_command(ps_argv, ps_output, sizeof(ps_output)) != 0)
    {
        WARN("Could not query `ollama ps`.");
        return;
    }

    printf("%s", ps_output);

    if (strstr(ps_output, "100% CPU"))
    {
        if (backend == GPU_BACKEND_CPU)
            OK("Ollama is running on CPU as selected.");
        else
            WARN("A GPU is available, but the model is running on CPU. Check "
                 "the Ollama log and GPU runtime.");
    }
    else if (strstr(ps_output, "100% GPU") || strstr(ps_output, "GPU"))
    {
        OK("Ollama is using the GPU.");
    }
    else
    {
        WARN("Could not read processor placement from `ollama ps`. Check the "
             "output above.");
    }
}
