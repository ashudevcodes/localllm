#include "platform.h"

#include "bun.h"
#include "config.h"
#include "fs.h"
#include "humanizer.h"
#include "log.h"
#include "process.h"
#include "state.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * Humanizer is an agent skill, not an executable. OpenCode reads skills from
 * ~/.agents/skills and ~/.config/opencode/skills; ~/.claude/skills is kept so
 * an existing Claude Code install is reused instead of duplicated.
 */
static char *resolve_humanizer_skill(void)
{
    static const char *const suffixes[] = {
        "/.agents/skills/humanizer/SKILL.md",
        "/.config/opencode/skills/humanizer/SKILL.md",
        "/.claude/skills/humanizer/SKILL.md",
    };
    const char *home = getenv("HOME");
    char path[PATH_MAX];

    if (!home || !*home)
        return NULL;

    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i)
    {
        if (snprintf(path, sizeof(path), "%s%s", home, suffixes[i]) >=
            (int)sizeof(path))
            continue;
        if (access(path, R_OK) == 0)
            return strdup(path);
    }
    return NULL;
}

static bool install_with_bun(const LocalAIState *state)
{
    char *bun = bun_resolve(state);
    int rc;

    if (!bun)
        return false;

    INFO("Installing the Humanizer skill with Bun.");
    char *argv[] = {bun,
                    "x",
                    "--bun",
                    "skills",
                    "add",
                    "blader/humanizer",
                    "--global",
                    "--agent",
                    "opencode",
                    "--yes",
                    NULL};
    rc = run_command(bun, argv);
    free(bun);
    return rc == 0;
}

static bool install_skill_directly(void)
{
    const char *home = getenv("HOME");
    char directory[PATH_MAX];
    char destination[PATH_MAX];

    if (!home || !*home)
        return false;
    if (snprintf(directory, sizeof(directory), "%s/.agents/skills/humanizer",
                 home) >= (int)sizeof(directory) ||
        snprintf(destination, sizeof(destination), "%s/SKILL.md", directory) >=
            (int)sizeof(destination))
        return false;

    char *mkdir_argv[] = {"mkdir", "-p", directory, NULL};
    if (run_command("mkdir", mkdir_argv) != 0)
        return false;

    char *curl_argv[] = {"curl",
                         "-fsSL",
                         "--retry",
                         "3",
                         HUMANIZER_SKILL_URL,
                         "-o",
                         destination,
                         NULL};
    return run_command("curl", curl_argv) == 0;
}

static char *extract_version(const char *markdown)
{
    const char *line = markdown;
    bool in_metadata = false;

    while (*line)
    {
        const char *end = strchr(line, '\n');
        size_t length = end ? (size_t)(end - line) : strlen(line);

        if (length > 0 && line[length - 1] == '\r')
            --length;

        if (length == sizeof("metadata:") - 1 &&
            strncmp(line, "metadata:", length) == 0)
        {
            in_metadata = true;
        }
        else if (in_metadata)
        {
            const char *value = line;
            size_t value_length;

            /* A non-indented line closes the metadata block. */
            if (length > 0 && line[0] != ' ' && line[0] != '\t')
                break;

            while (*value == ' ' || *value == '\t')
                ++value;

            if ((size_t)(line + length - value) >=
                    sizeof("version:") - 1 &&
                strncmp(value, "version:", sizeof("version:") - 1) == 0)
            {
                char version[128];

                value += sizeof("version:") - 1;
                while (*value == ' ' || *value == '\t')
                    ++value;

                value_length = (size_t)(line + length - value);
                if (value_length >= sizeof(version))
                    value_length = sizeof(version) - 1;
                memcpy(version, value, value_length);
                version[value_length] = '\0';

                while (value_length > 0 &&
                       isspace((unsigned char)version[value_length - 1]))
                    version[--value_length] = '\0';

                if (value_length >= 2 &&
                    (version[0] == '"' || version[0] == '\'') &&
                    version[value_length - 1] == version[0])
                {
                    version[value_length - 1] = '\0';
                    memmove(version, version + 1, value_length - 1);
                }

                return version[0] ? strdup(version) : NULL;
            }
        }

        if (!end)
            break;
        line = end + 1;
    }
    return NULL;
}

static char *read_humanizer_version(const char *skill_path)
{
    char *content = read_entire_file(skill_path);
    char *version;

    if (!content)
        return NULL;
    version = extract_version(content);
    free(content);
    return version;
}

char *humanizer_setup(const struct Config *cfg, const LocalAIState *state)
{
    char *skill_path;
    char *version = NULL;

    (void)cfg;

    skill_path = resolve_humanizer_skill();
    if (!skill_path)
    {
        bool cli_installed = install_with_bun(state);

        if (cli_installed)
            skill_path = resolve_humanizer_skill();
        if (!skill_path)
        {
            if (cli_installed)
                WARN("Bun finished but SKILL.md was not found. Downloading it "
                     "directly.");
            else
                WARN("Bun could not install Humanizer. Downloading SKILL.md "
                     "directly.");
            if (install_skill_directly())
                skill_path = resolve_humanizer_skill();
        }
        if (!skill_path)
            fail("Humanizer installation failed. Tried Bun and a direct "
                 "SKILL.md download.");
        OK("Humanizer skill installed at %s.", skill_path);
    }
    else
    {
        OK("Humanizer skill is already installed at %s.", skill_path);
    }

    version = read_humanizer_version(skill_path);
    if (version && version[0])
        INFO("Humanizer version: %s", version);

    free(skill_path);
    OK("Humanizer is ready.");
    return version;
}
