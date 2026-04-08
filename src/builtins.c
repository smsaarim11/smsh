#include "smsh.h"

static const char *builtins[] = {
    "cd", "exit", "history", "jobs", "fg", "bg", NULL
};

int builtin_check(const char *cmd)
{
    for (int i = 0; builtins[i]; i++) {
        if (strcmp(cmd, builtins[i]) == 0)
            return 1;
    }
    return 0;
}

static int builtin_cd(simple_cmd_t *cmd)
{
    const char *dir;

    if (cmd->argc < 2) {
        dir = getenv("HOME");
        if (!dir) {
            struct passwd *pw = getpwuid(getuid());
            dir = pw ? pw->pw_dir : "/";
        }
    } else if (strcmp(cmd->argv[1], "-") == 0) {
        dir = getenv("OLDPWD");
        if (!dir) {
            fprintf(stderr, "smsh: cd: OLDPWD not set\n");
            return 1;
        }
        printf("%s\n", dir);
    } else {
        dir = cmd->argv[1];
    }

    char oldpwd[PATH_MAX];
    if (getcwd(oldpwd, sizeof(oldpwd)) == NULL)
        oldpwd[0] = '\0';

    if (chdir(dir) != 0) {
        fprintf(stderr, "smsh: cd: %s: %s\n", dir, strerror(errno));
        return 1;
    }

    setenv("OLDPWD", oldpwd, 1);

    char newpwd[PATH_MAX];
    if (getcwd(newpwd, sizeof(newpwd)))
        setenv("PWD", newpwd, 1);

    return 0;
}

static int builtin_exit(simple_cmd_t *cmd)
{
    if (jobs_any_stopped()) {
        fprintf(stderr, "smsh: there are stopped jobs\n");
    }

    int code = 0;
    if (cmd->argc >= 2)
        code = atoi(cmd->argv[1]);

    history_free();
    exit(code);
    return 0;
}

static int builtin_history(simple_cmd_t *cmd)
{
    (void)cmd;
    history_print();
    return 0;
}

static int builtin_jobs(simple_cmd_t *cmd)
{
    (void)cmd;
    jobs_update_status();
    jobs_print_all();
    return 0;
}

static int builtin_fg(simple_cmd_t *cmd)
{
    int job_id = 0;
    if (cmd->argc >= 2) {
        const char *arg = cmd->argv[1];
        if (arg[0] == '%') arg++;
        job_id = atoi(arg);
    }
    jobs_continue_fg(job_id);
    return 0;
}

static int builtin_bg(simple_cmd_t *cmd)
{
    int job_id = 0;
    if (cmd->argc >= 2) {
        const char *arg = cmd->argv[1];
        if (arg[0] == '%') arg++;
        job_id = atoi(arg);
    }
    jobs_continue_bg(job_id);
    return 0;
}

int builtin_exec(simple_cmd_t *cmd)
{
    const char *name = cmd->argv[0];

    if (strcmp(name, "cd")      == 0) return builtin_cd(cmd);
    if (strcmp(name, "exit")    == 0) return builtin_exit(cmd);
    if (strcmp(name, "history") == 0) return builtin_history(cmd);
    if (strcmp(name, "jobs")    == 0) return builtin_jobs(cmd);
    if (strcmp(name, "fg")      == 0) return builtin_fg(cmd);
    if (strcmp(name, "bg")      == 0) return builtin_bg(cmd);

    fprintf(stderr, "smsh: unknown builtin: %s\n", name);
    return 1;
}

void history_add(const char *line)
{
    if (g_shell.hist_count < SMSH_HISTORY_MAX) {
        g_shell.history[g_shell.hist_count++] = smsh_strdup(line);
    } else {
        free(g_shell.history[0]);
        memmove(g_shell.history, g_shell.history + 1,
                (SMSH_HISTORY_MAX - 1) * sizeof(char *));
        g_shell.history[SMSH_HISTORY_MAX - 1] = smsh_strdup(line);
    }
}

void history_print(void)
{
    for (int i = 0; i < g_shell.hist_count; i++)
        printf("  %d  %s\n", i + 1, g_shell.history[i]);
}

void history_free(void)
{
    for (int i = 0; i < g_shell.hist_count; i++)
        free(g_shell.history[i]);
    g_shell.hist_count = 0;
}
