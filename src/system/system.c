#include "platform.h"

#include "command.h"
#include "fs.h"
#include "log.h"
#include "process.h"
#include "system.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

bool os_is_ubuntu(void)
{
    FILE *fp = fopen("/etc/os-release", "r");
    char line[512];
    bool ubuntu = false;
    char pretty[256] = "Linux";

    if (!fp)
        return false;

    while (fgets(line, sizeof(line), fp))
    {
        if (strncmp(line, "ID=", 3) == 0 && strstr(line, "ubuntu"))
            ubuntu = true;

        if (strncmp(line, "PRETTY_NAME=", 12) == 0)
        {
            snprintf(pretty, sizeof(pretty), "%.*s", (int)sizeof(pretty) - 1,
                     line + 12);
            pretty[strcspn(pretty, "\r\n")] = '\0';
        }
    }

    fclose(fp);

    if (ubuntu)
        OK("Detected %s", pretty);

    return ubuntu;
}

bool systemd_is_running(void)
{
    char comm[64] = {0};
    FILE *fp = fopen("/proc/1/comm", "r");
    if (!fp)
        return false;
    if (!fgets(comm, sizeof(comm), fp))
    {
        fclose(fp);
        return false;
    }
    fclose(fp);
    comm[strcspn(comm, "\r\n")] = '\0';
    return strcmp(comm, "systemd") == 0 && path_exists("/run/systemd/system");
}

void print_hardware_summary(void)
{
    INFO("Hardware summary:");

    long cpu_count = sysconf(_SC_NPROCESSORS_ONLN);
    if (cpu_count > 0)
        printf("  CPU threads : %ld\n", cpu_count);

    FILE *cpuinfo = fopen("/proc/cpuinfo", "r");
    if (cpuinfo)
    {
        char line[512];
        while (fgets(line, sizeof(line), cpuinfo))
        {
            if (strncmp(line, "model name", 10) == 0)
            {
                line[strcspn(line, "\r\n")] = '\0';
                printf("  CPU model   : %s\n",
                       strchr(line, ':') ? strchr(line, ':') + 2 : line);
                break;
            }
        }
        fclose(cpuinfo);
    }

    if (command_exists("free"))
    {
        char *free_argv[] = {"free", "-h", NULL};
        (void)run_command("free", free_argv);
    }
}
