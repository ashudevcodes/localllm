#include "platform.h"

#include "log.h"
#include "process.h"
#include "python.h"

#include <limits.h>
#include <stdio.h>
#include <unistd.h>

bool python_venv_is_usable(const char *python_path)
{
    if (!python_path || access(python_path, X_OK) != 0)
        return false;

    char *probe[] = {(char *)python_path, "-B", "-c",
                     "import sys; raise SystemExit(0 if sys.prefix != "
                     "sys.base_prefix else 1)",
                     NULL};
    return run_quiet(probe) == 0;
}

void setup_python_venv(const char *state_dir, const char *venv_dir,
                       const char *python_path, const char *label,
                       bool system_site_packages, const char *get_pip_name)
{
    if (!python_venv_is_usable(python_path))
    {
        char *venv[10];
        size_t n = 0;
        venv[n++] = "python3";
        venv[n++] = "-m";
        venv[n++] = "venv";
        venv[n++] = "--clear";
        venv[n++] = "--without-pip";
        if (system_site_packages)
            venv[n++] = "--system-site-packages";
        venv[n++] = (char *)venv_dir;
        venv[n] = NULL;
        INFO("Creating %s virtual environment without ensurepip.", label);
        if (run_command("python3", venv) != 0 ||
            !python_venv_is_usable(python_path))
            fail("Could not create a usable %s Python environment.", label);
    }

    char *pip_check[] = {(char *)python_path, "-m", "pip", "--version", NULL};
    if (run_quiet(pip_check) == 0)
        return;

    char get_pip_path[PATH_MAX];
    if (snprintf(get_pip_path, sizeof(get_pip_path), "%s/%s", state_dir,
                 get_pip_name) >= (int)sizeof(get_pip_path))
        fail("%s pip bootstrap path is too long.", label);

    (void)unlink(get_pip_path);
    char *download[] = {"curl",
                        "-fsSL",
                        "--retry",
                        "3",
                        "https://bootstrap.pypa.io/get-pip.py",
                        "-o",
                        get_pip_path,
                        NULL};
    INFO("%s has no working pip. Downloading the PyPA bootstrap script.",
         label);
    if (run_command("curl", download) != 0)
        fail("Could not download the official pip bootstrap script for %s.",
             label);

    char *bootstrap[] = {(char *)python_path, get_pip_path, NULL};
    if (run_command((char *)python_path, bootstrap) != 0)
    {
        (void)unlink(get_pip_path);
        fail("Could not bootstrap pip inside the %s virtual environment.",
             label);
    }
    (void)unlink(get_pip_path);

    if (run_quiet(pip_check) != 0)
        fail("Pip is still unavailable in %s's environment after "
             "bootstrapping.",
             label);
    OK("%s Python environment and pip are ready.", label);
}
