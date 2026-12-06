/* measure.c: run a command and report how long it took and how much
 * memory it used. `monorax -v` and `monorax --stats` run the compiler,
 * gcc and the program through it (bin/monorax builds it into
 * build/measure).
 *
 *   measure <report> <command> [argument ...]
 *
 * It runs the command as it is (same input, output and environment),
 * then writes one line to the file <report>:
 *
 *   <wall µs> <user µs> <system µs> <peak memory KB> <exit code> <signal>
 *
 * wall is the real time from start to end; user and system are the CPU
 * time; peak memory is the largest resident set size of the command or
 * any program it ran and waited for (gcc runs cc1, as and ld); signal is
 * the signal that stopped it, or 0. It then exits with the command's exit
 * code, or 128 + the signal, like a shell. */

#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long long micros(struct timeval t) {
    return (long long)t.tv_sec * 1000000 + t.tv_usec;
}

static long long now_micros(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: measure <report> <command> [argument ...]\n");
        return 2;
    }

    /* Like system(): Ctrl+C stops the command, and measure stays to
     * report it. */
    struct sigaction ignore, old_int, old_quit;
    memset(&ignore, 0, sizeof ignore);
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigaction(SIGINT, &ignore, &old_int);
    sigaction(SIGQUIT, &ignore, &old_quit);

    long long start = now_micros();
    pid_t child = fork();
    if (child < 0) {
        perror("measure: fork");
        return 127;
    }
    if (child == 0) {
        sigaction(SIGINT, &old_int, NULL);
        sigaction(SIGQUIT, &old_quit, NULL);
        execvp(argv[2], argv + 2);
        fprintf(stderr, "measure: can't run %s: %s\n", argv[2], strerror(errno));
        _exit(127);
    }

    int status;
    struct rusage usage;
    while (wait4(child, &status, 0, &usage) < 0) {
        if (errno != EINTR) {
            perror("measure: wait");
            return 127;
        }
    }
    long long wall = now_micros() - start;

    int code = 0, sig = 0;
    if (WIFEXITED(status)) {
        code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        sig = WTERMSIG(status);
        code = 128 + sig;
    }

    FILE *report = fopen(argv[1], "w");
    if (report == NULL) {
        fprintf(stderr, "measure: can't write %s: %s\n", argv[1], strerror(errno));
    } else {
        fprintf(report, "%lld %lld %lld %ld %d %d\n", wall,
                micros(usage.ru_utime), micros(usage.ru_stime),
                usage.ru_maxrss, code, sig);
        fclose(report);
    }
    return code;
}
