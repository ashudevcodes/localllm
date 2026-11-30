#include "platform.h"

#include "log.h"
#include "process.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int wait_child(pid_t pid)
{
    int status;
    while (waitpid(pid, &status, 0) < 0)
    {
        if (errno == EINTR)
            continue;
        return 127;
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 127;
}

static void print_command(const char *file, char *const argv[])
{
    (void)file;
    log_run_prefix();
    for (size_t i = 0; argv[i] != NULL; ++i)
    {
        if (i)
            putchar(' ');
        printf("%s", argv[i]);
    }
    putchar('\n');
    fflush(stdout);
}

int run_command(const char *file, char *const argv[])
{
    pid_t pid;
    print_command(file, argv);
    pid = fork();
    if (pid < 0)
    {
        ERROR("fork failed: %s", strerror(errno));
        return 127;
    }
    if (pid == 0)
    {
        execvp(file, argv);
        fprintf(stderr, "Cannot execute %s: %s\n", file, strerror(errno));
        _exit(127);
    }
    return wait_child(pid);
}

int run_quiet(char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0)
        return 127;
    if (pid == 0)
    {
        int fd = open("/dev/null", O_WRONLY);
        if (fd >= 0)
        {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    return wait_child(pid);
}

int capture_command(char *const argv[], char *buffer, size_t capacity)
{
    int pipefd[2];
    pid_t pid;
    size_t used = 0;

    if (capacity == 0 || pipe(pipefd) != 0)
        return 127;

    pid = fork();
    if (pid < 0)
    {
        close(pipefd[0]);
        close(pipefd[1]);
        return 127;
    }
    if (pid == 0)
    {
        int nullfd;
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        nullfd = open("/dev/null", O_WRONLY);
        if (nullfd >= 0)
        {
            dup2(nullfd, STDERR_FILENO);
            close(nullfd);
        }
        execvp(argv[0], argv);
        _exit(127);
    }

    close(pipefd[1]);
    while (used + 1 < capacity)
    {
        ssize_t n = read(pipefd[0], buffer + used, capacity - used - 1);
        if (n > 0)
        {
            used += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        break;
    }
    buffer[used] = '\0';
    close(pipefd[0]);
    return wait_child(pid);
}

int run_privileged(char *const command_argv[])
{
    if (geteuid() == 0)
        return run_command(command_argv[0], command_argv);

    char *sudo_argv[64];
    size_t n = 0;
    sudo_argv[n++] = "sudo";
    for (size_t i = 0; command_argv[i] != NULL && n < 63; ++i)
        sudo_argv[n++] = command_argv[i];
    sudo_argv[n] = NULL;
    return run_command("sudo", sudo_argv);
}

pid_t spawn_detached(const char *log_path, const char *working_dir,
                     ChildSetup setup, void *ctx, char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0)
    {
        int fd;
        const char *home;
        setsid();
        umask(077);
        if (working_dir && *working_dir)
        {
            if (chdir(working_dir) != 0)
                _exit(127);
        }
        else
        {
            home = getenv("HOME");
            if (chdir(home ? home : "/") != 0)
                _exit(127);
        }
        fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (fd >= 0)
        {
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
        }
        close(STDIN_FILENO);
        if (setup)
            setup(ctx);
        execvp(argv[0], argv);
        dprintf(STDERR_FILENO, "exec %s failed: %s\n", argv[0],
                strerror(errno));
        _exit(127);
    }
    return pid;
}

bool pid_is_running(pid_t pid)
{
    char path[PATH_MAX];
    FILE *fp;
    char state = '\0';
    char line[512];

    if (pid <= 1 || kill(pid, 0) != 0)
        return false;
    if (snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid) >=
        (int)sizeof(path))
        return true;
    fp = fopen(path, "r");
    if (!fp)
        return false;
    if (fgets(line, sizeof(line), fp))
    {
        char *right = strrchr(line, ')');
        if (right && right[1] == ' ')
            state = right[2];
    }
    fclose(fp);
    return state != 'Z';
}

bool wait_for_ready(ProbeFn probe, int arg, int attempts, int sleep_seconds,
                    pid_t pid)
{
    for (int i = 0; i < attempts; ++i)
    {
        if (probe(arg))
            return true;
        if (pid > 0 && !pid_is_running(pid))
            break;
        sleep((unsigned)sleep_seconds);
    }
    return false;
}
