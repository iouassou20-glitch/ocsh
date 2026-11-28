/*
 * Abderrahmane - substitution $(commande) et `commande`.
 * La commande interne est exécutée dans un enfant; sa sortie standard est
 * capturée par un pipe puis insérée dans une nouvelle chaîne allouée.
 */
#include "shell.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char *capture_command(const char *cmd, size_t len)
{
    char *inner = malloc(len + 1);
    if (!inner) return NULL;
    memcpy(inner, cmd, len);
    inner[len] = '\0';

    int fd[2];
    if (pipe(fd) < 0) {
        perror("ocsh: pipe substitution");
        free(inner);
        return NULL;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("ocsh: fork substitution");
        close(fd[0]);
        close(fd[1]);
        free(inner);
        return NULL;
    }

    if (pid == 0) {
        close(fd[0]);
        if (dup2(fd[1], STDOUT_FILENO) < 0) _exit(1);
        close(fd[1]);
        int result = execute_line(inner);
        free(inner);
        _exit(result & 0xff);
    }

    close(fd[1]);
    size_t cap = 256, used = 0;
    char *output = malloc(cap);
    if (!output) {
        close(fd[0]);
        free(inner);
        waitpid(pid, NULL, 0);
        return NULL;
    }

    char buffer[256];
    ssize_t count;
    while ((count = read(fd[0], buffer, sizeof(buffer))) > 0) {
        if (used + (size_t)count + 1 > cap) {
            size_t newcap = cap;
            while (newcap < used + (size_t)count + 1) newcap *= 2;
            char *tmp = realloc(output, newcap);
            if (!tmp) {
                free(output);
                output = NULL;
                break;
            }
            output = tmp;
            cap = newcap;
        }
        memcpy(output + used, buffer, (size_t)count);
        used += (size_t)count;
    }
    close(fd[0]);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}

    free(inner);
    if (!output) return NULL;

    while (used > 0 && (output[used - 1] == '\n' || output[used - 1] == '\r'))
        --used;
    output[used] = '\0';
    return output;
}

char *command_subst(const char *line)
{
    if (!line) return NULL;

    size_t cap = strlen(line) + 1;
    size_t used = 0;
    char *result = malloc(cap);
    if (!result) return NULL;

    for (size_t i = 0; line[i] != '\0';) {
        size_t start = 0, end = 0;
        int found = 0;

        if (line[i] == '$' && line[i + 1] == '(') {
            start = i + 2;
            size_t j = start;
            int depth = 1;
            char quote = '\0';
            for (; line[j] != '\0'; ++j) {
                if (quote) {
                    if (line[j] == quote && (j == 0 || line[j - 1] != '\\'))
                        quote = '\0';
                    continue;
                }
                if (line[j] == '\'' || line[j] == '"') {
                    quote = line[j];
                } else if (line[j] == '(') {
                    ++depth;
                } else if (line[j] == ')' && --depth == 0) {
                    end = j;
                    found = 1;
                    break;
                }
            }
            if (found) i = end + 1;
        } else if (line[i] == '`') {
            start = i + 1;
            size_t j = start;
            while (line[j] != '\0' && line[j] != '`') ++j;
            if (line[j] == '`') {
                end = j;
                found = 1;
                i = end + 1;
            }
        }

        if (found) {
            char *value = capture_command(line + start, end - start);
            if (!value) {
                free(result);
                return NULL;
            }
            size_t vlen = strlen(value);
            while (used + vlen + 1 > cap) {
                cap *= 2;
                char *tmp = realloc(result, cap);
                if (!tmp) {
                    free(value);
                    free(result);
                    return NULL;
                }
                result = tmp;
            }
            memcpy(result + used, value, vlen);
            used += vlen;
            free(value);
        } else {
            if (used + 2 > cap) {
                cap *= 2;
                char *tmp = realloc(result, cap);
                if (!tmp) {
                    free(result);
                    return NULL;
                }
                result = tmp;
            }
            result[used++] = line[i++];
        }
    }

    result[used] = '\0';
    return result;
}
