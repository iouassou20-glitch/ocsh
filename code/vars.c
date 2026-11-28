#define _POSIX_C_SOURCE 200809L
#include "shell.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Table des variables locales au shell. */
typedef struct Var {
    char *key;
    char *value;
    struct Var *next;
} Var;

static Var *vars = NULL;

/* Ajoute une variable ou remplace sa valeur. */
void var_set(const char *k, const char *v)
{
    if (!k || !*k || !v) return;

    for (Var *p = vars; p; p = p->next) {
        if (strcmp(p->key, k) == 0) {
            char *copy = strdup(v);
            if (!copy) return;
            free(p->value);
            p->value = copy;
            return;
        }
    }

    Var *node = malloc(sizeof(*node));
    if (!node) return;
    node->key = strdup(k);
    node->value = strdup(v);
    if (!node->key || !node->value) {
        free(node->key);
        free(node->value);
        free(node);
        return;
    }
    node->next = vars;
    vars = node;
}

/* Cherche d'abord dans les variables locales, puis dans l'environnement. */
const char *var_get(const char *k)
{
    if (!k) return NULL;
    for (Var *p = vars; p; p = p->next)
        if (strcmp(p->key, k) == 0) return p->value;
    return getenv(k);
}

static int valid_name(const char *s, size_t n)
{
    if (n == 0 || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return 0;
    for (size_t i = 1; i < n; ++i)
        if (!(isalnum((unsigned char)s[i]) || s[i] == '_')) return 0;
    return 1;
}

/* Traite une affectation simple de la forme NOM=valeur en début de ligne. */
int try_assignment(const char *line)
{
    if (!line) return 0;
    while (isspace((unsigned char)*line)) line++;

    const char *eq = strchr(line, '=');
    if (!eq || eq == line) return 0;

    /* Une affectation ne contient aucun espace avant le signe '='. */
    for (const char *p = line; p < eq; ++p)
        if (isspace((unsigned char)*p)) return 0;

    if (!valid_name(line, (size_t)(eq - line))) return 0;

    char *key = strndup(line, (size_t)(eq - line));
    if (!key) return 0;
    var_set(key, eq + 1);
    free(key);
    return 1;
}

/* export VAR=valeur ou export VAR rend la variable disponible aux enfants. */
int builtin_export(char **argv)
{
    if (!argv || !argv[1]) {
        extern char **environ;
        for (char **p = environ; p && *p; ++p) puts(*p);
        return 0;
    }

    int status = 0;
    for (int i = 1; argv[i]; ++i) {
        char *eq = strchr(argv[i], '=');
        if (eq) {
            size_t n = (size_t)(eq - argv[i]);
            if (!valid_name(argv[i], n)) {
                fprintf(stderr, "export: nom de variable invalide: %s\n", argv[i]);
                status = 1;
                continue;
            }
            char *key = strndup(argv[i], n);
            if (!key) return 1;
            var_set(key, eq + 1);
            if (setenv(key, eq + 1, 1) != 0) {
                perror("export");
                status = 1;
            }
            free(key);
        } else {
            const char *value = var_get(argv[i]);
            if (!valid_name(argv[i], strlen(argv[i])) || !value) {
                fprintf(stderr, "export: variable inconnue ou invalide: %s\n", argv[i]);
                status = 1;
            } else if (setenv(argv[i], value, 1) != 0) {
                perror("export");
                status = 1;
            }
        }
    }
    return status;
}
