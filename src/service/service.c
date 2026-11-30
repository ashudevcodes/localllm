#include "platform.h"

#include "config.h"
#include "log.h"
#include "process.h"
#include "service.h"
#include "state.h"
#include "system.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static bool contains_case_insensitive(const char *haystack, const char *needle)
{
    if (!haystack || !needle || !*needle)
        return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; ++p)
    {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) ==
                   tolower((unsigned char)needle[i]))
            ++i;
        if (i == nlen)
            return true;
    }
    return false;
}

static bool argv_has_token_match(char *argv0, char *raw, size_t length,
                                 enum LocalAIService type,
                                 const LocalAIState *state)
{
    const char *base = strrchr(argv0, '/');
    base = base ? base + 1 : argv0;

    if (type == LOCALAI_SERVICE_OLLAMA)
    {
        if (strcmp(base, "ollama") != 0)
            return false;
    }
    else if (type == LOCALAI_SERVICE_WEBUI)
    {
        if (strcmp(base, "node") != 0 && strcmp(base, "nodejs") != 0 &&
            strcmp(base, "npm") != 0 && strcmp(base, "npx") != 0 &&
            strcmp(base, "libre-webui") != 0)
            return false;
    }
    else
    {
        if (strcmp(base, "python") != 0 && strcmp(base, "python3") != 0)
            return false;
        if (type == LOCALAI_SERVICE_SEARXNG &&
            !contains_case_insensitive(
                argv0, state_asset(state, LOCALAI_ASSET_SEARXNG_PYTHON)))
            return false;
    }

    size_t offset = strlen(argv0) + 1;
    while (offset < length)
    {
        const char *arg = raw + offset;
        size_t arg_len = strnlen(arg, length - offset);
        if (arg_len == length - offset && raw[length - 1] != '\0')
            break;

        if (type == LOCALAI_SERVICE_OLLAMA)
        {
            if (arg_len == 5 && memcmp(arg, "serve", 5) == 0)
                return true;
        }
        else
        {
            char token[PATH_MAX];
            size_t copy_len =
                arg_len < sizeof(token) - 1 ? arg_len : sizeof(token) - 1;
            memcpy(token, arg, copy_len);
            token[copy_len] = '\0';
            if (type == LOCALAI_SERVICE_WEBUI &&
                contains_case_insensitive(token, "libre-webui"))
                return true;
            if (type == LOCALAI_SERVICE_COMFYUI &&
                contains_case_insensitive(
                    token, state_asset(state, LOCALAI_ASSET_COMFYUI_DIR)) &&
                contains_case_insensitive(token, "main.py"))
                return true;
            if (type == LOCALAI_SERVICE_SEARXNG &&
                contains_case_insensitive(token, "searx.webapp"))
                return true;
        }
        offset += arg_len + 1;
    }
    return false;
}

bool process_matches(pid_t pid, enum LocalAIService type,
                     const LocalAIState *state)
{
    char path[PATH_MAX];
    char raw[8192];
    FILE *fp;
    size_t n;
    char *first_end;

    if (pid <= 1 || snprintf(path, sizeof(path), "/proc/%ld/cmdline",
                             (long)pid) >= (int)sizeof(path))
        return false;
    fp = fopen(path, "rb");
    if (!fp)
        return false;
    n = fread(raw, 1, sizeof(raw), fp);
    fclose(fp);
    if (n < 2)
        return false;

    first_end = memchr(raw, '\0', n);
    if (!first_end || first_end == raw)
        return false;
    return argv_has_token_match(raw, raw, n, type, state);
}

static bool terminate_verified_process(pid_t pid, enum LocalAIService type,
                                       const LocalAIState *state,
                                       const char *label)
{
    if (!process_matches(pid, type, state))
        return false;

    INFO("Stopping %s (PID %ld).", label, (long)pid);
    if (kill(pid, SIGTERM) != 0 && errno != ESRCH)
    {
        WARN("Could not stop %s PID %ld: %s", label, (long)pid,
             strerror(errno));
        return false;
    }

    for (int attempt = 0; attempt < 25; ++attempt)
    {
        if (!pid_is_running(pid) || !process_matches(pid, type, state))
        {
            OK("%s stopped (PID %ld).", label, (long)pid);
            return true;
        }
        struct timespec delay = {.tv_sec = 0, .tv_nsec = 200000000L};
        nanosleep(&delay, NULL);
    }

    if (process_matches(pid, type, state))
    {
        WARN("%s (PID %ld) did not stop after 5 seconds. Sending SIGKILL.",
             label, (long)pid);
        if (kill(pid, SIGKILL) != 0 && errno != ESRCH)
        {
            WARN("Could not force-stop %s PID %ld: %s", label, (long)pid,
                 strerror(errno));
            return false;
        }
    }

    for (int attempt = 0; attempt < 10; ++attempt)
    {
        if (!pid_is_running(pid) || !process_matches(pid, type, state))
        {
            OK("%s stopped (PID %ld).", label, (long)pid);
            return true;
        }
        struct timespec delay = {.tv_sec = 0, .tv_nsec = 200000000L};
        nanosleep(&delay, NULL);
    }
    WARN("%s PID %ld is still present.", label, (long)pid);
    return false;
}

static bool stop_from_pidfile(const char *path, enum LocalAIService type,
                              const LocalAIState *state, const char *label)
{
    FILE *fp = fopen(path, "r");
    long value;
    pid_t pid;
    bool stopped;

    if (!fp)
        return false;
    if (fscanf(fp, "%ld", &value) != 1 || value <= 1 || value > INT_MAX)
    {
        fclose(fp);
        WARN("Ignoring malformed PID file: %s", path);
        return false;
    }
    fclose(fp);
    pid = (pid_t)value;

    if (!pid_is_running(pid))
    {
        (void)unlink(path);
        return false;
    }
    if (!process_matches(pid, type, state))
    {
        WARN("PID file %s does not point to %s. Leaving it alone.", path,
             label);
        return false;
    }

    stopped = terminate_verified_process(pid, type, state, label);
    if (stopped)
        (void)unlink(path);
    return stopped;
}

static size_t collect_processes(enum LocalAIService type,
                                const LocalAIState *state, pid_t *pids,
                                size_t capacity)
{
    DIR *dir = opendir("/proc");
    struct dirent *entry;
    size_t count = 0;
    if (!dir)
        return 0;

    while ((entry = readdir(dir)) != NULL && count < capacity)
    {
        char *end = NULL;
        long value;
        if (!isdigit((unsigned char)entry->d_name[0]))
            continue;
        value = strtol(entry->d_name, &end, 10);
        if (!end || *end || value <= 1 || value > INT_MAX || value == getpid())
            continue;
        if (process_matches((pid_t)value, type, state))
            pids[count++] = (pid_t)value;
    }
    closedir(dir);
    return count;
}

static bool stop_process_family(enum LocalAIService type,
                                const LocalAIState *state, const char *label)
{
    pid_t pids[128];
    size_t count =
        collect_processes(type, state, pids, sizeof(pids) / sizeof(pids[0]));
    bool stopped_any = false;

    if (count == 0)
        return false;

    for (size_t i = 0; i < count; ++i)
    {
        if (terminate_verified_process(pids[i], type, state, label))
            stopped_any = true;
    }
    return stopped_any;
}

static void stop_ollama_service(const LocalAIState *state)
{
    bool stopped = false;
    if (systemd_is_running())
    {
        char *is_active[] = {"systemctl", "is-active", "--quiet",
                             "ollama.service", NULL};
        if (run_quiet(is_active) == 0)
        {
            char *stop[] = {"systemctl", "stop", "ollama.service", NULL};
            INFO("Stopping the Ollama systemd service.");
            if (run_privileged(stop) != 0)
                WARN("systemctl could not stop ollama.service.");
            else
            {
                OK("Ollama systemd service stopped.");
                stopped = true;
            }
        }
    }

    char legacy_cpu[PATH_MAX];
    char legacy_generic[PATH_MAX];
    const char *home = getenv("HOME");
    if (home && snprintf(legacy_cpu, sizeof(legacy_cpu), "%s/ollama-cpu.pid",
                         home) < (int)sizeof(legacy_cpu))
        stopped |= stop_from_pidfile(legacy_cpu, LOCALAI_SERVICE_OLLAMA, state,
                                     "Ollama");
    if (home && snprintf(legacy_generic, sizeof(legacy_generic),
                         "%s/ollama.pid", home) < (int)sizeof(legacy_generic))
        stopped |= stop_from_pidfile(legacy_generic, LOCALAI_SERVICE_OLLAMA,
                                     state, "Ollama");
    stopped |= stop_from_pidfile(state_pid_path(state, LOCALAI_SERVICE_OLLAMA),
                                 LOCALAI_SERVICE_OLLAMA, state, "Ollama");
    stopped |= stop_process_family(LOCALAI_SERVICE_OLLAMA, state, "Ollama");
    if (!stopped)
        INFO("No Ollama process is running.");
}

static void stop_comfyui_service(const LocalAIState *state)
{
    bool stopped =
        stop_from_pidfile(state_pid_path(state, LOCALAI_SERVICE_COMFYUI),
                          LOCALAI_SERVICE_COMFYUI, state, "ComfyUI");
    stopped |= stop_process_family(LOCALAI_SERVICE_COMFYUI, state, "ComfyUI");
    if (!stopped)
        INFO("No ComfyUI process is running.");
}

static void stop_searxng_service(const LocalAIState *state)
{
    bool stopped =
        stop_from_pidfile(state_pid_path(state, LOCALAI_SERVICE_SEARXNG),
                          LOCALAI_SERVICE_SEARXNG, state, "SearXNG");
    stopped |= stop_process_family(LOCALAI_SERVICE_SEARXNG, state, "SearXNG");
    if (!stopped)
        INFO("No SearXNG process is running.");
}

static void stop_webui_service(const LocalAIState *state)
{
    bool stopped = false;
    char legacy_pid[PATH_MAX];
    const char *home = getenv("HOME");

    if (home && snprintf(legacy_pid, sizeof(legacy_pid), "%s/libre-webui.pid",
                         home) < (int)sizeof(legacy_pid))
        stopped |= stop_from_pidfile(legacy_pid, LOCALAI_SERVICE_WEBUI, state,
                                     "Libre WebUI");
    stopped |= stop_from_pidfile(state_pid_path(state, LOCALAI_SERVICE_WEBUI),
                                 LOCALAI_SERVICE_WEBUI, state, "Libre WebUI");
    stopped |= stop_process_family(LOCALAI_SERVICE_WEBUI, state, "Libre WebUI");
    if (!stopped)
        INFO("No Libre WebUI process is running.");
}

int service_run_control(const struct Config *cfg, const LocalAIState *state)
{
    puts("\nLocalAI service control\n");

    if (cfg->stop_ollama)
        stop_ollama_service(state);
    if (cfg->stop_webui)
        stop_webui_service(state);
    if (cfg->stop_comfyui)
        stop_comfyui_service(state);
    if (cfg->stop_searxng)
        stop_searxng_service(state);

    puts("\nService control finished. Models and UI data were kept.\n");
    return EXIT_SUCCESS;
}
