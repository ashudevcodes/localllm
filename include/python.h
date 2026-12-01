#ifndef LOCALLLM_PYTHON_H
#define LOCALLLM_PYTHON_H

#include <stdbool.h>

bool python_venv_is_usable(const char *python_path);
void setup_python_venv(const char *state_dir, const char *venv_dir,
                       const char *python_path, const char *label,
                       bool system_site_packages, const char *get_pip_name);

#endif
