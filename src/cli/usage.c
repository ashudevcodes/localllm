#include "platform.h"

#include "cli.h"
#include "config.h"

#include <stdarg.h>
#include <stdio.h>

static void optionf(const char *flags, const char *fmt, ...)
{
    va_list ap;
    printf("  %-21s ", flags);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

static void option(const char *flags, const char *description)
{
    optionf(flags, "%s", description);
}

void usage(const char *program)
{
    printf("Usage: %s [options]\n\n", program);
    puts("LocalLLM installs only the components you select.");
    puts("Run with no options to print this help. Nothing is installed by "
         "default.");

    puts("\nComponents:");
    option("--ollama", "Install Ollama, pull a model, test inference");
    option("--webui", "Start Libre WebUI with an Ollama server");
    option("--comfyui", "Install and start ComfyUI");
    option("--searxng", "Install and start SearXNG");
    option("--opencode", "Install OpenCode and print a pairing link");
    option("--humanizer", "Install the humanizer skill");
    option("--superpowers",
           "Install Superpowers + brainstorming via opencode + Bun");
    option("--rtk", "Install RTK and register its agent hooks");

    puts("\nOllama options (require --ollama):");
    option("--model NAME", "Override automatic GPU/CPU model selection");
    optionf("--context TOKENS", "Context length (default: %d; CPU profile: %d)",
            DEFAULT_CONTEXT, CPU_CONTEXT);
    option("--cpu-only", "Force CPU inference even when a GPU is available");
    printf("    Default GPU model: %s\n", GPU_MODEL);
    printf("    Default CPU model: %s\n", CPU_MODEL);
    printf("    CPU profile: %s%s with num_ctx=%d (Ollama sets threads)\n",
           CPU_MODEL, CPU_MODEL_SUFFIX, CPU_CONTEXT);

    puts("\nComponent options:");
    optionf("--webui-port PORT",
            "Libre WebUI port (default: %d; requires --webui)",
            DEFAULT_WEB_PORT);
    optionf("--comfyui-port PORT",
            "ComfyUI port (default: %d; requires --comfyui)",
            DEFAULT_COMFYUI_PORT);
    optionf("--searxng-port PORT",
            "SearXNG port (default: %d; requires --searxng)",
            DEFAULT_SEARXNG_PORT);

    puts("\nDiagnostics:");
    option("--doctor", "Check the environment without installing anything");

    puts("\nService control (no installs or updates):");
    option("--stop-ollama", "Stop the Ollama server");
    option("--stop-webui", "Stop Libre WebUI");
    option("--stop-comfyui", "Stop ComfyUI");
    option("--stop-searxng", "Stop SearXNG");
    option("--stop-all", "Stop all managed services");
    option("-h, --help", "Show this help");

    puts("\nExamples:");
    printf("  %s --ollama\n", program);
    printf("  %s --ollama --webui --searxng\n", program);
    printf("  %s --webui                 # use an existing Ollama server\n",
           program);
    printf("  %s --ollama --cpu-only\n", program);
    printf("  %s --ollama --model qwen3:8b --context 8192\n", program);
    printf("  %s --comfyui\n", program);
    printf("  %s --opencode --rtk --humanizer --superpowers\n", program);
    printf("  %s --doctor\n", program);
    printf("  %s --doctor --ollama\n", program);
    printf("  %s --stop-all\n", program);

    puts("\nDoctor accepts component flags to focus the report.");
    puts("Stop flags cannot be combined with setup flags or --doctor.");
    puts("Set NO_COLOR=1 to disable colored log output.");
}
