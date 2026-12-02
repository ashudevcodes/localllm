#include "platform.h"

#include "cli.h"
#include "comfyui.h"
#include "config.h"
#include "deps.h"
#include "doctor.h"
#include "gpu.h"
#include "humanizer.h"
#include "log.h"
#include "ollama.h"
#include "opencode.h"
#include "process.h"
#include "results.h"
#include "rtk.h"
#include "searxng.h"
#include "service.h"
#include "state.h"
#include "superpowers.h"
#include "system.h"
#include "webui.h"

#include <stdio.h>
#include <stdlib.h>

static bool setup_requested(const struct Config *cfg)
{
    return cfg->ollama || cfg->webui || cfg->comfyui || cfg->searxng ||
           cfg->opencode || cfg->humanizer || cfg->superpowers || cfg->rtk;
}

static bool stop_requested(const struct Config *cfg)
{
    return cfg->stop_ollama || cfg->stop_webui || cfg->stop_comfyui ||
           cfg->stop_searxng;
}

static void print_components(const struct Config *cfg)
{
    const struct
    {
        bool enabled;
        const char *name;
    } items[] = {
        {cfg->ollama, "ollama"},           {cfg->webui, "webui"},
        {cfg->comfyui, "comfyui"},         {cfg->searxng, "searxng"},
        {cfg->opencode, "opencode"},       {cfg->humanizer, "humanizer"},
        {cfg->superpowers, "superpowers"}, {cfg->rtk, "rtk"},
    };
    bool first = true;

    printf("Components  : ");
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i)
    {
        if (!items[i].enabled)
            continue;
        printf("%s%s", first ? "" : ", ", items[i].name);
        first = false;
    }
    putchar('\n');
}

int main(int argc, char **argv)
{
    struct Config cfg;
    struct RunResults results = {.webui_port = -1};
    enum GpuBackend backend = GPU_BACKEND_CPU;
    char *opencode_url = NULL;
    char *rtk_version = NULL;
    char *humanizer_version = NULL;
    LocalLLMState *state;

    parse_args(argc, argv, &cfg);

    if (cfg.doctor)
    {
        state = state_create_readonly();
        int rc = doctor_run(&cfg, state);
        state_destroy(state);
        return rc;
    }

    /* State paths are needed for setup and stop operations, not for help. */
    state = state_create();

    if (stop_requested(&cfg))
    {
        int rc = service_run_control(&cfg, state);
        state_destroy(state);
        return rc;
    }

    if (!setup_requested(&cfg))
    {
        usage(argv[0]);
        state_destroy(state);
        return EXIT_SUCCESS;
    }

    printf("\nLocalLLM setup\n");
    print_components(&cfg);
    putchar('\n');
    if (!os_is_ubuntu())
        fail("LocalLLM requires Ubuntu 24.04 or a compatible Colab runtime.");

    /* Shared OS/Python tools are installed only for an explicit setup. */
    install_dependencies();

    if (cfg.ollama)
    {
        print_hardware_summary();
        backend = gpu_detect(cfg.force_cpu != 0);

        if (!cfg.model_overridden)
        {
            const char *selected_model =
                backend == GPU_BACKEND_CPU ? CPU_MODEL : GPU_MODEL;
            snprintf(cfg.model, sizeof(cfg.model), "%s", selected_model);
            INFO("Selected %s model: %s", gpu_backend_name(backend), cfg.model);
        }
        else
        {
            INFO("Using requested model: %s", cfg.model);
        }

        if (backend == GPU_BACKEND_CPU && !cfg.context_overridden)
            cfg.context = CPU_CONTEXT;

        ollama_install_if_needed(state, backend);

        char *ollama_version[] = {"ollama", "--version", NULL};
        (void)run_command("ollama", ollama_version);

        ollama_setup_server(state, cfg.context, backend);
        ollama_pull_model(cfg.model);
        if (backend == GPU_BACKEND_CPU)
        {
            char cpu_model[sizeof(cfg.model)];
            ollama_apply_cpu_profile(state, cfg.model, cfg.context, cpu_model,
                                     sizeof(cpu_model));
            snprintf(cfg.model, sizeof(cfg.model), "%s", cpu_model);
        }
        ollama_test_inference(state, cfg.model);
        ollama_report_placement(backend);
    }

    if (cfg.searxng)
        searxng_setup(&cfg, state);
    if (cfg.webui)
        results.webui_port = webui_setup(&cfg, state);
    if (cfg.comfyui)
        results.comfyui_ready = comfyui_setup(&cfg, state, backend);
    if (cfg.opencode)
        opencode_url = opencode_setup(&cfg, state);
    if (cfg.humanizer)
        humanizer_version = humanizer_setup(&cfg, state);
    if (cfg.superpowers)
        superpowers_setup(&cfg, state);
    if (cfg.rtk)
        rtk_version = rtk_setup(&cfg, state);

    results.opencode_pair_url = opencode_url;
    results.rtk_version = rtk_version;
    results.humanizer_version = humanizer_version;

    print_summary(&cfg, state, backend, &results);

    free(opencode_url);
    free(rtk_version);
    free(humanizer_version);
    state_destroy(state);
    return EXIT_SUCCESS;
}
