#ifndef LOCALAI_CONFIG_H
#define LOCALAI_CONFIG_H

#define CPU_MODEL "qwen3:8b"
#define GPU_MODEL "qwen3:8b"
#define DEFAULT_MODEL CPU_MODEL
#define DEFAULT_CONTEXT 4096
#define CPU_CONTEXT 8192
#define CPU_NUM_THREADS 2
#define CPU_MODEL_SUFFIX "-localai"
#define DEFAULT_WEB_PORT 8080
#define DEFAULT_COMFYUI_PORT 8188
#define DEFAULT_SEARXNG_PORT 8888
#define COMFYUI_REPO "https://github.com/comfyanonymous/ComfyUI.git"
#define SEARXNG_REPO "https://github.com/searxng/searxng.git"
#define OLLAMA_HOST "127.0.0.1"
#define OLLAMA_PORT 11434
#define OLLAMA_API "http://127.0.0.1:11434"
#define OLLAMA_INSTALL_URL "https://ollama.com/install.sh"
#define OPENCODE_INSTALL_URL "https://opencode.ai/v2/install"
#define RTK_INSTALL_URL                                                        \
    "https://raw.githubusercontent.com/rtk-ai/rtk/refs/heads/master/"          \
    "install.sh"
#define HUMANIZER_SKILL_URL                                                    \
    "https://raw.githubusercontent.com/blader/humanizer/main/SKILL.md"
#define BUN_INSTALL_URL "https://bun.sh/install"

/*
 * Public command-line configuration. This is a value type that is filled in
 * by the CLI module and read by the setup modules; it is not internal state.
 */
struct Config
{
    char model[256];
    int context;
    int webui;
    int web_port;
    int force_cpu;
    int model_overridden;
    int context_overridden;
    int stop_ollama;
    int stop_webui;
    int comfyui;
    int opencode;
    int rtk;
    int humanizer;
    int comfyui_port;
    int stop_comfyui;
    int searxng;
    int searxng_port;
    int stop_searxng;
    int ollama;
    int doctor;
};

#endif
