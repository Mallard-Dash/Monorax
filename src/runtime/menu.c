/* menu.c: menu(options), the built-in menu.
 *
 * menu(options) shows the texts of an array or trail(text) one per line,
 * lets the user pick one, and gives its index (0 for the first), or -1
 * when they leave without picking (q, Esc, Ctrl+D, or the end of the
 * input). The program decides what each choice does:
 *
 *     trail options = ["Status", "Reboot", "Exit"]
 *     num pick = menu(options)
 *     if pick == 0 { ... } else if pick == 1 { ... }
 *
 * On a terminal it is picked with the arrow keys (or j / k, w / s) and
 * Enter; 1-9 pick an option at once. The terminal is put in raw mode
 * (keys arrive one by one, unechoed) while the menu is up, and put back
 * after, also when the program ends there with Ctrl+C. When the input or
 * output isn't a terminal (a pipe, a file, a test), it falls back to a
 * numbered list and reads a number from the input instead. */

#include "runtime.h"

#include <poll.h>
#include <termios.h>

static struct termios saved;
static int raw_on = 0;

static void show(const char *s) {
    fputs(s, stdout);
}

/* Put the terminal back the way it was, and show the cursor again. */
static void restore(void) {
    if (raw_on) {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved);
        raw_on = 0;
        show("\033[?25h");
        fflush(stdout);
    }
}

static int enter_raw(void) {
    if (tcgetattr(STDIN_FILENO, &saved) != 0) {
        return 0;
    }
    static int registered = 0;
    if (!registered) {
        atexit(restore);        /* also if the program ends in the menu */
        registered = 1;
    }
    struct termios raw = saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG);
    raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
        return 0;
    }
    raw_on = 1;
    show("\033[?25l");          /* hide the cursor */
    return 1;
}

static const char *label(MxColl *options, int i, int *len) {
    MxColl *t = (MxColl *)options->values[i];
    *len = t != NULL ? t->len : 0;
    return t != NULL ? t->chars : "";
}

/* Draw every option, the chosen one highlighted; the cursor ends up on
 * the line below the menu. With again, first go back up over the old one. */
static void draw(MxColl *options, int chosen, int again, int done) {
    int n = options->len;
    if (again) {
        printf("\033[%dA", n);
    }
    for (int i = 0; i < n; i++) {
        int len;
        const char *s = label(options, i, &len);
        show("\r\033[2K");
        if (i == chosen && !done) {
            printf("\033[7m > %.*s \033[0m\n", len, s);  /* inverted */
        } else if (i == chosen) {
            printf(" \033[1m> %.*s\033[0m\n", len, s);   /* bold */
        } else {
            printf("   %.*s\n", len, s);
        }
    }
    fflush(stdout);
}

/* One key. Arrow keys come as ESC [ A ... (or ESC O A): those give 'U' and
 * 'D' (up, down), 'H' and 'E' (home, end); Esc on its own gives 27. -1 at
 * the end of the input. */
static int read_key(void) {
    unsigned char c;
    if (read(STDIN_FILENO, &c, 1) != 1) {
        return -1;
    }
    if (c != 27) {
        return c;
    }
    struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
    unsigned char seq[2];
    if (poll(&p, 1, 50) <= 0 || read(STDIN_FILENO, &seq[0], 1) != 1) {
        return 27;                      /* Esc alone */
    }
    if ((seq[0] != '[' && seq[0] != 'O') || read(STDIN_FILENO, &seq[1], 1) != 1) {
        return 0;
    }
    switch (seq[1]) {
    case 'A': return 'U';
    case 'B': return 'D';
    case 'H': return 'H';
    case 'F': return 'E';
    default:  return 0;                 /* another key: ignored */
    }
}

static int pick_with_keys(MxColl *options) {
    int n = options->len;
    int chosen = 0;
    draw(options, chosen, 0, 0);
    while (1) {
        int key = read_key();
        if (key == 'U' || key == 'k' || key == 'w') {
            chosen = (chosen + n - 1) % n;      /* up, round to the end */
        } else if (key == 'D' || key == 'j' || key == 's') {
            chosen = (chosen + 1) % n;
        } else if (key == 'H') {
            chosen = 0;
        } else if (key == 'E') {
            chosen = n - 1;
        } else if (key >= '1' && key <= '9' && key - '1' < n) {
            chosen = key - '1';
            draw(options, chosen, 1, 1);
            return chosen;
        } else if (key == '\r' || key == '\n' || key == ' ') {
            draw(options, chosen, 1, 1);
            return chosen;
        } else if (key == 3) {                  /* Ctrl+C: end, as usual */
            restore();
            signal(SIGINT, SIG_DFL);
            raise(SIGINT);
            return -1;
        } else if (key == 'q' || key == 27 || key == 4 || key == -1) {
            return -1;                          /* q, Esc, Ctrl+D, end */
        } else {
            continue;
        }
        draw(options, chosen, 1, 0);
    }
}

/* Without a terminal: a numbered list, then a number from the input. */
static int pick_with_numbers(MxColl *options) {
    int n = options->len;
    for (int i = 0; i < n; i++) {
        int len;
        const char *s = label(options, i, &len);
        printf("%d. %.*s\n", i + 1, len, s);
    }
    char line[64];
    while (1) {
        show("> ");
        fflush(stdout);
        if (fgets(line, sizeof line, stdin) == NULL) {
            show("\n");
            return -1;
        }
        char *end;
        long k = strtol(line, &end, 10);
        while (*end == ' ' || *end == '\n' || *end == '\r' || *end == '\t') {
            end++;
        }
        if (end != line && *end == '\0' && k >= 1 && k <= n) {
            return (int)k - 1;
        }
        printf("Pick a number from 1 to %d\n", n);
    }
}

int mx_menu(MxColl *options, int free_options, int line) {
    if (options->len == 0) {
        runtime_error(line, "a menu needs at least one option");
    }
    fflush(stdout);
    int chosen;
    if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && enter_raw()) {
        chosen = pick_with_keys(options);
        restore();
    } else {
        chosen = pick_with_numbers(options);
    }
    if (free_options) {
        mx_free(options);
    }
    return chosen;
}
