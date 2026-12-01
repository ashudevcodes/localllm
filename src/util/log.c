#include "platform.h"

#include "log.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool stream_supports_color(FILE *stream)
{
    const char *no_color = getenv("NO_COLOR");
    const char *term = getenv("TERM");

    if (no_color && *no_color)
        return false;
    if (term && strcmp(term, "dumb") == 0)
        return false;
    return isatty(fileno(stream)) != 0;
}

static const char *level_color(const char *level)
{
    if (strcmp(level, " OK ") == 0)
        return "\033[32m";
    if (strcmp(level, "WARN") == 0)
        return "\033[33m";
    if (strcmp(level, "ERROR") == 0)
        return "\033[31m";
    return "\033[36m";
}

void log_vmsg(const char *level, const char *fmt, va_list ap)
{
    bool color = stream_supports_color(stdout);

    if (color)
        printf("%s[%s]\033[0m ", level_color(level), level);
    else
        printf("[%s] ", level);

    vprintf(fmt, ap);
    putchar('\n');
    fflush(stdout);
}

void log_msg(const char *level, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    log_vmsg(level, fmt, ap);
    va_end(ap);
}

void log_run_prefix(void)
{
    if (stream_supports_color(stdout))
        printf("\033[2m[RUN]\033[0m ");
    else
        printf("[RUN] ");
}

void fail(const char *fmt, ...)
{
    va_list ap;
    bool color = stream_supports_color(stderr);

    fflush(stdout);
    fprintf(stderr, "\n");
    if (color)
        fprintf(stderr, "\033[31m[ERROR]\033[0m ");
    else
        fprintf(stderr, "[ERROR] ");

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
    exit(EXIT_FAILURE);
}
