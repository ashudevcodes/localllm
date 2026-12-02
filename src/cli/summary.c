#include "platform.h"

#include "cli.h"
#include "config.h"
#include "gpu.h"
#include "results.h"
#include "state.h"

#include <stdio.h>

static void print_url(const char *label, int port)
{
    printf("%-12s: http://127.0.0.1:%d\n", label, port);
    printf("SSH tunnel  : ssh -N -L %d:127.0.0.1:%d YOUR_SSH_TARGET\n", port,
           port);
}

static void print_log(const LocalLLMState *state, enum LocalLLMService service,
                      const char *label)
{
    printf("%-12s: %s\n", label, state_log_path(state, service));
}

void print_summary(const struct Config *cfg, const LocalLLMState *state,
                   enum GpuBackend backend, const struct RunResults *results)
{
    printf("\nLocalLLM setup summary\n");
    printf("---------------------\n");
    printf("State       : %s\n", state_dir(state));

    if (cfg->ollama)
    {
        printf("Model       : %s\n", cfg->model);
        printf("Backend     : %s\n", gpu_backend_name(backend));
        printf("Context     : %d\n", cfg->context);
        printf("Ollama API  : %s\n", OLLAMA_API);
        print_log(state, LOCALLLM_SERVICE_OLLAMA, "Ollama log");
    }

    if (cfg->webui)
    {
        if (results->webui_port > 0)
            print_url("WebUI", results->webui_port);
        else
            puts("WebUI       : not started (see the log below)");
        print_log(state, LOCALLLM_SERVICE_WEBUI, "WebUI log");
    }

    if (cfg->comfyui)
    {
        if (results->comfyui_ready)
            print_url("ComfyUI", cfg->comfyui_port);
        else
            puts("ComfyUI     : not started (see the log below)");
        print_log(state, LOCALLLM_SERVICE_COMFYUI, "ComfyUI log");
    }

    if (cfg->searxng)
    {
        print_url("SearXNG", cfg->searxng_port);
        printf("Search API  : "
               "http://127.0.0.1:%d/search?q=query&format=json\n",
               cfg->searxng_port);
        print_log(state, LOCALLLM_SERVICE_SEARXNG, "SearXNG log");
    }

    if (cfg->opencode)
    {
        if (results->opencode_pair_url && results->opencode_pair_url[0])
            printf("OpenCode    : %s (one-time, ~5 min)\n",
                   results->opencode_pair_url);
        else
            puts("OpenCode    : no pairing link (see the log below)");
        print_log(state, LOCALLLM_SERVICE_OPENCODE, "OpenCode log");
    }

    if (cfg->humanizer)
    {
        if (results->humanizer_version && results->humanizer_version[0])
            printf("Humanizer   : %s\n", results->humanizer_version);
        else
            puts("Humanizer   : installed");
        print_log(state, LOCALLLM_SERVICE_HUMANIZER, "Humanizer log");
    }

    if (cfg->superpowers)
    {
        puts("Superpowers : installed");
        print_log(state, LOCALLLM_SERVICE_SUPERPOWERS, "Superpowers log");
    }

    if (cfg->rtk)
    {
        if (results->rtk_version && results->rtk_version[0])
            printf("RTK         : %s\n", results->rtk_version);
        else
            puts("RTK         : installed");
        print_log(state, LOCALLLM_SERVICE_RTK, "RTK log");
    }

    if (cfg->ollama)
    {
        puts("\nNext steps:");
        printf("  ollama run %s\n", cfg->model);
        puts("  ./localllm --stop-ollama");
    }

    if (cfg->searxng && cfg->webui)
    {
        puts("\nLibre WebUI search:");
        puts("  Settings > Connections > Search.");
        puts("  Set the SearXNG URL, enable web search, then Test connection.");
        puts(
            "  For non-admin users, enable Web search under User Management >");
        puts("  Access & policies.");
    }

    if (cfg->ollama || cfg->webui || cfg->comfyui || cfg->searxng)
        puts("\nStop services with ./localllm --stop-all.");
}
