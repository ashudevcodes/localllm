#include "platform.h"

#include "command.h"
#include "config.h"
#include "doctor.h"
#include "fs.h"
#include "gpu.h"
#include "log.h"
#include "net.h"
#include "process.h"
#include "python.h"
#include "service.h"
#include "state.h"
#include "system.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>

enum DoctorStatus
{
    DOCTOR_INFO,
    DOCTOR_OK,
    DOCTOR_WARN,
    DOCTOR_FAIL
};

struct DoctorReport
{
    int ok;
    int warnings;
    int failures;
};

static void doctor_report(struct DoctorReport *report, enum DoctorStatus status,
                          const char *fmt, ...)
{
    const char *level = "INFO";
    va_list ap;

    switch (status)
    {
    case DOCTOR_OK:
        level = " OK ";
        report->ok++;
        break;
    case DOCTOR_WARN:
        level = "WARN";
        report->warnings++;
        break;
    case DOCTOR_FAIL:
        level = "ERROR";
        report->failures++;
        break;
    case DOCTOR_INFO:
    default:
        break;
    }

    va_start(ap, fmt);
    log_vmsg(level, fmt, ap);
    va_end(ap);
}

static void doctor_section(const char *title)
{
    printf("\n%s\n", title);
    for (const char *p = title; *p; ++p)
        putchar('-');
    putchar('\n');
    fflush(stdout);
}

static void add_candidate(char paths[][PATH_MAX], size_t *count,
                          size_t capacity, const char *format,
                          const char *value)
{
    if (*count >= capacity)
        return;
    if (snprintf(paths[*count], PATH_MAX, format, value) >= PATH_MAX)
        return;
    (*count)++;
}

static bool resolve_doctor_tool(const char *name, char *out, size_t capacity)
{
    char *resolved = resolve_command(name);
    char paths[4][PATH_MAX];
    size_t count = 0;
    const char *home = getenv("HOME");

    if (resolved)
    {
        snprintf(out, capacity, "%s", resolved);
        free(resolved);
        return true;
    }

    if (home && *home)
    {
        if (strcmp(name, "bun") == 0)
        {
            add_candidate(paths, &count, 4, "%s/.bun/bin/bun", home);
        }
        else if (strcmp(name, "opencode") == 0)
        {
            add_candidate(paths, &count, 4, "%s/.opencode/bin/opencode", home);
            add_candidate(paths, &count, 4, "%s/.local/bin/opencode", home);
        }
        else if (strcmp(name, "rtk") == 0)
        {
            add_candidate(paths, &count, 4, "%s/.local/bin/rtk", home);
        }
    }
    add_candidate(paths, &count, 4, "/usr/local/bin/%s", name);

    for (size_t i = 0; i < count; ++i)
    {
        if (access(paths[i], X_OK) == 0)
        {
            snprintf(out, capacity, "%s", paths[i]);
            return true;
        }
    }
    return false;
}

static bool doctor_tool(struct DoctorReport *report, const char *name,
                        enum DoctorStatus missing, char *out, size_t capacity)
{
    char path[PATH_MAX];

    if (resolve_doctor_tool(name, path, sizeof(path)))
    {
        doctor_report(report, DOCTOR_OK, "%s: %s", name, path);
        if (out && capacity > 0)
            snprintf(out, capacity, "%s", path);
        return true;
    }

    doctor_report(report, missing, "%s: not found%s", name,
                  missing == DOCTOR_INFO ? " (optional)" : "");
    if (out && capacity > 0)
        out[0] = '\0';
    return false;
}

static void trim_quotes(char *value)
{
    size_t length = strlen(value);

    if (length >= 2 && ((value[0] == '"' && value[length - 1] == '"') ||
                        (value[0] == '\'' && value[length - 1] == '\'')))
    {
        memmove(value, value + 1, length - 2);
        value[length - 2] = '\0';
    }
}

static void check_os(struct DoctorReport *report)
{
    FILE *fp = fopen("/etc/os-release", "r");
    char id[64] = "unknown";
    char version[64] = "";
    char pretty[256] = "Linux";
    struct utsname uts;
    bool ubuntu;

    if (fp)
    {
        char line[512];

        while (fgets(line, sizeof(line), fp))
        {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "ID=", 3) == 0)
            {
                snprintf(id, sizeof(id), "%.*s", (int)sizeof(id) - 1, line + 3);
                trim_quotes(id);
            }
            else if (strncmp(line, "VERSION_ID=", 11) == 0)
            {
                snprintf(version, sizeof(version), "%.*s",
                         (int)sizeof(version) - 1, line + 11);
                trim_quotes(version);
            }
            else if (strncmp(line, "PRETTY_NAME=", 12) == 0)
            {
                snprintf(pretty, sizeof(pretty), "%.*s",
                         (int)sizeof(pretty) - 1, line + 12);
                trim_quotes(pretty);
            }
        }
        fclose(fp);
    }
    else
    {
        doctor_report(report, DOCTOR_WARN, "Cannot read /etc/os-release.");
    }

    ubuntu = strcmp(id, "ubuntu") == 0;
    if (ubuntu && version[0])
        doctor_report(report, DOCTOR_OK, "OS: %s (%s).", pretty, version);
    else if (ubuntu)
        doctor_report(report, DOCTOR_OK, "OS: %s.", pretty);
    else
        doctor_report(report, DOCTOR_WARN,
                      "OS: %s. Setup targets Ubuntu 24.04; doctor still runs.",
                      pretty);

    if (uname(&uts) == 0)
        doctor_report(report, DOCTOR_INFO, "Kernel: %s %s (%s).", uts.release,
                      uts.version, uts.machine);
}

static void check_privileges(struct DoctorReport *report)
{
    char *sudo_true[] = {"sudo", "-n", "true", NULL};

    if (geteuid() == 0)
    {
        doctor_report(report, DOCTOR_OK,
                      "Running as root; package installs can proceed.");
        return;
    }

    if (command_exists("sudo") && run_quiet(sudo_true) == 0)
        doctor_report(report, DOCTOR_OK, "Passwordless sudo is available.");
    else
        doctor_report(report, DOCTOR_WARN,
                      "Not root and passwordless sudo is unavailable; setup "
                      "will need a password.");
}

static void check_disk(struct DoctorReport *report, const LocalLLMState *state)
{
    struct statvfs info;
    const char *dir = state_dir(state);
    unsigned long long available;
    double gib;

    if ((!dir || statvfs(dir, &info) != 0) &&
        (!getenv("HOME") || statvfs(getenv("HOME"), &info) != 0))
    {
        doctor_report(report, DOCTOR_WARN,
                      "Could not read free disk space for %s.",
                      dir ? dir : "~/.localllm");
        return;
    }

    available =
        (unsigned long long)info.f_bavail * (unsigned long long)info.f_frsize;
    gib = (double)available / (1024.0 * 1024.0 * 1024.0);
    if (gib < 5.0)
        doctor_report(report, DOCTOR_WARN,
                      "Free disk: %.1f GiB (models may not fit).", gib);
    else
        doctor_report(report, DOCTOR_OK, "Free disk: %.1f GiB.", gib);
}

static void check_ram(struct DoctorReport *report)
{
    FILE *fp = fopen("/proc/meminfo", "r");
    char line[256];
    long available_kb = -1;
    double gib;

    if (!fp)
    {
        doctor_report(report, DOCTOR_WARN, "Cannot read /proc/meminfo.");
        return;
    }

    while (fgets(line, sizeof(line), fp))
    {
        if (strncmp(line, "MemAvailable:", 13) == 0 &&
            sscanf(line + 13, "%ld", &available_kb) == 1)
            break;
    }
    fclose(fp);

    if (available_kb < 0)
    {
        doctor_report(report, DOCTOR_WARN,
                      "Could not read MemAvailable from /proc/meminfo.");
        return;
    }

    gib = (double)available_kb / (1024.0 * 1024.0);
    if (gib < 4.0)
        doctor_report(report, DOCTOR_WARN,
                      "Available RAM: %.1f GiB (low for local models).", gib);
    else
        doctor_report(report, DOCTOR_OK, "Available RAM: %.1f GiB.", gib);
}

static void check_system(struct DoctorReport *report,
                         const LocalLLMState *state)
{
    doctor_section("System");
    check_os(report);
    check_privileges(report);
    check_disk(report, state);
    check_ram(report);
}

static void check_network(struct DoctorReport *report)
{
    doctor_section("Network");
    if (http_probe("https://github.com", 5))
        doctor_report(report, DOCTOR_OK, "Outbound HTTPS to github.com works.");
    else
        doctor_report(report, DOCTOR_WARN,
                      "Could not reach github.com over HTTPS; installs may "
                      "fail.");
}

static void check_tools(struct DoctorReport *report)
{
    char version[128] = {0};
    char *python_version[] = {"python3", "--version", NULL};
    char *pip_version[] = {"python3", "-m", "pip", "--version", NULL};

    doctor_section("Tools");
    doctor_tool(report, "curl", DOCTOR_FAIL, NULL, 0);
    doctor_tool(report, "git", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "python3", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "apt-get", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "lspci", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "systemctl", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "nvidia-smi", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "rocminfo", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "rocm-smi", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "bun", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "ollama", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "opencode", DOCTOR_INFO, NULL, 0);
    doctor_tool(report, "rtk", DOCTOR_INFO, NULL, 0);

    if (command_exists("python3") &&
        capture_command(python_version, version, sizeof(version)) == 0)
    {
        int major = 0;
        int minor = 0;

        version[strcspn(version, "\r\n")] = '\0';
        doctor_report(report, DOCTOR_INFO, "%s", version);
        if (sscanf(version, "Python %d.%d", &major, &minor) == 2 &&
            (major < 3 || (major == 3 && minor < 10)))
            doctor_report(report, DOCTOR_WARN,
                          "SearXNG requires Python 3.10 or newer.");
    }

    if (command_exists("python3") && run_quiet(pip_version) != 0)
        doctor_report(report, DOCTOR_INFO,
                      "System pip is unavailable; venvs bootstrap their own "
                      "pip.");
}

static void check_gpu_env(struct DoctorReport *report, enum GpuBackend backend)
{
    static const char *const names[] = {
        "CUDA_VISIBLE_DEVICES", "HIP_VISIBLE_DEVICES",
        "ROCR_VISIBLE_DEVICES", "GGML_VK_VISIBLE_DEVICES",
        "OLLAMA_VULKAN",
    };
    bool any = false;

    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
    {
        const char *value = getenv(names[i]);

        if (value && *value)
        {
            doctor_report(report, DOCTOR_INFO, "%s=%s", names[i], value);
            any = true;
        }
    }
    if (!any)
        doctor_report(report, DOCTOR_INFO,
                      "No GPU visibility overrides are set in this shell.");

    if (backend == GPU_BACKEND_NVIDIA)
    {
        const char *cuda = getenv("CUDA_VISIBLE_DEVICES");

        if (cuda && strcmp(cuda, "-1") == 0)
            doctor_report(report, DOCTOR_WARN,
                          "CUDA_VISIBLE_DEVICES=-1 masks the detected NVIDIA "
                          "GPU.");
    }
    else if (backend == GPU_BACKEND_AMD)
    {
        const char *hip = getenv("HIP_VISIBLE_DEVICES");
        const char *rocr = getenv("ROCR_VISIBLE_DEVICES");

        if ((hip && strcmp(hip, "-1") == 0) ||
            (rocr && strcmp(rocr, "-1") == 0))
            doctor_report(report, DOCTOR_WARN,
                          "A Radeon visibility variable is set to -1, masking "
                          "the AMD GPU.");
    }
}

static void check_gpu(struct DoctorReport *report, const struct Config *cfg)
{
    enum GpuBackend backend;

    doctor_section("GPU");
    backend = gpu_detect(cfg->force_cpu != 0);
    check_gpu_env(report, backend);

    if (backend == GPU_BACKEND_AMD)
    {
        char groups[512] = {0};
        char *id_argv[] = {"id", "-nG", NULL};

        if (!command_exists("rocminfo"))
            doctor_report(report, DOCTOR_INFO,
                          "rocminfo is not installed (optional).");
        if (!command_exists("rocm-smi"))
            doctor_report(report, DOCTOR_INFO,
                          "rocm-smi is not installed (optional).");
        if (capture_command(id_argv, groups, sizeof(groups)) == 0)
        {
            groups[strcspn(groups, "\r\n")] = '\0';
            if (strstr(groups, "render") || strstr(groups, "video"))
                doctor_report(report, DOCTOR_OK,
                              "User is in the render/video group.");
            else
                doctor_report(report, DOCTOR_WARN,
                              "User is not in the render/video group; /dev/kfd "
                              "may be inaccessible.");
        }
    }
}

static void check_port(struct DoctorReport *report, const char *label, int port,
                       const char *probe_path)
{
    char url[160];

    if (port < 1 || port > 65535)
    {
        doctor_report(report, DOCTOR_WARN, "%s: invalid port %d.", label, port);
        return;
    }

    if (port_is_free(port))
    {
        doctor_report(report, DOCTOR_OK, "%s port %d is free.", label, port);
        return;
    }

    if (probe_path && *probe_path &&
        snprintf(url, sizeof(url), "http://127.0.0.1:%d%s", port, probe_path) <
            (int)sizeof(url) &&
        http_probe(url, 2))
    {
        doctor_report(report, DOCTOR_OK,
                      "%s port %d is serving a matching endpoint.", label,
                      port);
        return;
    }

    doctor_report(report, DOCTOR_WARN,
                  "%s port %d is occupied by another process.", label, port);
}

static void check_ports(struct DoctorReport *report, const struct Config *cfg,
                        bool all)
{
    doctor_section("Ports");
    check_port(report, "Ollama", OLLAMA_PORT, "/api/version");
    if (all || cfg->webui)
        check_port(report, "WebUI", cfg->web_port, "/");
    if (all || cfg->comfyui)
        check_port(report, "ComfyUI", cfg->comfyui_port, "/system_stats");
    if (all || cfg->searxng)
        check_port(report, "SearXNG", cfg->searxng_port, "/healthz");
}

static void check_secret(struct DoctorReport *report, const char *path,
                         const char *label)
{
    struct stat info;
    char *content;
    size_t length;

    if (!path || !*path || stat(path, &info) != 0)
    {
        doctor_report(report, DOCTOR_INFO, "%s: not created yet.", label);
        return;
    }

    content = read_entire_file(path);
    if (!content)
    {
        doctor_report(report, DOCTOR_WARN, "%s: exists but cannot be read.",
                      label);
        return;
    }
    length = strcspn(content, "\r\n");
    free(content);

    if (length < 32)
        doctor_report(report, DOCTOR_WARN,
                      "%s: only %zu characters; expected at least 32.", label,
                      length);
    else
        doctor_report(report, DOCTOR_OK, "%s: present (%zu characters).", label,
                      length);

    if ((info.st_mode & 0777) != 0600)
        doctor_report(report, DOCTOR_WARN, "%s: mode %03o; expected 0600.",
                      label, (unsigned)(info.st_mode & 0777));
}

static void check_pid(struct DoctorReport *report, const LocalLLMState *state,
                      enum LocalLLMService service, const char *label)
{
    const char *path = state_pid_path(state, service);
    char *content;
    char *end = NULL;
    long value;
    bool valid;
    pid_t pid;

    if (!path || !*path || !path_exists(path))
        return;

    content = read_entire_file(path);
    if (!content)
    {
        doctor_report(report, DOCTOR_WARN,
                      "%s: PID file exists but cannot be read.", label);
        return;
    }

    errno = 0;
    value = strtol(content, &end, 10);
    valid = errno == 0 && end != content && value > 1 && value <= INT_MAX;
    free(content);

    if (!valid)
    {
        doctor_report(report, DOCTOR_WARN, "%s: malformed PID file %s.", label,
                      path);
        return;
    }

    pid = (pid_t)value;
    if (!pid_is_running(pid))
    {
        doctor_report(report, DOCTOR_WARN, "%s: stale PID file for PID %ld.",
                      label, value);
        return;
    }
    if (!process_matches(pid, service, state))
    {
        doctor_report(report, DOCTOR_WARN,
                      "%s: PID %ld does not match the recorded service.", label,
                      value);
        return;
    }
    doctor_report(report, DOCTOR_OK, "%s: running (PID %ld).", label, value);
}

static void check_logs(struct DoctorReport *report, const LocalLLMState *state)
{
    static const struct
    {
        enum LocalLLMService service;
        const char *label;
    } items[] = {
        {LOCALLLM_SERVICE_OLLAMA, "Ollama log"},
        {LOCALLLM_SERVICE_WEBUI, "WebUI log"},
        {LOCALLLM_SERVICE_COMFYUI, "ComfyUI log"},
        {LOCALLLM_SERVICE_SEARXNG, "SearXNG log"},
        {LOCALLLM_SERVICE_OPENCODE, "OpenCode log"},
        {LOCALLLM_SERVICE_RTK, "RTK log"},
        {LOCALLLM_SERVICE_HUMANIZER, "Humanizer log"},
    };

    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i)
    {
        const char *path = state_log_path(state, items[i].service);
        struct stat info;

        if (!path || stat(path, &info) != 0)
            continue;

        if (info.st_size > 10 * 1024 * 1024)
            doctor_report(report, DOCTOR_WARN,
                          "%s: %.1f MiB at %s; inspect or truncate it.",
                          items[i].label,
                          (double)info.st_size / (1024.0 * 1024.0), path);
        else
            doctor_report(report, DOCTOR_INFO, "%s: %.1f KiB at %s",
                          items[i].label, (double)info.st_size / 1024.0, path);
    }
}

static void check_state(struct DoctorReport *report, const LocalLLMState *state)
{
    const char *dir = state_dir(state);
    struct stat info;

    doctor_section("State");
    if (dir && stat(dir, &info) == 0)
    {
        if ((info.st_mode & 0777) == 0700)
            doctor_report(report, DOCTOR_OK, "State directory: %s (0700).",
                          dir);
        else
            doctor_report(report, DOCTOR_WARN,
                          "State directory: %s (mode %03o; expected 0700).",
                          dir, (unsigned)(info.st_mode & 0777));
        if (info.st_uid != geteuid())
            doctor_report(report, DOCTOR_WARN,
                          "State directory owner uid %u differs from your uid "
                          "%u.",
                          (unsigned)info.st_uid, (unsigned)geteuid());
    }
    else if (dir && errno == ENOENT)
    {
        doctor_report(report, DOCTOR_INFO,
                      "State directory does not exist yet: %s", dir);
        return;
    }
    else
    {
        doctor_report(report, DOCTOR_FAIL, "Cannot stat the state directory.");
    }

    check_secret(report, state_asset(state, LOCALLLM_ASSET_JWT), "JWT secret");
    check_secret(report, state_asset(state, LOCALLLM_ASSET_SEARXNG_SECRET),
                 "SearXNG secret");

    check_pid(report, state, LOCALLLM_SERVICE_OLLAMA, "Ollama");
    check_pid(report, state, LOCALLLM_SERVICE_WEBUI, "WebUI");
    check_pid(report, state, LOCALLLM_SERVICE_COMFYUI, "ComfyUI");
    check_pid(report, state, LOCALLLM_SERVICE_SEARXNG, "SearXNG");

    check_logs(report, state);
}

static void check_ollama(struct DoctorReport *report, const struct Config *cfg)
{
    char ollama_path[PATH_MAX];
    char api_output[256] = {0};
    char model_output[8192] = {0};
    char ps_output[4096] = {0};
    char *api_argv[] = {
        "curl", "-fsSL", "--max-time", "2", OLLAMA_API "/api/version", NULL};
    bool api_ready;

    doctor_section("Ollama");
    if (!doctor_tool(report, "ollama", cfg->ollama ? DOCTOR_FAIL : DOCTOR_WARN,
                     ollama_path, sizeof(ollama_path)))
        return;

    api_ready = http_probe(OLLAMA_API "/api/version", 2);
    if (!api_ready)
    {
        doctor_report(report, DOCTOR_WARN, "API is not responding at %s.",
                      OLLAMA_API);
    }
    else
    {
        doctor_report(report, DOCTOR_OK, "API is responding at %s.",
                      OLLAMA_API);
        if (capture_command(api_argv, api_output, sizeof(api_output)) == 0)
        {
            api_output[strcspn(api_output, "\r\n")] = '\0';
            if (api_output[0])
                doctor_report(report, DOCTOR_INFO, "API version: %s",
                              api_output);
        }
    }

    if (systemd_is_running())
    {
        char *is_active[] = {"systemctl", "is-active", "--quiet",
                             "ollama.service", NULL};

        if (run_quiet(is_active) == 0)
            doctor_report(report, DOCTOR_OK,
                          "systemd service ollama.service is active.");
        else
            doctor_report(report, DOCTOR_INFO,
                          "systemd service ollama.service is not active.");
    }
    else
    {
        doctor_report(report, DOCTOR_INFO,
                      "systemd is not running; Ollama would run detached.");
    }

    doctor_report(report, DOCTOR_INFO, "Configured model: %s (context %d).",
                  cfg->model, cfg->context);

    if (!api_ready)
        return;

    char *list_argv[] = {ollama_path, "list", NULL};
    if (capture_command(list_argv, model_output, sizeof(model_output)) == 0)
    {
        if (strstr(model_output, cfg->model))
            doctor_report(report, DOCTOR_OK, "Model is available locally: %s.",
                          cfg->model);
        else
            doctor_report(report, DOCTOR_WARN, "Model is not pulled: %s.",
                          cfg->model);
    }
    else
    {
        doctor_report(report, DOCTOR_WARN, "Could not run 'ollama list'.");
    }

    char *ps_argv[] = {ollama_path, "ps", NULL};
    if (capture_command(ps_argv, ps_output, sizeof(ps_output)) == 0)
    {
        for (char *p = ps_output; *p; ++p)
            if (*p == '\r' || *p == '\n')
                *p = ' ';

        doctor_report(report, DOCTOR_INFO, "ollama ps: %s", ps_output);
        if (strstr(ps_output, "100% CPU"))
            doctor_report(report, DOCTOR_INFO, "Loaded model is on CPU.");
        else if (strstr(ps_output, "100% GPU"))
            doctor_report(report, DOCTOR_OK, "Loaded model is on GPU.");
    }
}

static void check_webui(struct DoctorReport *report, const struct Config *cfg)
{
    doctor_section("WebUI");
    doctor_tool(report, "bun", cfg->webui ? DOCTOR_FAIL : DOCTOR_WARN, NULL, 0);
    doctor_report(report, DOCTOR_INFO,
                  "Launch: bun x --bun libre-webui@latest --no-open");
}

static void check_comfyui(struct DoctorReport *report, const struct Config *cfg,
                          const LocalLLMState *state)
{
    const char *dir = state_asset(state, LOCALLLM_ASSET_COMFYUI_DIR);
    const char *python = state_asset(state, LOCALLLM_ASSET_COMFYUI_PYTHON);
    char main_script[PATH_MAX];
    char torch_output[512] = {0};

    (void)cfg;
    doctor_section("ComfyUI");

    if (dir && path_exists(dir))
        doctor_report(report, DOCTOR_OK, "Checkout: %s", dir);
    else
        doctor_report(report, DOCTOR_WARN, "Checkout is missing: %s",
                      dir ? dir : "(unset)");

    if (python && python_venv_is_usable(python))
    {
        char *torch_check[] = {
            (char *)python, "-B", "-c",
            "import torch; print('PyTorch', torch.__version__); "
            "print('CUDA', torch.cuda.is_available()); "
            "print('ROCm', getattr(torch.version, 'hip', None))",
            NULL};

        doctor_report(report, DOCTOR_OK, "Python environment is usable: %s",
                      python);
        if (capture_command(torch_check, torch_output, sizeof(torch_output)) ==
            0)
        {
            for (char *p = torch_output; *p; ++p)
                if (*p == '\r' || *p == '\n')
                    *p = ' ';
            doctor_report(report, DOCTOR_OK, "%s", torch_output);
        }
        else
        {
            doctor_report(report, DOCTOR_WARN,
                          "PyTorch is not importable in the ComfyUI venv.");
        }
    }
    else
    {
        doctor_report(report, DOCTOR_INFO,
                      "ComfyUI Python environment is not set up yet.");
    }

    if (dir &&
        snprintf(main_script, sizeof(main_script), "%s/main.py", dir) <
            (int)sizeof(main_script) &&
        path_exists(main_script))
        doctor_report(report, DOCTOR_OK, "main.py: %s", main_script);
    else
        doctor_report(report, DOCTOR_WARN,
                      "main.py is missing from the checkout.");
}

static void check_searxng(struct DoctorReport *report,
                          const LocalLLMState *state)
{
    const char *python = state_asset(state, LOCALLLM_ASSET_SEARXNG_PYTHON);
    const char *settings = state_asset(state, LOCALLLM_ASSET_SEARXNG_SETTINGS);
    const char *limiter = state_asset(state, LOCALLLM_ASSET_SEARXNG_LIMITER);

    doctor_section("SearXNG");

    if (python && python_venv_is_usable(python))
        doctor_report(report, DOCTOR_OK, "Python environment is usable: %s",
                      python);
    else
        doctor_report(report, DOCTOR_INFO,
                      "SearXNG Python environment is not set up yet.");

    if (settings && path_exists(settings))
        doctor_report(report, DOCTOR_OK, "Settings: %s", settings);
    else
        doctor_report(report, DOCTOR_WARN, "Settings file is missing: %s",
                      settings ? settings : "(unset)");

    if (limiter && path_exists(limiter))
        doctor_report(report, DOCTOR_OK, "Limiter config: %s", limiter);
    else
        doctor_report(report, DOCTOR_INFO,
                      "Limiter config is not created yet.");
}

static void check_opencode(struct DoctorReport *report,
                           const struct Config *cfg, const LocalLLMState *state)
{
    const char *log = state_log_path(state, LOCALLLM_SERVICE_OPENCODE);

    doctor_section("OpenCode");
    doctor_tool(report, "opencode", cfg->opencode ? DOCTOR_FAIL : DOCTOR_WARN,
                NULL, 0);
    if (log && path_exists(log))
        doctor_report(report, DOCTOR_INFO, "Pair log: %s", log);
    else
        doctor_report(report, DOCTOR_INFO, "No pair log yet.");
}

static void check_rtk(struct DoctorReport *report, const struct Config *cfg,
                      const LocalLLMState *state)
{
    char rtk_path[PATH_MAX];
    char version[128] = {0};
    const char *log = state_log_path(state, LOCALLLM_SERVICE_RTK);

    doctor_section("RTK");
    if (doctor_tool(report, "rtk", cfg->rtk ? DOCTOR_FAIL : DOCTOR_WARN,
                    rtk_path, sizeof(rtk_path)))
    {
        char *version_argv[] = {rtk_path, "--version", NULL};

        if (capture_command(version_argv, version, sizeof(version)) == 0)
        {
            version[strcspn(version, "\r\n")] = '\0';
            if (version[0])
                doctor_report(report, DOCTOR_OK, "Version: %s", version);
        }
        else
        {
            doctor_report(report, DOCTOR_WARN,
                          "Could not run 'rtk --version'.");
        }
    }

    if (log && path_exists(log))
        doctor_report(report, DOCTOR_INFO, "Init log: %s", log);
    else
        doctor_report(report, DOCTOR_INFO, "No init log yet.");
}

static void check_humanizer(struct DoctorReport *report,
                            const struct Config *cfg)
{
    static const char *const suffixes[] = {
        "/.agents/skills/humanizer/SKILL.md",
        "/.config/opencode/skills/humanizer/SKILL.md",
        "/.claude/skills/humanizer/SKILL.md",
    };
    const char *home = getenv("HOME");
    char path[PATH_MAX];
    bool found = false;

    doctor_section("Humanizer");
    if (home && *home)
    {
        for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i)
        {
            if (snprintf(path, sizeof(path), "%s%s", home, suffixes[i]) <
                    (int)sizeof(path) &&
                path_exists(path))
            {
                doctor_report(report, DOCTOR_OK, "Skill: %s", path);
                found = true;
                break;
            }
        }
    }

    if (!found)
        doctor_report(report, cfg->humanizer ? DOCTOR_FAIL : DOCTOR_WARN,
                      "Humanizer skill is not installed.");
}

static bool any_component(const struct Config *cfg)
{
    return cfg->ollama || cfg->webui || cfg->comfyui || cfg->searxng ||
           cfg->opencode || cfg->humanizer || cfg->rtk;
}

int doctor_run(const struct Config *cfg, const LocalLLMState *state)
{
    struct DoctorReport report = {0};
    bool all = !any_component(cfg);

    printf("\nLocalLLM doctor\n");
    printf("--------------\n");
    puts("Read-only diagnostics. Nothing is installed, started, or stopped.");

    check_system(&report, state);
    check_network(&report);
    check_tools(&report);
    check_gpu(&report, cfg);
    check_ports(&report, cfg, all);
    check_state(&report, state);

    if (all || cfg->ollama)
        check_ollama(&report, cfg);
    if (all || cfg->webui)
        check_webui(&report, cfg);
    if (all || cfg->comfyui)
        check_comfyui(&report, cfg, state);
    if (all || cfg->searxng)
        check_searxng(&report, state);
    if (all || cfg->opencode)
        check_opencode(&report, cfg, state);
    if (all || cfg->rtk)
        check_rtk(&report, cfg, state);
    if (all || cfg->humanizer)
        check_humanizer(&report, cfg);

    printf("\nDoctor summary\n");
    printf("--------------\n");
    printf("Checks      : %d ok, %d warnings, %d failures\n", report.ok,
           report.warnings, report.failures);

    if (report.failures > 0)
    {
        puts("Result      : problems found. Fix the ERROR lines above.");
        return EXIT_FAILURE;
    }
    if (report.warnings > 0)
    {
        puts("Result      : usable, with warnings.");
        return EXIT_SUCCESS;
    }

    puts("Result      : all checks passed.");
    return EXIT_SUCCESS;
}
