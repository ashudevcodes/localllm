#include "platform.h"

#include "bun.h"
#include "config.h"
#include "log.h"
#include "opencode.h"
#include "process.h"
#include "superpowers.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * Superpowers is an OpenCode plugin, not a plain skill. `opencode plugin add`
 * registers it in global OpenCode config; the plugin bundles `brainstorming`.
 * No hand-rolled JSON and no inline scripting.
 */
#define SUPERPOWERS_PLUGIN_SPEC                                                \
    "superpowers@git+https://github.com/obra/superpowers.git"

#define BRAINSTORMING_SKILL_ID "brainstorming"

static bool skill_present_in_root(const char *root)
{
    char path[PATH_MAX];

    if (!root || !*root)
        return false;
    if (snprintf(path, sizeof(path), "%s/%s/SKILL.md", root,
                 BRAINSTORMING_SKILL_ID) >= (int)sizeof(path))
        return false;
    return access(path, R_OK) == 0;
}

static void verify_brainstorming(void)
{
    const char *home = getenv("HOME");
    const char *xdg = getenv("XDG_CONFIG_HOME");
    char base[PATH_MAX];
    bool found = false;

    /* `brainstorming` is bundled by the Superpowers plugin; these are
       best-effort standalone checks. */
    if (home)
    {
        if (snprintf(base, sizeof(base), "%s/.agents/skills", home) <
            (int)sizeof(base))
            found = found || skill_present_in_root(base);
        if (snprintf(base, sizeof(base), "%s/.claude/skills", home) <
            (int)sizeof(base))
            found = found || skill_present_in_root(base);
        if (snprintf(base, sizeof(base), "%s/.config/opencode/skills", home) <
            (int)sizeof(base))
            found = found || skill_present_in_root(base);
    }
    if (xdg && *xdg)
    {
        if (snprintf(base, sizeof(base), "%s/opencode/skills", xdg) <
            (int)sizeof(base))
            found = found || skill_present_in_root(base);
    }

    if (found)
        OK("%s skill is available.", BRAINSTORMING_SKILL_ID);
    else
        WARN("%s skill not found in standalone skill dirs; it is normally "
             "provided by the Superpowers plugin.",
             BRAINSTORMING_SKILL_ID);
}

/* Make `bun` discoverable to `opencode plugin add` (its plugin manager). */
static void prepend_bun_to_path(const char *bun)
{
    const char *slash = strrchr(bun, '/');
    const char *old_path = getenv("PATH");
    char dir[PATH_MAX];
    char new_path[PATH_MAX * 2];
    size_t dir_len;

    if (!slash)
        return;

    dir_len = (size_t)(slash - bun);
    if (dir_len >= sizeof(dir))
        return;
    memcpy(dir, bun, dir_len);
    dir[dir_len] = '\0';

    if (!old_path)
        old_path = "";

    if (snprintf(new_path, sizeof(new_path), "%s:%s", dir, old_path) >=
        (int)sizeof(new_path))
        return;

    (void)setenv("PATH", new_path, 1);
}

void superpowers_setup(const struct Config *cfg, const LocalLLMState *state)
{
    char *opencode;
    char *bun;
    char *argv[5];
    int rc;

    (void)cfg;

    INFO("Setting up Superpowers (OpenCode plugin + brainstorming).");

    opencode = opencode_resolve();
    if (!opencode)
        fail("OpenCode was not found. Install it first (e.g. "
             "`localllm --opencode`) or use `localllm --opencode "
             "--superpowers`.");

    /* Use `bun`: ensure it is installed and visible to OpenCode. */
    bun = bun_resolve(state);
    if (!bun)
    {
        free(opencode);
        fail("Bun could not be set up; cannot install Superpowers.");
    }
    prepend_bun_to_path(bun);
    free(bun);

    argv[0] = opencode;
    argv[1] = (char *)"plugin";
    argv[2] = (char *)"add";
    argv[3] = (char *)SUPERPOWERS_PLUGIN_SPEC;
    argv[4] = NULL;

    rc = run_command(opencode, argv);
    free(opencode);

    if (rc != 0)
        fail("`opencode plugin add %s` failed.", SUPERPOWERS_PLUGIN_SPEC);

    OK("Superpowers plugin registered: %s", SUPERPOWERS_PLUGIN_SPEC);

    verify_brainstorming();
    OK("Superpowers is ready.");
}
