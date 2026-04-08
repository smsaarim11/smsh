#include "smsh.h"

/*
 * parser_parse: consume tokens and populate a pipeline_t.
 *
 * Grammar:
 *   pipeline  := command ( '|' command )*  ['&']
 *   command   := (WORD | redir)+ 
 *   redir     := '<' WORD | '>' WORD | '>>' WORD
 *
 * Returns 0 on success, -1 on syntax error.
 */

static void cmd_init(simple_cmd_t *cmd)
{
    memset(cmd, 0, sizeof(*cmd));
    cmd->argc    = 0;
    cmd->infile  = NULL;
    cmd->outfile = NULL;
    cmd->append  = 0;
}

int parser_parse(token_t *tokens, int ntokens, pipeline_t *pl)
{
    memset(pl, 0, sizeof(*pl));
    pl->ncmds      = 0;
    pl->background  = 0;

    if (ntokens == 0)
        return 0;

    int pos = 0;
    int cmd_idx = 0;

    cmd_init(&pl->cmds[cmd_idx]);

    while (pos < ntokens) {
        token_t *t = &tokens[pos];

        switch (t->type) {
        case TOK_WORD:
            if (pl->cmds[cmd_idx].argc >= SMSH_MAX_ARGS - 1) {
                fprintf(stderr, "smsh: too many arguments\n");
                return -1;
            }
            pl->cmds[cmd_idx].argv[pl->cmds[cmd_idx].argc++] = t->value;
            pos++;
            break;

        case TOK_REDIR_IN:
            pos++;
            if (pos >= ntokens || tokens[pos].type != TOK_WORD) {
                fprintf(stderr, "smsh: syntax error near '<'\n");
                return -1;
            }
            pl->cmds[cmd_idx].infile = tokens[pos].value;
            pos++;
            break;

        case TOK_REDIR_OUT:
            pos++;
            if (pos >= ntokens || tokens[pos].type != TOK_WORD) {
                fprintf(stderr, "smsh: syntax error near '>'\n");
                return -1;
            }
            pl->cmds[cmd_idx].outfile = tokens[pos].value;
            pl->cmds[cmd_idx].append  = 0;
            pos++;
            break;

        case TOK_REDIR_APPEND:
            pos++;
            if (pos >= ntokens || tokens[pos].type != TOK_WORD) {
                fprintf(stderr, "smsh: syntax error near '>>'\n");
                return -1;
            }
            pl->cmds[cmd_idx].outfile = tokens[pos].value;
            pl->cmds[cmd_idx].append  = 1;
            pos++;
            break;

        case TOK_PIPE:
            if (pl->cmds[cmd_idx].argc == 0) {
                fprintf(stderr, "smsh: syntax error near '|'\n");
                return -1;
            }
            pl->cmds[cmd_idx].argv[pl->cmds[cmd_idx].argc] = NULL;
            cmd_idx++;
            if (cmd_idx >= SMSH_MAX_PIPES) {
                fprintf(stderr, "smsh: too many pipes\n");
                return -1;
            }
            cmd_init(&pl->cmds[cmd_idx]);
            pos++;
            break;

        case TOK_BACKGROUND:
            pl->background = 1;
            pos++;
            break;

        case TOK_SEMICOLON:
            pos = ntokens;
            break;

        case TOK_EOF:
            pos = ntokens;
            break;
        }
    }

    if (cmd_idx >= 0 && pl->cmds[cmd_idx].argc > 0) {
        pl->cmds[cmd_idx].argv[pl->cmds[cmd_idx].argc] = NULL;
        pl->ncmds = cmd_idx + 1;
    } else if (cmd_idx > 0) {
        /* pipe with no command after it */
        fprintf(stderr, "smsh: syntax error: empty command after pipe\n");
        return -1;
    }

    return 0;
}
