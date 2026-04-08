#ifndef SMSH_H
#define SMSH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <termios.h>
#include <ctype.h>
#include <pwd.h>
#include <limits.h>

/* constants */
#define SMSH_MAX_LINE    4096
#define SMSH_MAX_TOKENS  512
#define SMSH_MAX_ARGS    128
#define SMSH_MAX_PIPES   32
#define SMSH_HISTORY_MAX 1000
#define SMSH_MAX_JOBS    64

/* token types */
typedef enum {
    TOK_WORD,         /* regular argument */
    TOK_PIPE,         /* (|) */
    TOK_REDIR_IN,     /* (<) */
    TOK_REDIR_OUT,    /* (>) */
    TOK_REDIR_APPEND, /* (>>) */
    TOK_BACKGROUND,   /* (&) */
    TOK_SEMICOLON,    /* (;) */
    TOK_EOF           /* end of input */
} token_type_t;

typedef struct {
    token_type_t type;
    char        *value;     /* heap allocated, owqned by token list */
} token_t;

/* command representation */
typedef struct {
    char *argv[SMSH_MAX_ARGS];
    int   argc;
    char *infile;               
    char *outfile;
    int   append;     /* 1 if >>, 0 if > */
} simple_cmd_t;

typedef struct {
    simple_cmd_t cmds[SMSH_MAX_PIPES]; /* pipeline stages */
    int          ncmds;
    int          background;           /* trailing & */
} pipeline_t;

/* job control */
typedef enum {
    JOB_RUNNING,
    JOB_STOPPED,
    JOB_DONE
} job_state_t;

typedef struct {
    int         id;                     /* job number */
    pid_t       pgid;                   /* process group id */
    pid_t       pids[SMSH_MAX_PIPES];   /* pids in pipeline */
    int         npids;
    job_state_t state;
    char        cmdline[SMSH_MAX_LINE]; /* original command text */
    int         active;                 /* slot in use */
} job_t;

/* global state */
typedef struct {
    pid_t    shell_pgid;
    int      shell_terminal;
    int      shell_is_interactive;
    struct termios shell_tmodes;

    /* history */
    char    *history[SMSH_HISTORY_MAX];
    int      hist_count;

    /* jobs */
    job_t    jobs[SMSH_MAX_JOBS];
    int      next_job_id;
} shell_state_t;

extern shell_state_t g_shell;

/* lexer */
int  lexer_tokenize(const char *line, token_t *tokens, int max_tokens);
void lexer_free_tokens(token_t *tokens, int ntokens);

/* parser */
int  parser_parse(token_t *tokens, int ntokens, pipeline_t *pipeline);

/* executor */
int  executor_run_pipeline(pipeline_t *pl);

/* built-ins */
int  builtin_check(const char *cmd);
int  builtin_exec(simple_cmd_t *cmd);

/* job control */
void jobs_init(void);
int  jobs_add(pid_t pgid, pid_t *pids, int npids, const char *cmdline, job_state_t state);
void jobs_remove(int job_id);
job_t *jobs_find_by_id(int job_id);
job_t *jobs_find_by_pgid(pid_t pgid);
void jobs_update_status(void);
void jobs_print_all(void);
int  jobs_any_stopped(void);
void jobs_wait_for_fg(job_t *job);
void jobs_continue_fg(int job_id);
void jobs_continue_bg(int job_id);

/* signals */
void signals_init(void);
void signals_default_child(void);

/* history */
void history_add(const char *line);
void history_print(void);
void history_free(void);

/* utilities */
char *smsh_strdup(const char *s);

#endif
