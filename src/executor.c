#include "smsh.h"

/* executor_run_pipeline:

1. Single built-in, no pipes → run in-process.
2. Otherwise fork N children connected by pipes.
3. Same process group for all children.
4. Foreground: give terminal, wait directly (no job table unless stopped).
5. Background: register as job, return immediately.

*/

static int apply_redirections(simple_cmd_t *cmd)
{
    if (cmd->infile) {
        int fd = open(cmd->infile, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "smsh: %s: %s\n", cmd->infile, strerror(errno));
            return -1;
        }
        dup2(fd, STDIN_FILENO);
        close(fd);
    }

    if (cmd->outfile) {
        int flags = O_WRONLY | O_CREAT;
        flags |= cmd->append ? O_APPEND : O_TRUNC;
        int fd = open(cmd->outfile, flags, 0644);
        if (fd < 0) {
            fprintf(stderr, "smsh: %s: %s\n", cmd->outfile, strerror(errno));
            return -1;
        }
        dup2(fd, STDOUT_FILENO);
        close(fd);
    }

    return 0;
}

static void build_cmdline_str(pipeline_t *pl, char *buf, int bufsz)
{
    int off = 0;
    for (int i = 0; i < pl->ncmds; i++) {
        if (i > 0)
            off += snprintf(buf + off, bufsz - off, " | ");
        for (int a = 0; a < pl->cmds[i].argc; a++) {
            if (a > 0) off += snprintf(buf + off, bufsz - off, " ");
            off += snprintf(buf + off, bufsz - off, "%s", pl->cmds[i].argv[a]);
        }
        if (pl->cmds[i].infile)
            off += snprintf(buf + off, bufsz - off, " < %s", pl->cmds[i].infile);
        if (pl->cmds[i].outfile)
            off += snprintf(buf + off, bufsz - off, " %s %s",
                            pl->cmds[i].append ? ">>" : ">",
                            pl->cmds[i].outfile);
    }
    if (pl->background)
        off += snprintf(buf + off, bufsz - off, " &");
    (void)off;
}


static int wait_fg_group(pid_t pgid, pid_t *pids, int npids,
                         const char *cmdline)
{
    int status;
    pid_t pid;
    int alive[SMSH_MAX_PIPES];

    for (int i = 0; i < npids; i++)
        alive[i] = 1;

    if (g_shell.shell_is_interactive)
        tcsetpgrp(g_shell.shell_terminal, pgid);

    while (1) {
        pid = waitpid(-pgid, &status, WUNTRACED);

        if (pid < 0) {
            if (errno == ECHILD)
                break;
            break;
        }

        for (int k = 0; k < npids; k++) {
            if (pids[k] == pid) {
                if (WIFSTOPPED(status)) {
                    int jid = jobs_add(pgid, pids, npids, cmdline, JOB_STOPPED);
                    job_t *j = jobs_find_by_id(jid);
                    if (j) {
                        for (int m = 0; m < npids; m++) {
                            if (!alive[m]) j->pids[m] = 0;
                        }
                    }
                    fprintf(stderr, "\n[%d]  Stopped\t\t%s\n", jid, cmdline);
                    goto done;
                }
                if (WIFEXITED(status) || WIFSIGNALED(status)) {
                    alive[k] = 0;
                }
                break;
            }
        }

        int all_done = 1;
        for (int m = 0; m < npids; m++) {
            if (alive[m]) { all_done = 0; break; }
        }
        if (all_done)
            break;
    }

done:
    if (g_shell.shell_is_interactive) {
        tcsetpgrp(g_shell.shell_terminal, g_shell.shell_pgid);
        tcgetattr(g_shell.shell_terminal, &g_shell.shell_tmodes);
    }

    return 0;
}

int executor_run_pipeline(pipeline_t *pl)
{
    if (pl->ncmds == 0)
        return 0;

    if (pl->ncmds == 1 && !pl->background &&
        builtin_check(pl->cmds[0].argv[0])) {
        return builtin_exec(&pl->cmds[0]);
    }

    int ncmds = pl->ncmds;
    int pipefds[SMSH_MAX_PIPES - 1][2];
    pid_t pids[SMSH_MAX_PIPES];
    pid_t pgid = 0;

    for (int i = 0; i < ncmds - 1; i++) {
        if (pipe(pipefds[i]) < 0) {
            perror("smsh: pipe");
            return -1;
        }
    }

    for (int i = 0; i < ncmds; i++) {
        pids[i] = fork();

        if (pids[i] < 0) {
            perror("smsh: fork");
            return -1;
        }

        if (pids[i] == 0) {
            /* child */
            signals_default_child();

            if (i == 0) pgid = getpid();
            setpgid(0, pgid);

            if (i > 0)
                dup2(pipefds[i - 1][0], STDIN_FILENO);
            if (i < ncmds - 1)
                dup2(pipefds[i][1], STDOUT_FILENO);

            for (int k = 0; k < ncmds - 1; k++) {
                close(pipefds[k][0]);
                close(pipefds[k][1]);
            }

            if (apply_redirections(&pl->cmds[i]) < 0)
                _exit(1);

            if (builtin_check(pl->cmds[i].argv[0])) {
                int rc = builtin_exec(&pl->cmds[i]);
                _exit(rc);
            }

            execvp(pl->cmds[i].argv[0], pl->cmds[i].argv);
            fprintf(stderr, "smsh: %s: %s\n",
                    pl->cmds[i].argv[0], strerror(errno));
            _exit(127);
        }

        /* parent */
        if (i == 0)
            pgid = pids[0];
        setpgid(pids[i], pgid);
    }

    for (int i = 0; i < ncmds - 1; i++) {
        close(pipefds[i][0]);
        close(pipefds[i][1]);
    }

    char cmdline[SMSH_MAX_LINE];
    build_cmdline_str(pl, cmdline, sizeof(cmdline));

    if (pl->background) {
        int jid = jobs_add(pgid, pids, ncmds, cmdline, JOB_RUNNING);
        if (jid > 0)
            printf("[%d] %d\n", jid, pgid);
        return 0;
    }

    wait_fg_group(pgid, pids, ncmds, cmdline);
    return 0;
}