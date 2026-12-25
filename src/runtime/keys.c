/* keys.c: reading single key presses, for lib/keys.rax (games, live
 * programs).
 *
 *     extern cell text mx_key_read(i32 wait)
 *
 * gives the next key as a name: "a", "A", "7", "?", "space", "enter",
 * "esc", "tab", "backspace", "up", "down", "left", "right", "home", "end",
 * "pageup", "pagedown", "insert", "delete", "ctrl-a" ... "ctrl-z", or ""
 * when no key came within `wait` milliseconds (-1: wait for one; 0: don't
 * wait) or at the end of the input.
 *
 * On a terminal, the first read puts it in "key mode": keys arrive one by
 * one, without Enter, and aren't shown. mx_keys_stop() (also at exit, on
 * Ctrl-C / kill, and before every scan) puts it back. Ctrl-C still stops
 * the program: signals stay on, and the handler puts the terminal back and
 * writes waiting scroll lines before ending the program like the signal
 * would have. When the input isn't a terminal (a pipe, a file, a test),
 * the bytes are read as they come, with the same names. */

#include "runtime.h"

#include <poll.h>
#include <signal.h>
#include <termios.h>

static struct termios saved;
static int key_mode = 0;
static int kept = -1;           /* a byte read too far, for the next key */

/* Put the terminal back (safe in a signal handler: only tcsetattr). */
int mx_keys_stop(void) {
    if (key_mode) {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved);
        key_mode = 0;
    }
    return 0;
}

static void at_exit(void) {
    mx_keys_stop();
}

static void on_signal(int sig) {
    mx_keys_stop();
    mx_scroll_rescue();
    signal(sig, SIG_DFL);
    raise(sig);
}

static void watch_the_end(void) {
    static int done = 0;
    if (done) {
        return;
    }
    done = 1;
    atexit(at_exit);
    static const int SIGNALS[] = { SIGINT, SIGTERM, SIGHUP };
    for (int i = 0; i < 3; i++) {
        struct sigaction old;
        /* A signal someone chose to ignore (nohup) stays ignored. */
        if (sigaction(SIGNALS[i], NULL, &old) == 0 && old.sa_handler != SIG_IGN) {
            struct sigaction action;
            memset(&action, 0, sizeof action);
            action.sa_handler = on_signal;
            sigemptyset(&action.sa_mask);
            sigaction(SIGNALS[i], &action, NULL);
        }
    }
}

/* Key mode on a terminal: no line editing, no echo; signals stay on. */
static void start(void) {
    if (key_mode || !isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &saved) != 0) {
        return;
    }
    watch_the_end();
    struct termios raw = saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
        key_mode = 1;
    }
}

/* One byte from the input within wait ms (-1: as long as it takes), or
 * -1 when none came or the input ended. */
static int next_byte(int wait) {
    if (kept >= 0) {
        int c = kept;
        kept = -1;
        return c;
    }
    /* bytes scan already read into stdin's buffer come first (glibc) */
    if (stdin->_IO_read_ptr < stdin->_IO_read_end) {
        return getc(stdin);
    }
    struct pollfd p = { .fd = STDIN_FILENO, .events = POLLIN };
    int ready;
    do {
        ready = poll(&p, 1, wait);
    } while (ready < 0 && errno == EINTR);
    if (ready <= 0) {
        return -1;
    }
    unsigned char c;
    ssize_t n;
    do {
        n = read(STDIN_FILENO, &c, 1);
    } while (n < 0 && errno == EINTR);
    return n == 1 ? c : -1;
}

/* The rest of an escape sequence after ESC: arrows and the keys above
 * them ("\e[A", "\eOA", "\e[3~" ...). The bytes of a sequence come
 * together, so a lone ESC is the Esc key. */
static const char *escape_key(void) {
    int c = next_byte(30);
    if (c != '[' && c != 'O') {
        kept = c;                   /* Esc, then another key: keep that one */
        return "esc";
    }
    int number = 0;
    for (int i = 0; i < 8; i++) {
        c = next_byte(30);
        if (c >= '0' && c <= '9') {
            number = number * 10 + (c - '0');
        } else if (c == ';') {
            number = 0;             /* "\e[1;5A" (with Ctrl): the arrow */
        } else {
            break;
        }
    }
    switch (c) {
    case 'A': return "up";
    case 'B': return "down";
    case 'C': return "right";
    case 'D': return "left";
    case 'H': return "home";
    case 'F': return "end";
    case '~':
        switch (number) {
        case 1: case 7: return "home";
        case 4: case 8: return "end";
        case 2: return "insert";
        case 3: return "delete";
        case 5: return "pageup";
        case 6: return "pagedown";
        }
    }
    return "";                      /* a key without a name here (F1 ...) */
}

const char *mx_key_read(int wait) {
    static char one[8];
    start();
    fflush(stdout);                 /* show what was printed before */
    int c = next_byte(wait < 0 ? -1 : wait);
    if (c < 0) {
        return "";
    }
    switch (c) {
    case 27: return escape_key();
    case '\r': case '\n': return "enter";
    case '\t': return "tab";
    case ' ': return "space";
    case 127: case 8: return "backspace";
    }
    if (c < 32) {
        static char ctrl[8];
        snprintf(ctrl, sizeof ctrl, "ctrl-%c", 'a' + c - 1);
        return ctrl;
    }
    one[0] = (char)c;
    int len = 1;
    /* a UTF-8 character: its other bytes follow at once */
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    for (int i = 0; i < more; i++) {
        int b = next_byte(30);
        if (b < 0) {
            break;
        }
        one[len++] = (char)b;
    }
    one[len] = '\0';
    return one;
}
