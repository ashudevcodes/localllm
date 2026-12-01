#ifndef LOCALLLM_LOG_H
#define LOCALLLM_LOG_H

#include <stdarg.h>

void log_vmsg(const char *level, const char *fmt, va_list ap);
void log_msg(const char *level, const char *fmt, ...);
void log_run_prefix(void);

#define INFO(...) log_msg("INFO", __VA_ARGS__)
#define OK(...) log_msg(" OK ", __VA_ARGS__)
#define WARN(...) log_msg("WARN", __VA_ARGS__)
#define ERROR(...) log_msg("ERROR", __VA_ARGS__)

void fail(const char *fmt, ...);

#endif
