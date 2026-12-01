#ifndef LOCALLLM_RESULTS_H
#define LOCALLLM_RESULTS_H

#include <stdbool.h>

/*
 * Outputs collected while setup modules run. The string fields are borrowed
 * pointers owned by main() and remain valid until the summary is printed.
 */
struct RunResults
{
    int webui_port;
    bool comfyui_ready;
    const char *opencode_pair_url;
    const char *rtk_version;
    const char *humanizer_version;
};

#endif
