/* errors.c: runtime errors and crashes.
 *
 * runtime_error() stops the program with [RUNTIME ERROR - ... on ln N];
 * fatal() and checked() handle running out of memory; and a handler turns
 * a stack overflow (too deep recursion) into a readable message. */

#include "runtime.h"

/* ---------- runtime errors ---------- */

/* Print what was printed so far, then the error on stderr, in the same
 * style as the compiler's errors, and end the program with exit code 1. */
void runtime_error(int line, const char *format, ...) {
    fflush(stdout);
    fprintf(stderr, "[RUNTIME ERROR - ");
    va_list ap;
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
    fprintf(stderr, " on ln %d]\n", line);
    exit(1);
}

/* The same, for errors that don't know their line. */
void fatal(const char *message) {
    fflush(stdout);
    fprintf(stderr, "[RUNTIME ERROR - %s]\n", message);
    exit(1);
}

void *checked(void *p) {
    if (p == NULL) {
        fatal("out of memory");
    }
    return p;
}

/* ---------- crashes ----------
 *
 * Every index is checked, so the one way a Monorax program can crash is
 * running out of stack (a cell that calls itself too deeply). Without
 * this, the program would just die with "Segmentation fault" and what it
 * printed but hadn't written out yet would be lost. The handler runs on
 * its own small stack, because the normal one is full.
 *
 * AddressSanitizer (monorax --check-memory) catches crashes itself and
 * explains them better, so leave it alone then. */
#ifndef __SANITIZE_ADDRESS__
static char *stack_top;         /* near the start of the program's stack */
static size_t stack_limit;

static void on_crash(int sig, siginfo_t *info, void *context) {
    (void)sig;
    (void)context;
    char *at = info->si_addr;
    int overflow = at < stack_top &&
                   (size_t)(stack_top - at) <= stack_limit + 65536;
    static const char overflow_message[] =
        "[RUNTIME ERROR - out of stack space (does a cell call itself "
        "too deeply?)]\n";
    static const char crash_message[] =
        "[RUNTIME ERROR - the program crashed (segmentation fault)]\n";
    fflush(stdout);
    mx_scroll_rescue();         /* lines pushed to files still get written */
    /* Nothing more can be done if the message can't be written. */
    ssize_t written;
    if (overflow) {
        written = write(2, overflow_message, sizeof overflow_message - 1);
    } else {
        written = write(2, crash_message, sizeof crash_message - 1);
    }
    (void)written;
    _exit(1);
}

__attribute__((constructor))
static void install_crash_handler(void) {
    static char handler_stack[65536];
    stack_t ss;
    memset(&ss, 0, sizeof ss);
    ss.ss_sp = handler_stack;
    ss.ss_size = sizeof handler_stack;
    if (sigaltstack(&ss, NULL) != 0) {
        return;
    }
    struct rlimit limit;
    stack_limit = (size_t)8 << 20;
    if (getrlimit(RLIMIT_STACK, &limit) == 0) {
        stack_limit = limit.rlim_cur == RLIM_INFINITY ? (size_t)-1 / 2
                                                      : (size_t)limit.rlim_cur;
    }
    stack_top = __builtin_frame_address(0);

    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_sigaction = on_crash;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, NULL);
}
#endif
