#include "platform.h"

#include "cli.h"
#include "config.h"
#include "log.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool valid_model_name(const char *model)
{
    if (!model || !*model ||
        strlen(model) >= sizeof(((struct Config *)0)->model))
        return false;

    for (const unsigned char *p = (const unsigned char *)model; *p; ++p)
    {
        if (!(isalnum(*p) || *p == '.' || *p == '_' || *p == '-' || *p == ':' ||
              *p == '/'))
            return false;
    }

    return true;
}

static void parse_port(const char *value, int *target, const char *label)
{
    char *end = NULL;
    errno = 0;
    long port = strtol(value, &end, 10);

    if (errno || !end || end == value || *end || port < 1024 || port > 65535)
        fail("%s port must be an integer between 1024 and 65535.", label);

    *target = (int)port;
}

void parse_args(int argc, char **argv, struct Config *cfg)
{
    bool model_option_seen = false;
    bool context_option_seen = false;
    bool web_port_seen = false;
    bool comfyui_port_seen = false;
    bool searxng_port_seen = false;

    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->model, sizeof(cfg->model), "%s", DEFAULT_MODEL);
    cfg->context = DEFAULT_CONTEXT;
    cfg->web_port = DEFAULT_WEB_PORT;
    cfg->comfyui_port = DEFAULT_COMFYUI_PORT;
    cfg->searxng_port = DEFAULT_SEARXNG_PORT;

    /* No arguments must never trigger installation. */
    if (argc == 1)
    {
        usage(argv[0]);
        exit(EXIT_SUCCESS);
    }

    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0)
        {
            usage(argv[0]);
            exit(EXIT_SUCCESS);
        }
        else if (strcmp(argv[i], "--ollama") == 0)
        {
            cfg->ollama = 1;
        }
        else if (strcmp(argv[i], "--webui") == 0)
        {
            cfg->webui = 1;
        }
        else if (strcmp(argv[i], "--comfyui") == 0)
        {
            cfg->comfyui = 1;
        }
        else if (strcmp(argv[i], "--searxng") == 0)
        {
            cfg->searxng = 1;
        }
        else if (strcmp(argv[i], "--opencode") == 0)
        {
            cfg->opencode = 1;
        }
        else if (strcmp(argv[i], "--humanizer") == 0)
        {
            cfg->humanizer = 1;
        }
        else if (strcmp(argv[i], "--superpowers") == 0)
        {
            cfg->superpowers = 1;
        }
        else if (strcmp(argv[i], "--rtk") == 0)
        {
            cfg->rtk = 1;
        }
        else if (strcmp(argv[i], "--cpu-only") == 0)
        {
            cfg->force_cpu = 1;
        }
        else if (strcmp(argv[i], "--stop-ollama") == 0)
        {
            cfg->stop_ollama = 1;
        }
        else if (strcmp(argv[i], "--stop-webui") == 0)
        {
            cfg->stop_webui = 1;
        }
        else if (strcmp(argv[i], "--stop-comfyui") == 0)
        {
            cfg->stop_comfyui = 1;
        }
        else if (strcmp(argv[i], "--stop-searxng") == 0)
        {
            cfg->stop_searxng = 1;
        }
        else if (strcmp(argv[i], "--stop-all") == 0)
        {
            cfg->stop_ollama = 1;
            cfg->stop_webui = 1;
            cfg->stop_comfyui = 1;
            cfg->stop_searxng = 1;
        }
        else if (strcmp(argv[i], "--doctor") == 0)
        {
            cfg->doctor = 1;
        }
        else if (strcmp(argv[i], "--model") == 0)
        {
            if (i + 1 >= argc)
                fail("--model needs a value.");
            if (!valid_model_name(argv[i + 1]))
                fail("Invalid model name: %s. Use letters, digits, '.', '_', "
                     "'-', ':' or '/'.",
                     argv[i + 1]);

            snprintf(cfg->model, sizeof(cfg->model), "%s", argv[++i]);
            cfg->model_overridden = 1;
            model_option_seen = true;
        }
        else if (strcmp(argv[i], "--context") == 0)
        {
            if (i + 1 >= argc)
                fail("--context needs a token count.");

            char *end = NULL;
            errno = 0;
            long value = strtol(argv[++i], &end, 10);
            if (errno || !end || end == argv[i] || *end || value < 512 ||
                value > 262144)
                fail("Context must be an integer from 512 to 262144 tokens.");

            cfg->context = (int)value;
            cfg->context_overridden = 1;
            context_option_seen = true;
        }
        else if (strcmp(argv[i], "--webui-port") == 0)
        {
            if (i + 1 >= argc)
                fail("--webui-port needs a port number.");
            parse_port(argv[++i], &cfg->web_port, "WebUI");
            web_port_seen = true;
        }
        else if (strcmp(argv[i], "--comfyui-port") == 0)
        {
            if (i + 1 >= argc)
                fail("--comfyui-port needs a port number.");
            parse_port(argv[++i], &cfg->comfyui_port, "ComfyUI");
            comfyui_port_seen = true;
        }
        else if (strcmp(argv[i], "--searxng-port") == 0)
        {
            if (i + 1 >= argc)
                fail("--searxng-port needs a port number.");
            parse_port(argv[++i], &cfg->searxng_port, "SearXNG");
            searxng_port_seen = true;
        }
        else
        {
            fail("Unknown option: %s. Run '%s --help' to see the available "
                 "options.",
                 argv[i], argv[0]);
        }
    }

    bool has_stop = cfg->stop_ollama || cfg->stop_webui || cfg->stop_comfyui ||
                    cfg->stop_searxng;
    bool has_setup = cfg->ollama || cfg->webui || cfg->comfyui ||
                     cfg->searxng || cfg->opencode || cfg->humanizer ||
                     cfg->superpowers || cfg->rtk;

    if (cfg->doctor)
    {
        if (has_stop)
            fail("--doctor cannot be combined with stop flags.");
        return;
    }

    if (has_stop && has_setup)
        fail("Stop flags cannot be combined with setup flags.");

    if (has_stop &&
        (cfg->force_cpu || model_option_seen || context_option_seen ||
         web_port_seen || comfyui_port_seen || searxng_port_seen))
        fail("Stop flags cannot be combined with setup options.");

    if (!cfg->ollama &&
        (cfg->force_cpu || model_option_seen || context_option_seen))
        fail("The --cpu-only, --model and --context options require --ollama.");

    if (!cfg->webui && web_port_seen)
        fail("The --webui-port option requires --webui.");
    if (!cfg->comfyui && comfyui_port_seen)
        fail("The --comfyui-port option requires --comfyui.");
    if (!cfg->searxng && searxng_port_seen)
        fail("The --searxng-port option requires --searxng.");

    if (!has_stop && !has_setup)
    {
        usage(argv[0]);
        exit(EXIT_SUCCESS);
    }
}
