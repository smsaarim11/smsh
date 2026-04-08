#include "smsh.h"

void jobs_init(void)
{
    memset(g_shell.jobs, 0, sizeof(g_shell.jobs));
    g_shell.next_job_id = 1;
}

static int find_free_slot(void)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        if (!g_shell.jobs[i].active)
            return i;
    }
    return -1;
}

int jobs_add(pid_t pgid, pid_t *pids, int npids,
             const char *cmdline, job_state_t state)
{
    int slot = find_free_slot();
    if (slot < 0) {
        fprintf(stderr, "smsh: too many jobs\n");
        return -1;
    }

    job_t *j = &g_shell.jobs[slot];
    j->id     = g_shell.next_job_id++;
    j->pgid   = pgid;
    j->npids  = npids;
    j->state  = state;
    j->active = 1;

    for (int i = 0; i < npids && i < SMSH_MAX_PIPES; i++)
        j->pids[i] = pids[i];

    strncpy(j->cmdline, cmdline, SMSH_MAX_LINE - 1);
    j->cmdline[SMSH_MAX_LINE - 1] = '\0';

    return j->id;
}

void jobs_remove(int job_id)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        if (g_shell.jobs[i].active && g_shell.jobs[i].id == job_id) {
            g_shell.jobs[i].active = 0;
            return;
        }
    }
}

job_t *jobs_find_by_id(int job_id)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        if (g_shell.jobs[i].active && g_shell.jobs[i].id == job_id)
            return &g_shell.jobs[i];
    }
    return NULL;
}

job_t *jobs_find_by_pgid(pid_t pgid)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        if (g_shell.jobs[i].active && g_shell.jobs[i].pgid == pgid)
            return &g_shell.jobs[i];
    }
    return NULL;
}

void jobs_update_status(void)
{
    pid_t pid;
    int   status;

    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        for (int i = 0; i < SMSH_MAX_JOBS; i++) {
            job_t *j = &g_shell.jobs[i];
            if (!j->active) continue;

            for (int k = 0; k < j->npids; k++) {
                if (j->pids[k] == pid) {
                    if (WIFEXITED(status) || WIFSIGNALED(status)) {
                        j->pids[k] = 0;
                        int all_done = 1;
                        for (int m = 0; m < j->npids; m++) {
                            if (j->pids[m] != 0) { all_done = 0; break; }
                        }
                        if (all_done)
                            j->state = JOB_DONE;
                    } else if (WIFSTOPPED(status)) {
                        j->state = JOB_STOPPED;
                    } else if (WIFCONTINUED(status)) {
                        j->state = JOB_RUNNING;
                    }
                    goto next;
                }
            }
        }
        next:;
    }

    /* print aad remove completed background jobs */
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        job_t *j = &g_shell.jobs[i];
        if (j->active && j->state == JOB_DONE) {
            printf("[%d]  Done\t\t%s\n", j->id, j->cmdline);
            j->active = 0;
        }
    }
}

void jobs_print_all(void)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        job_t *j = &g_shell.jobs[i];
        if (!j->active) continue;

        const char *state_str;
        switch (j->state) {
        case JOB_RUNNING: state_str = "Running";  break;
        case JOB_STOPPED: state_str = "Stopped";  break;
        case JOB_DONE:    state_str = "Done";      break;
        default:          state_str = "Unknown";   break;
        }
        printf("[%d]  %s\t\t%s\n", j->id, state_str, j->cmdline);
    }
}

int jobs_any_stopped(void)
{
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        if (g_shell.jobs[i].active && g_shell.jobs[i].state == JOB_STOPPED)
            return 1;
    }
    return 0;
}

void jobs_wait_for_fg(job_t *job)
{
    int status;
    pid_t pid;

    if (g_shell.shell_is_interactive)
        tcsetpgrp(g_shell.shell_terminal, job->pgid);

    while (1) {
        pid = waitpid(-job->pgid, &status, WUNTRACED);

        if (pid < 0) {
            if (errno == ECHILD)
                break;
            break;
        }

        for (int k = 0; k < job->npids; k++) {
            if (job->pids[k] == pid) {
                if (WIFSTOPPED(status)) {
                    job->state = JOB_STOPPED;
                    fprintf(stderr, "\n[%d]  Stopped\t\t%s\n",
                            job->id, job->cmdline);
                    goto done;
                }
                if (WIFEXITED(status) || WIFSIGNALED(status)) {
                    job->pids[k] = 0;
                }
                break;
            }
        }

        int all_done = 1;
        for (int m = 0; m < job->npids; m++) {
            if (job->pids[m] != 0) { all_done = 0; break; }
        }
        if (all_done) {
            job->state = JOB_DONE;
            job->active = 0;
            break;
        }
    }

done:
    if (g_shell.shell_is_interactive) {
        tcsetpgrp(g_shell.shell_terminal, g_shell.shell_pgid);
        tcgetattr(g_shell.shell_terminal, &g_shell.shell_tmodes);
    }
}

static job_t *find_most_recent(int state_filter)
{
    job_t *best = NULL;
    for (int i = 0; i < SMSH_MAX_JOBS; i++) {
        job_t *j = &g_shell.jobs[i];
        if (!j->active) continue;
        if (state_filter >= 0 && j->state != (job_state_t)state_filter) continue;
        if (!best || j->id > best->id)
            best = j;
    }
    return best;
}

void jobs_continue_fg(int job_id)
{
    job_t *j;
    if (job_id > 0) {
        j = jobs_find_by_id(job_id);
    } else {
        /* default: most recent stopped, or most recent running */
        j = find_most_recent(JOB_STOPPED);
        if (!j) j = find_most_recent(-1);
    }

    if (!j) {
        fprintf(stderr, "smsh: fg: no current job\n");
        return;
    }

    printf("%s\n", j->cmdline);
    j->state = JOB_RUNNING;

    kill(-j->pgid, SIGCONT);
    jobs_wait_for_fg(j);
}

void jobs_continue_bg(int job_id)
{
    job_t *j;
    if (job_id > 0) {
        j = jobs_find_by_id(job_id);
    } else {
        j = find_most_recent(JOB_STOPPED);
    }

    if (!j) {
        fprintf(stderr, "smsh: bg: no current job\n");
        return;
    }

    printf("[%d]  %s &\n", j->id, j->cmdline);
    j->state = JOB_RUNNING;
    kill(-j->pgid, SIGCONT);
}
