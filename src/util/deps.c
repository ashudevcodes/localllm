#include "platform.h"

#include "deps.h"
#include "log.h"
#include "process.h"

void install_dependencies(void)
{
    char *update[] = {"apt-get", "update", NULL};
    char *install[] = {
        "apt-get", "install", "-y",       "curl", "ca-certificates",
        "zstd",    "procps",  "pciutils", "lshw", "unzip",
        NULL};
    INFO("Installing required packages: curl, ca-certificates, zstd, procps, "
         "pciutils, lshw, unzip.");
    INFO("pciutils and lshw let the Ollama installer detect NVIDIA and AMD "
         "GPUs.");
    if (run_privileged(update) != 0)
        fail("apt-get update failed.");
    if (run_privileged(install) != 0)
        fail("Could not install required packages.");
}
