#include "smsh.h"

/* tokenizes input - handles quotes, backslash escaping, and operators */

static int add_token(token_t *tokens, int *count, int max,
                     token_type_t type, const char *value, int len)
{
    if (*count >= max - 1) {   /* reserve last slot for TOK_EOF */
        fprintf(stderr, "smsh: too many tokens\n");
        return -1;
    }
    tokens[*count].type  = type;
    tokens[*count].value = malloc(len + 1);
    if (!tokens[*count].value) {
        perror("smsh: malloc");
        return -1;
    }
    memcpy(tokens[*count].value, value, len);
    tokens[*count].value[len] = '\0';
    (*count)++;
    return 0;
}

int lexer_tokenize(const char *line, token_t *tokens, int max_tokens)
{
    int count = 0;
    const char *p = line;
    char buf[SMSH_MAX_LINE];
    int  blen;

    while (*p) {
        while (*p && isspace((unsigned char)*p))
            p++;
        if (!*p)
            break;

        if (*p == '|') {
            if (add_token(tokens, &count, max_tokens, TOK_PIPE, "|", 1) < 0)
                goto fail;
            p++;
            continue;
        }
        if (*p == '<') {
            if (add_token(tokens, &count, max_tokens, TOK_REDIR_IN, "<", 1) < 0)
                goto fail;
            p++;
            continue;
        }
        if (*p == '>') {
            if (*(p + 1) == '>') {
                if (add_token(tokens, &count, max_tokens, TOK_REDIR_APPEND, ">>", 2) < 0)
                    goto fail;
                p += 2;
            } else {
                if (add_token(tokens, &count, max_tokens, TOK_REDIR_OUT, ">", 1) < 0)
                    goto fail;
                p++;
            }
            continue;
        }
        if (*p == '&') {
            if (add_token(tokens, &count, max_tokens, TOK_BACKGROUND, "&", 1) < 0)
                goto fail;
            p++;
            continue;
        }
        if (*p == ';') {
            if (add_token(tokens, &count, max_tokens, TOK_SEMICOLON, ";", 1) < 0)
                goto fail;
            p++;
            continue;
        }

        blen = 0;
        while (*p && !isspace((unsigned char)*p) &&
               *p != '|' && *p != '<' && *p != '>' &&
               *p != '&' && *p != ';') {

            if (*p == '\'') {
                /* single-quoted: literal until closing quote */
                p++;
                while (*p && *p != '\'') {
                    if (blen < SMSH_MAX_LINE - 1)
                        buf[blen++] = *p;
                    p++;
                }
                if (*p == '\'') p++;
                else {
                    fprintf(stderr, "smsh: unmatched single quote\n");
                    goto fail;
                }
            } else if (*p == '"') {
                /* double-quoted: allows backslash escaping */
                p++;
                while (*p && *p != '"') {
                    if (*p == '\\' && *(p + 1)) {
                        p++;
                        if (blen < SMSH_MAX_LINE - 1)
                            buf[blen++] = *p;
                    } else {
                        if (blen < SMSH_MAX_LINE - 1)
                            buf[blen++] = *p;
                    }
                    p++;
                }
                if (*p == '"') p++;
                else {
                    fprintf(stderr, "smsh: unmatched double quote\n");
                    goto fail;
                }
            } else {
                if (*p == '\\' && *(p + 1)) {
                    p++;
                    if (blen < SMSH_MAX_LINE - 1)
                        buf[blen++] = *p;
                } else {
                    if (blen < SMSH_MAX_LINE - 1)
                        buf[blen++] = *p;
                }
                p++;
            }
        }

        if (blen > 0) {
            if (add_token(tokens, &count, max_tokens, TOK_WORD, buf, blen) < 0)
                goto fail;
        }
    }

    /* sentinel */
    tokens[count].type  = TOK_EOF;
    tokens[count].value = NULL;
    return count;

fail:
    lexer_free_tokens(tokens, count);
    return -1;
}

void lexer_free_tokens(token_t *tokens, int ntokens)
{
    for (int i = 0; i < ntokens; i++) {
        free(tokens[i].value);
        tokens[i].value = NULL;
    }
}
