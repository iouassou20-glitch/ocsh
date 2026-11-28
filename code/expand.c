#define _POSIX_C_SOURCE 200809L
#include "shell.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Ajoute un texte au buffer dynamique utilisé par expand_vars. */
static int append_text(char **buf, size_t *len, size_t *cap,
                       const char *text, size_t n)
{
    if (*len + n + 1 > *cap) {
        size_t newcap = *cap ? *cap : 64;
        while (newcap < *len + n + 1) newcap *= 2;
        char *tmp = realloc(*buf, newcap);
        if (!tmp) return -1;
        *buf = tmp;
        *cap = newcap;
    }
    memcpy(*buf + *len, text, n);
    *len += n;
    (*buf)[*len] = '\0';
    return 0;
}

/* Remplace les variables sans développer le contenu entre apostrophes. */
char *expand_vars(const char *line)
{
    if (!line) return NULL;

    char *out = NULL;
    size_t len = 0, cap = 0;
    int single_quote = 0;
    char number[64];

    for (size_t i = 0; line[i];) {
        if (line[i] == '\'' && !single_quote) {
            single_quote = 1;
            if (append_text(&out, &len, &cap, line + i++, 1) < 0) goto error;
            continue;
        }
        if (line[i] == '\'' && single_quote) {
            single_quote = 0;
            if (append_text(&out, &len, &cap, line + i++, 1) < 0) goto error;
            continue;
        }

        if (line[i] != '$' || single_quote) {
            if (append_text(&out, &len, &cap, line + i++, 1) < 0) goto error;
            continue;
        }

        size_t start = i++;
        const char *value = NULL;
        char *name = NULL;

        if (line[i] == '?') {
            snprintf(number, sizeof(number), "%d", last_status);
            value = number;
            i++;
        } else if (line[i] == '!') {
            snprintf(number, sizeof(number), "%ld", (long)last_bg_pid);
            value = number;
            i++;
        } else if (line[i] == '$') {
            snprintf(number, sizeof(number), "%ld", (long)getpid());
            value = number;
            i++;
        } else {
            size_t a, b;
            if (line[i] == '{') {
                a = ++i;
                while (line[i] && line[i] != '}') i++;
                if (line[i] != '}') {
                    if (append_text(&out, &len, &cap, line + start, i - start) < 0)
                        goto error;
                    continue;
                }
                b = i;
                i++;
            } else if (isalpha((unsigned char)line[i]) || line[i] == '_') {
                a = i;
                while (isalnum((unsigned char)line[i]) || line[i] == '_') i++;
                b = i;
            } else {
                if (append_text(&out, &len, &cap, "$", 1) < 0) goto error;
                continue;
            }

            name = strndup(line + a, b - a);
            if (!name) goto error;
            value = var_get(name);
        }

        if (value && append_text(&out, &len, &cap, value, strlen(value)) < 0) {
            free(name);
            goto error;
        }
        free(name); /* Variable inconnue : remplacement par une chaîne vide. */
    }

    if (!out) out = strdup("");
    return out;

error:
    free(out);
    return NULL;
}
