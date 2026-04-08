# smsh — a unix shell

A POSIX-style shell written in C from scratch. Supports pipelines, I/O redirection, background execution, job control, quoting, and built-in commands.

## build

```bash
make
make clean
```

Requirements: GCC with C11 support, Linux/POSIX environment.

## features

**pipelines** — chain commands with `|`, unlimited stages
**I/O redirection** — `<` input, `>` output, `>>` append
**background execution** — `&` runs commands in background
**job control** — `jobs`, `fg`, `bg` with `%N` syntax
**quoting** — single quotes (literal), double quotes (backslash escaping)
**built-in commands** — `cd`, `exit`, `history`, `jobs`, `fg`, `bg`
**signal handling** — Ctrl-C/Ctrl-Z only affect foreground children, not the shell
**colored prompt** — `user@host:cwd$` with path shortening

## architecture

```
src/
├── main.c
├── lexer.c
├── parser.c
├── executor.c
├── builtins.c
├── jobs.c
└── signals.c
include/
└── smsh.h
```

**lexer, parser and executor**: The input hits the lexer first and it tokenizes the raw line handling quotes, escaping, and operators. The parser consumes those tokens into a `pipeline_t` which holds an array of `simple_cmd_t` stages, each with its own argv and redirection targets. The executor then creates a `pipe(2)` pair between each stage, forks a child per stage into the same process group via `setpgid(2)`, wires stdin/stdout with `dup2(2)`, and either waits on the foreground group or registers a background job.

**signal handling**: The shell ignores `SIGINT`, `SIGTSTP`, `SIGTTOU`, `SIGTTIN` — children reset to defaults before exec so they respond normally. No `SIGCHLD` handler and background jobs are reaped with non-blocking `waitpid` before each prompt to avoid the handler/wait race.

**job control**: Foreground jobs are waited on with `waitpid(-pgid, WUNTRACED)`. If a child stops, it moves into the job table. `fg` sends `SIGCONT` and hands terminal control back to the job via `tcsetpgrp`. `bg` sends `SIGCONT` and leaves it running without terminal ownership.

## use cases

```bash
$ ls -la | grep ".c" | wc -l
7

$ echo hello > out.txt
$ cat < out.txt | tr a-z A-Z
HELLO

$ sleep 100 &
[1] 12345

$ jobs
[1]  Running		sleep 100 &

$ fg %1
sleep 100 &
^Z
[1]  Stopped		sleep 100 &

$ bg %1
[1]  sleep 100 & &

$ cd ~/projects
$ history
  1  ls -la | grep ".c" | wc -l
  2  echo hello > out.txt
  3  sleep 100 &
```

## license

MIT