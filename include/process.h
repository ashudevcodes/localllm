#ifndef LOCALLLM_PROCESS_H
#define LOCALLLM_PROCESS_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

typedef void (*ChildSetup)(void *ctx);
typedef bool (*ProbeFn)(int arg);

int wait_child(pid_t pid);
int run_command(const char *file, char *const argv[]);
int run_quiet(char *const argv[]);
int capture_command(char *const argv[], char *buffer, size_t capacity);
int run_privileged(char *const argv[]);

pid_t spawn_detached(const char *log_path, const char *working_dir,
                     ChildSetup setup, void *ctx, char *const argv[]);
bool wait_for_ready(ProbeFn probe, int arg, int attempts, int sleep_seconds,
                    pid_t pid);
bool pid_is_running(pid_t pid);

#endif
