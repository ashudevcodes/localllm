#ifndef LOCALLLM_SYSTEM_H
#define LOCALLLM_SYSTEM_H

#include <stdbool.h>

bool os_is_ubuntu(void);
bool systemd_is_running(void);
void print_hardware_summary(void);

#endif
