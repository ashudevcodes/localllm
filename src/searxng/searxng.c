#include "platform.h"

#include "command.h"
#include "config.h"
#include "git.h"
#include "log.h"
#include "net.h"
#include "process.h"
#include "python.h"
#include "searxng.h"
#include "secret.h"
#include "state.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool searxng_health_ready(int port)
{
    char url[128];
    if (snprintf(url, sizeof(url), "http://127.0.0.1:%d/healthz", port) >=
        (int)sizeof(url))
        return false;

    /* Never run a real search as a startup probe: it would contact every
     * engine. */
    return http_probe(url, 3);
}

struct SearxngChild
{
    int port;
    const char *settings_path;
};

static void searxng_child_setup(void *ctx)
{
    struct SearxngChild *child = ctx;
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", child->port);
    setenv("SEARXNG_SETTINGS_PATH", child->settings_path, 1);
    setenv("SEARXNG_PORT", port_text, 1);
    /*
     * SearXNG requires a contact URL for several upstream engines.
     * Let the user provide a real address, while keeping the default
     * private/local because this instance only binds to loopback.
     */
    const char *contact_url = getenv("SEARXNG_CONTACT_URL");
    if (!contact_url || !*contact_url)
        setenv("SEARXNG_CONTACT_URL", "mailto:localllm@localhost", 1);
    setenv("PYTHONUNBUFFERED", "1", 1);
}

static pid_t spawn_searxng(const LocalLLMState *state, int port)
{
    struct SearxngChild child = {
        .port = port,
        .settings_path = state_asset(state, LOCALLLM_ASSET_SEARXNG_SETTINGS)};
    char *args[] = {(char *)state_asset(state, LOCALLLM_ASSET_SEARXNG_PYTHON),
                    "-m", "searx.webapp", NULL};
    return spawn_detached(state_log_path(state, LOCALLLM_SERVICE_SEARXNG),
                          state_asset(state, LOCALLLM_ASSET_SEARXNG_DIR),
                          searxng_child_setup, &child, args);
}

static void write_searxng_settings(const char *path, const char *secret,
                                   int port)
{
    FILE *fp = fopen(path, "w");
    if (!fp)
        fail("Cannot write SearXNG settings %s: %s", path, strerror(errno));

    fprintf(fp,
            "use_default_settings: true\n"
            "general:\n"
            "  debug: false\n"
            "  instance_name: LocalLLM-SearXNG\n"
            "  contact_url: \"$SEARXNG_CONTACT_URL\"\n"
            "search:\n"
            "  formats:\n"
            "    - html\n"
            "    - json\n"
            "# These engines require a Tor proxy, which this local setup does "
            "not run.\n"
            "engines:\n"
            "  - name: ahmia\n"
            "    inactive: true\n"
            "  - name: torch\n"
            "    inactive: true\n"
            "server:\n"
            "  port: %d\n"
            "  bind_address: 127.0.0.1\n"
            "  secret_key: %s\n"
            "  limiter: false\n"
            "  public_instance: false\n"
            "  image_proxy: true\n",
            port, secret);
    if (fclose(fp) != 0)
        fail("Could not finish writing SearXNG settings.");
    (void)chmod(path, 0600);
}

static void write_searxng_limiter_config(const char *path)
{
    FILE *fp = fopen(path, "w");
    if (!fp)
        fail("Cannot write SearXNG limiter config %s: %s", path,
             strerror(errno));

    /*
     * The local instance runs with server.limiter=false and has no Valkey
     * dependency.  An empty, valid TOML override file keeps SearXNG from
     * warning that its optional limiter configuration file is missing.
     */
    if (fputs("# LocalLLM: request limiter is disabled for this loopback-only "
              "instance.\n",
              fp) == EOF)
    {
        fclose(fp);
        fail("Could not write SearXNG limiter config.");
    }
    if (fclose(fp) != 0)
        fail("Could not finish writing SearXNG limiter config.");
    (void)chmod(path, 0600);
}

void searxng_setup(const struct Config *cfg, const LocalLLMState *state)
{
    char secret[80] = {0};
    const char *searxng_dir = state_asset(state, LOCALLLM_ASSET_SEARXNG_DIR);
    const char *python = state_asset(state, LOCALLLM_ASSET_SEARXNG_PYTHON);
    const char *venv_dir = state_asset(state, LOCALLLM_ASSET_SEARXNG_VENV_DIR);
    const char *settings_path =
        state_asset(state, LOCALLLM_ASSET_SEARXNG_SETTINGS);
    const char *limiter_path =
        state_asset(state, LOCALLLM_ASSET_SEARXNG_LIMITER);
    char *system_deps[] = {"apt-get",
                           "install",
                           "-y",
                           "curl",
                           "git",
                           "python3",
                           "python3-venv",
                           "python3-pip",
                           "python3-dev",
                           "python3-babel",
                           "build-essential",
                           "libxslt1-dev",
                           "zlib1g-dev",
                           "libffi-dev",
                           "libssl-dev",
                           NULL};

    INFO("Installing SearXNG system packages.");
    if (run_privileged(system_deps) != 0)
        fail("Could not install SearXNG system packages.");

    if (!command_exists("git") || !command_exists("python3"))
        fail("SearXNG requires git and Python 3.");

    char *python_version_argv[] = {
        "python3", "-c",
        "import sys; raise SystemExit(0 if sys.version_info >= (3, 10) else 1)",
        NULL};
    if (run_quiet(python_version_argv) != 0)
        fail("SearXNG requires Python 3.10 or newer.");

    run_git_sync(searxng_dir, SEARXNG_REPO, "SearXNG");

    setup_python_venv(state_dir(state), venv_dir, python, "SearXNG", false,
                      "get-pip.py");

    char *pip_upgrade[] = {(char *)python, "-m",        "pip",
                           "install",      "--upgrade", "pip",
                           "setuptools",   "wheel",     NULL};
    INFO("Updating pip and build tools.");
    if (run_command(python, pip_upgrade) != 0)
        fail("Could not prepare SearXNG pip build tools.");

    char *pip_build_deps[] = {
        (char *)python, "-m",     "pip",     "install",
        "--upgrade",    "pyyaml", "msgspec", "typing-extensions",
        "pybind11",     NULL};
    if (run_command(python, pip_build_deps) != 0)
        fail("Could not install SearXNG build dependencies.");

    char *pip_install[] = {(char *)python,
                           "-m",
                           "pip",
                           "install",
                           "--use-pep517",
                           "--no-build-isolation",
                           "-e",
                           (char *)searxng_dir,
                           NULL};
    INFO("Installing SearXNG and its Python dependencies. This can take "
         "several minutes.");
    if (run_command(python, pip_install) != 0)
        fail("SearXNG Python installation failed.");

    write_or_read_secret(state_asset(state, LOCALLLM_ASSET_SEARXNG_SECRET),
                         secret, sizeof(secret));
    write_searxng_settings(settings_path, secret, cfg->searxng_port);
    write_searxng_limiter_config(limiter_path);

    if (searxng_health_ready(cfg->searxng_port))
    {
        OK("SearXNG is already responding on port %d.", cfg->searxng_port);
        return;
    }
    if (!port_is_free(cfg->searxng_port))
        fail("SearXNG port %d is occupied by another service.",
             cfg->searxng_port);

    INFO("Starting SearXNG on 127.0.0.1:%d.", cfg->searxng_port);
    pid_t pid = spawn_searxng(state, cfg->searxng_port);
    if (pid < 0)
        fail("Could not start SearXNG: %s", strerror(errno));
    state_write_pid(state, LOCALLLM_SERVICE_SEARXNG, pid);

    if (wait_for_ready(searxng_health_ready, cfg->searxng_port, 60, 2, pid))
    {
        OK("SearXNG is ready at http://127.0.0.1:%d (JSON output enabled).",
           cfg->searxng_port);
        return;
    }
    fail("SearXNG did not start. Check %s",
         state_log_path(state, LOCALLLM_SERVICE_SEARXNG));
}
