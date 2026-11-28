#define _POSIX_C_SOURCE 200809L
#include "shell.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SCRIPT_LINES 10000
#define MAX_LOOP_ITERATIONS 1000

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    return s;
}

static int starts_word(const char *s, const char *word)
{
    size_t n = strlen(word);
    return strncmp(s, word, n) == 0 && (s[n] == '\0' || isspace((unsigned char)s[n]));
}

static int run_command(const char *line)
{
    int status = execute_line(line);
    last_status = status;
    return status;
}

/* Trouve le then/else/fi correspondant à un if, en tenant compte des if imbriqués. */
static int find_if_parts(char **lines, int start, int end,
                         int *then_pos, int *else_pos, int *fi_pos)
{
    int depth = 1;
    *then_pos = *else_pos = *fi_pos = -1;

    for (int i = start + 1; i < end; ++i) {
        if (starts_word(lines[i], "if")) depth++;
        else if (strcmp(lines[i], "fi") == 0) {
            if (--depth == 0) { *fi_pos = i; return *then_pos >= 0; }
        } else if (depth == 1 && strcmp(lines[i], "then") == 0 && *then_pos < 0)
            *then_pos = i;
        else if (depth == 1 && strcmp(lines[i], "else") == 0)
            *else_pos = i;
    }
    return 0;
}

/* Trouve le do/done correspondant à une boucle for ou while imbriquée. */
static int find_loop_parts(char **lines, int start, int end, int *do_pos, int *done_pos)
{
    int depth = 1;
    *do_pos = *done_pos = -1;

    for (int i = start + 1; i < end; ++i) {
        if (starts_word(lines[i], "for") || starts_word(lines[i], "while"))
            depth++;
        else if (strcmp(lines[i], "done") == 0) {
            if (--depth == 0) { *done_pos = i; return *do_pos >= 0; }
        } else if (depth == 1 && strcmp(lines[i], "do") == 0 && *do_pos < 0)
            *do_pos = i;
    }
    return 0;
}

static int exec_block(char **lines, int begin, int end)
{
    int status = 0;

    for (int i = begin; i < end; ++i) {
        char *line = lines[i];
        if (!*line || line[0] == '#') continue;

        if (starts_word(line, "if")) {
            int then_pos, else_pos, fi_pos;
            if (!find_if_parts(lines, i, end, &then_pos, &else_pos, &fi_pos)) {
                fprintf(stderr, "script: then/fi manquant (ligne %d)\n", i + 1);
                return 2;
            }
            char *condition = strdup(trim(line + 2));
            if (!condition) return 1;
            int cond_status = run_command(condition);
            free(condition);

            if (cond_status == 0) {
                int stop = (else_pos >= 0) ? else_pos : fi_pos;
                status = exec_block(lines, then_pos + 1, stop);
            } else if (else_pos >= 0) {
                status = exec_block(lines, else_pos + 1, fi_pos);
            }
            i = fi_pos;
            continue;
        }

        if (starts_word(line, "for")) {
            int do_pos, done_pos;
            if (!find_loop_parts(lines, i, end, &do_pos, &done_pos)) {
                fprintf(stderr, "script: do/done manquant (ligne %d)\n", i + 1);
                return 2;
            }

            char *header = strdup(line + 3);
            if (!header) return 1;
            char *save = NULL;
            char *var = strtok_r(header, " \t", &save);
            char *in = strtok_r(NULL, " \t", &save);
            if (!var || !in || strcmp(in, "in") != 0) {
                fprintf(stderr, "script: syntaxe for invalide (ligne %d)\n", i + 1);
                free(header);
                return 2;
            }

            char *value;
            int count = 0;
            while ((value = strtok_r(NULL, " \t", &save)) != NULL &&
                   count < MAX_LOOP_ITERATIONS) {
                var_set(var, value);
                status = exec_block(lines, do_pos + 1, done_pos);
                count++;
            }
            if (count == MAX_LOOP_ITERATIONS)
                fprintf(stderr, "script: limite d'iterations atteinte\n");
            free(header);
            i = done_pos;
            continue;
        }

        if (starts_word(line, "while")) {
            int do_pos, done_pos;
            if (!find_loop_parts(lines, i, end, &do_pos, &done_pos)) {
                fprintf(stderr, "script: do/done manquant (ligne %d)\n", i + 1);
                return 2;
            }
            int count = 0;
            while (count < MAX_LOOP_ITERATIONS) {
                int cond = run_command(trim(line + 5));
                if (cond != 0) break;
                status = exec_block(lines, do_pos + 1, done_pos);
                count++;
            }
            if (count == MAX_LOOP_ITERATIONS)
                fprintf(stderr, "script: limite d'iterations atteinte\n");
            i = done_pos;
            continue;
        }

        if (strcmp(line, "then") == 0 || strcmp(line, "else") == 0 ||
            strcmp(line, "fi") == 0 || strcmp(line, "do") == 0 ||
            strcmp(line, "done") == 0)
            continue;

        status = run_command(line);
    }
    return status;
}

/* Charge le script en mémoire, puis exécute ses lignes avec le moteur execute_line. */
int run_script(const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return 1;
    }

    char **lines = calloc(MAX_SCRIPT_LINES, sizeof(*lines));
    if (!lines) { fclose(file); return 1; }

    char *buffer = NULL;
    size_t capacity = 0;
    ssize_t length;
    int count = 0;

    while ((length = getline(&buffer, &capacity, file)) != -1) {
        if (count >= MAX_SCRIPT_LINES) {
            fprintf(stderr, "script: fichier trop long\n");
            break;
        }
        char *clean = trim(buffer);
        lines[count] = strdup(clean);
        if (!lines[count]) break;
        count++;
    }

    free(buffer);
    fclose(file);

    int status = exec_block(lines, 0, count);
    for (int i = 0; i < count; ++i) free(lines[i]);
    free(lines);
    last_status = status;
    return status;
}
