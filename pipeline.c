/*
 * Abderrahmane - execution des pipelines, arrière-plan et attente.
 * Utilise pipe/dup2 pour relier les commandes et fork/exec via child_exec().
 * Les commandes d'un pipeline sont lancées en parallèle.
 */
#include "shell.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

pid_t last_bg_pid = -1;

static void close_pipes(int pipes[][2], int count)
{
    for (int i = 0; i < count; ++i) {
        if (pipes[i][0] >= 0) close(pipes[i][0]);
        if (pipes[i][1] >= 0) close(pipes[i][1]);
    }
}

static int run_single(Pipeline *p)
{
    Command *cmd = &p->cmds[0];

    if (cmd->argc <= 0 || cmd->argv[0] == NULL)
        return 0;

    /* Un builtin seul doit modifier l'état du shell parent (ex: cd/go). */
    if (is_builtin(cmd->argv[0]) && !p->background)
        return run_builtin_redir(cmd);

    sigset_t block, oldmask;
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    sigprocmask(SIG_BLOCK, &block, &oldmask);

    pid_t pid = fork();
    if (pid < 0) {
        sigprocmask(SIG_SETMASK, &oldmask, NULL);
        perror("ocsh: fork");
        return 1;
    }

    if (pid == 0) {
        sigprocmask(SIG_SETMASK, &oldmask, NULL);
        if (p->background && cmd->infile == NULL) {
            int nullfd = open("/dev/null", O_RDONLY);
            if (nullfd >= 0) {
                dup2(nullfd, STDIN_FILENO);
                close(nullfd);
            }
        }
        signal(SIGINT, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);
        if (is_builtin(cmd->argv[0])) {
            run_builtin_redir(cmd);
            _exit(0);
        }
        child_exec(cmd);
        _exit(127);
    }

    if (p->background) {
        last_bg_pid = pid;
        printf("[job] %ld\n", (long)pid);
        fflush(stdout);
        sigprocmask(SIG_SETMASK, &oldmask, NULL);
        return 0;
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    sigprocmask(SIG_SETMASK, &oldmask, NULL);
    if (waited < 0) {
        perror("ocsh: waitpid");
        return 1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}

int execute_pipeline(Pipeline *p)
{
    if (p == NULL || p->ncmds <= 0 || p->ncmds > MAX_CMDS)
        return 1;

    if (p->ncmds == 1)
        return run_single(p);

    const int n = p->ncmds;
    const int npipes = n - 1;
    int pipes[MAX_CMDS - 1][2];
    pid_t pids[MAX_CMDS];

    for (int i = 0; i < npipes; ++i)
        pipes[i][0] = pipes[i][1] = -1;

    for (int i = 0; i < npipes; ++i) {
        if (pipe(pipes[i]) < 0) {
            perror("ocsh: pipe");
            close_pipes(pipes, npipes);
            return 1;
        }
    }

    /* Bloquer SIGCHLD pendant la création et l'enregistrement des enfants. */
    sigset_t block, oldmask;
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    sigprocmask(SIG_BLOCK, &block, &oldmask);

    int started = 0;
    for (int i = 0; i < n; ++i) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("ocsh: fork");
            break;
        }

        if (pid == 0) {
            sigprocmask(SIG_SETMASK, &oldmask, NULL);
            signal(SIGINT, SIG_DFL);
            signal(SIGCHLD, SIG_DFL);

            if (i > 0 && dup2(pipes[i - 1][0], STDIN_FILENO) < 0) {
                perror("ocsh: dup2 stdin");
                _exit(1);
            }
            if (i < n - 1 && dup2(pipes[i][1], STDOUT_FILENO) < 0) {
                perror("ocsh: dup2 stdout");
                _exit(1);
            }

            /* Un processus en arrière-plan ne lit pas le terminal. */
            if (p->background && i == 0 && p->cmds[i].infile == NULL) {
                int nullfd = open("/dev/null", O_RDONLY);
                if (nullfd >= 0) {
                    dup2(nullfd, STDIN_FILENO);
                    close(nullfd);
                }
            }

            close_pipes(pipes, npipes);
            if (is_builtin(p->cmds[i].argv[0])) {
                run_builtin_redir(&p->cmds[i]);
                _exit(0);
            }
            child_exec(&p->cmds[i]);
            _exit(127);
        }

        pids[started++] = pid;
    }

    close_pipes(pipes, npipes);

    if (started != n) {
        for (int i = 0; i < started; ++i) kill(pids[i], SIGTERM);
        for (int i = 0; i < started; ++i) waitpid(pids[i], NULL, 0);
        sigprocmask(SIG_SETMASK, &oldmask, NULL);
        return 1;
    }

    if (p->background) {
        last_bg_pid = pids[n - 1];
        printf("[job] %ld\n", (long)last_bg_pid);
        fflush(stdout);
        sigprocmask(SIG_SETMASK, &oldmask, NULL);
        return 0;
    }

    int last_status_value = 0;
    for (int i = 0; i < n; ++i) {
        int status;
        pid_t r;
        do {
            r = waitpid(pids[i], &status, 0);
        } while (r < 0 && errno == EINTR);

        if (r < 0) {
            if (errno != ECHILD) perror("ocsh: waitpid");
            if (i == n - 1) last_status_value = 1;
        } else if (i == n - 1) {
            if (WIFEXITED(status)) last_status_value = WEXITSTATUS(status);
            else if (WIFSIGNALED(status)) last_status_value = 128 + WTERMSIG(status);
            else last_status_value = 1;
        }
    }

    sigprocmask(SIG_SETMASK, &oldmask, NULL);
    last_status = last_status_value;
    return last_status_value;
}
