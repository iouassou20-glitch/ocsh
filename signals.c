/*
 * Abderrahmane - gestion des signaux du shell.
 * sigaction protège le shell contre Ctrl+C et SIGCHLD récolte les enfants
 * terminés sans bloquer le prompt, afin d'éviter les processus zombies.
 */
#include "shell.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static void handle_sigint(int signo)
{
    (void)signo;
    /* write() est async-signal-safe, contrairement à printf(). */
    static const char newline[] = "\n";
    (void)write(STDOUT_FILENO, newline, sizeof(newline) - 1);
}

static void handle_sigchld(int signo)
{
    (void)signo;
    int saved_errno = errno;
    int status;

    while (waitpid(-1, &status, WNOHANG) > 0) {
        /* Les statuts des jobs en arrière-plan sont simplement récoltés. */
    }

    errno = saved_errno;
}

void setup_signals(void)
{
    struct sigaction sa_int;
    sa_int.sa_handler = handle_sigint;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = SA_RESTART;
    if (sigaction(SIGINT, &sa_int, NULL) < 0)
        perror("ocsh: sigaction SIGINT");

    struct sigaction sa_chld;
    sa_chld.sa_handler = handle_sigchld;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa_chld, NULL) < 0)
        perror("ocsh: sigaction SIGCHLD");
}
