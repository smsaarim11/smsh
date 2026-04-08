#include "smsh.h"

shell_state_t g_shell;

char *smsh_strdup(const char *s)
{
    char *d = malloc(strlen(s) + 1);
    if (d) strcpy(d, s);
    return d;
}

static void build_prompt(char *buf, size_t bufsz)
{
    char hostname[256] = "smsh";
    char cwd[PATH_MAX];
    const char *user;

    gethostname(hostname, sizeof(hostname));
    hostname[sizeof(hostname) - 1] = '\0';

    char *dot = strchr(hostname, '.');
    if (dot) *dot = '\0';

    user = getenv("USER");
    if (!user) user = "user";

    if (getcwd(cwd, sizeof(cwd)) == NULL)
        strcpy(cwd, "?");

    const char *home = getenv("HOME");
    const char *display_cwd = cwd;
    char shortened[PATH_MAX];
    if (home && strncmp(cwd, home, strlen(home)) == 0) {
        snprintf(shortened, sizeof(shortened), "~%s", cwd + strlen(home));
        display_cwd = shortened;
    }

    snprintf(buf, bufsz, "\033[1;32m%s@%s\033[0m:\033[1;34m%s\033[0m$ ",
             user, hostname, display_cwd);
}

static int strip_line(char *line)
{
    int len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' ||
                       isspace((unsigned char)line[len - 1])))
        line[--len] = '\0';

    char *p = line;
    while (*p && isspace((unsigned char)*p)) p++;
    return (*p == '\0');
}

static void shell_init(void)
{
    g_shell.shell_terminal = STDIN_FILENO;
    g_shell.shell_is_interactive = isatty(g_shell.shell_terminal);

    if (g_shell.shell_is_interactive) {
        while (tcgetpgrp(g_shell.shell_terminal) != (g_shell.shell_pgid = getpgrp()))
            kill(-g_shell.shell_pgid, SIGTTIN);

        g_shell.shell_pgid = getpid();
        if (setpgid(g_shell.shell_pgid, g_shell.shell_pgid) < 0) {
            perror("smsh: setpgid");
            exit(1);
        }

        tcsetpgrp(g_shell.shell_terminal, g_shell.shell_pgid);
        tcgetattr(g_shell.shell_terminal, &g_shell.shell_tmodes);
    }

    signals_init();
    jobs_init();
    g_shell.hist_count = 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    shell_init();

    char line[SMSH_MAX_LINE];
    char prompt[PATH_MAX + 512];

    while (1) {
        jobs_update_status();

        if (g_shell.shell_is_interactive) {
            build_prompt(prompt, sizeof(prompt));
            fprintf(stderr, "%s", prompt);
            fflush(stderr);
        }

        if (fgets(line, sizeof(line), stdin) == NULL) {
            if (g_shell.shell_is_interactive)
                fprintf(stderr, "\n");
            break;
        }

        if (strip_line(line))
            continue;

        history_add(line);
        token_t tokens[SMSH_MAX_TOKENS];
        int ntokens = lexer_tokenize(line, tokens, SMSH_MAX_TOKENS);
        if (ntokens < 0)
            continue;
        if (ntokens == 0)
            continue;

        pipeline_t pipeline;
        if (parser_parse(tokens, ntokens, &pipeline) < 0) {
            lexer_free_tokens(tokens, ntokens);
            continue;
        }

        if (pipeline.ncmds > 0)
            executor_run_pipeline(&pipeline);

        lexer_free_tokens(tokens, ntokens);
    }

    history_free();
    return 0;
}
