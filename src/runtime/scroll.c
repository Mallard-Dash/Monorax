/* scroll.c: scrolls, Monorax's files.
 *
 *   scroll log = scroll("log.txt")   mx_scroll_open
 *   push(log, "a line")              mx_scroll_push: adds the line at the end
 *   pull(log), has(log)              mx_scroll_pull / has: read line by line
 *   repeat line in log { }           mx_scroll_walk
 *   save(log)                        mx_scroll_save: write what was pushed now
 *   wipe(log)                        mx_scroll_wipe: empty the file
 *   found("log.txt")                 mx_scroll_found: is there such a file?
 *
 * A scroll streams: it never holds the whole file. Reading goes through a
 * FILE (the read side, opened at the first read), from the start of the
 * file on. Writing always adds at the end: pushed lines wait in the
 * scroll's own buffer and are written (the write side, a file descriptor
 * opened with O_APPEND at the first write) when the buffer is full, before
 * any read (so a read sees every line pushed), at save, at wipe, when the
 * scroll's block ends (mx_free calls scroll_close), and when the program
 * ends in any other way: at exit (also after a runtime error), and on
 * Ctrl-C, kill and a crash (mx_scroll_rescue, which only uses what is
 * safe in a signal handler). So a pushed line is never lost silently: it
 * reaches the file, or the program says why it couldn't.
 *
 * A file that doesn't exist yet reads as empty; it is made at the first
 * push or wipe. Two scrolls on the same file stay in order: before one
 * writes or reads, the others on that file write what they have. */

#include "runtime.h"

#include <fcntl.h>
#include <sys/stat.h>

#define BUFFER_SIZE 65536

struct MxScroll {
    int kind;                   /* MX_SCROLL, where a MxColl has its kind */
    int fd;                     /* the write side, or -1 until the first write */
    FILE *in;                   /* the read side, or NULL until the first read */
    char *path;
    int line;                   /* where it was opened, for errors at its end */
    int used;                   /* bytes waiting in buffer                  */
    char *buffer;               /* lines pushed, not written yet            */
    struct MxScroll *next;      /* the list of open scrolls                 */
    struct MxScroll *prev;
};

static MxScroll *open_scrolls;  /* every scroll not closed yet */

/* ---------- writing ---------- */

/* Write n bytes, going on after a partial write. 0, or the errno. Only
 * calls that are safe in a signal handler. */
static int write_all(int fd, const char *p, size_t n) {
    while (n > 0) {
        ssize_t done = write(fd, p, n);
        if (done < 0 && errno == EINTR) {
            continue;
        }
        if (done <= 0) {
            return done < 0 ? errno : EIO;
        }
        p += done;
        n -= (size_t)done;
    }
    return 0;
}

static int open_for_writing(MxScroll *s) {
    if (s->fd < 0) {
        s->fd = open(s->path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    }
    return s->fd < 0 ? errno : 0;
}

/* Write the waiting lines. 0, or the errno; the lines stay waiting then. */
static int write_waiting(MxScroll *s) {
    if (s->used == 0) {
        return 0;
    }
    int err = open_for_writing(s);
    if (err == 0) {
        err = write_all(s->fd, s->buffer, (size_t)s->used);
    }
    if (err == 0) {
        s->used = 0;
    }
    return err;
}

static void write_or_fail(MxScroll *s, int line) {
    int err = write_waiting(s);
    if (err != 0) {
        s->used = 0;            /* said once: don't try again at exit */
        runtime_error(line, "can't write to %s (%s)", s->path, strerror(err));
    }
}

/* Before s reads or writes: the other scrolls on the same file write what
 * they have, so lines reach the file in the order they were pushed. */
static void others_first(MxScroll *s, int line) {
    for (MxScroll *o = open_scrolls; o != NULL; o = o->next) {
        if (o != s && o->used > 0 && strcmp(o->path, s->path) == 0) {
            write_or_fail(o, line);
        }
    }
}

/* ---------- the end of the program ---------- */

/* Write every scroll's waiting lines from a signal handler or a crash:
 * only open and write, which are safe there. A line being pushed right
 * when the signal came may be lost; every line before it is written. */
void mx_scroll_rescue(void) {
    for (MxScroll *s = open_scrolls; s != NULL; s = s->next) {
        if (s->used > 0 && open_for_writing(s) == 0) {
            write_all(s->fd, s->buffer, (size_t)s->used);
            s->used = 0;
        }
    }
}

/* At exit (main returned, or a runtime error): write what is left. A
 * failure is reported, but exit is already under way. */
static void at_exit(void) {
    for (MxScroll *s = open_scrolls; s != NULL; s = s->next) {
        int err = write_waiting(s);
        if (err != 0) {
            fflush(stdout);
            fprintf(stderr, "[RUNTIME ERROR - can't write to %s (%s) on ln %d]\n",
                    s->path, strerror(err), s->line);
            s->used = 0;
        }
    }
}

/* Ctrl-C (SIGINT), kill (SIGTERM) and a closed terminal (SIGHUP): write
 * the waiting lines, then end the program the way the signal would have. */
static void on_signal(int sig) {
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
        if (sigaction(SIGNALS[i], NULL, &old) == 0 && old.sa_handler == SIG_DFL) {
            struct sigaction action;
            memset(&action, 0, sizeof action);
            action.sa_handler = on_signal;
            sigemptyset(&action.sa_mask);
            sigaction(SIGNALS[i], &action, NULL);
        }
    }
}

/* ---------- opening and closing ---------- */

static char *path_of(MxColl *path, int free_path, int line) {
    const char *chars = mx_text_chars(path);
    if (chars[0] == '\0') {
        runtime_error(line, "a file name for scroll (it got \"\")");
    }
    if (strlen(chars) != (size_t)path->len) {
        runtime_error(line, "a file name without a \\0 character, for scroll");
    }
    char *copy = checked(strdup(chars));
    drop(path, free_path);
    return copy;
}

MxScroll *mx_scroll_open(MxColl *path, int free_path, int line) {
    char *name = path_of(path, free_path, line);
    struct stat info;
    if (stat(name, &info) == 0 && S_ISDIR(info.st_mode)) {
        runtime_error(line, "%s is a folder, not a file", name);
    }
    watch_the_end();
    MxScroll *s = checked(calloc(1, sizeof *s));
    s->kind = MX_SCROLL;
    s->fd = -1;
    s->path = name;
    s->line = line;
    s->buffer = checked(malloc(BUFFER_SIZE));
    s->next = open_scrolls;
    if (open_scrolls != NULL) {
        open_scrolls->prev = s;
    }
    open_scrolls = s;
    if (mx_tracing) {
        trace_made(s, MX_SCROLL, s->path);
    }
    return s;
}

/* At the end of the scroll's block (from mx_free): write what is
 * waiting, then close the file. */
void scroll_close(MxScroll *s) {
    if (mx_tracing) {
        trace_freed(s);
    }
    int err = write_waiting(s);
    if (s->fd >= 0 && close(s->fd) != 0 && err == 0) {
        err = errno;            /* some file systems report a failed write here */
    }
    if (s->in != NULL) {
        fclose(s->in);
    }
    if (s->prev != NULL) {
        s->prev->next = s->next;
    } else {
        open_scrolls = s->next;
    }
    if (s->next != NULL) {
        s->next->prev = s->prev;
    }
    if (err != 0) {
        runtime_error(s->line, "can't write to %s (%s)", s->path, strerror(err));
    }
    free(s->buffer);
    free(s->path);
    free(s);
}

int mx_scroll_found(MxColl *path, int free_path, int line) {
    (void)line;
    struct stat info;
    int found = stat(mx_text_chars(path), &info) == 0 && !S_ISDIR(info.st_mode);
    drop(path, free_path);
    return found;
}

/* ---------- pushing ---------- */

int mx_scroll_push(MxScroll *s, MxColl *t, int free_t, int line) {
    others_first(s, line);
    /* Open the file at the first push, so a file that can't be written
     * is reported here, at the push, and not later when the line would
     * be written. */
    int err = open_for_writing(s);
    if (err != 0) {
        drop(t, free_t);
        runtime_error(line, "can't write to %s (%s)", s->path, strerror(err));
    }
    size_t n = (size_t)t->len + 1;      /* the line and its '\n' */
    if ((size_t)s->used + n > BUFFER_SIZE) {
        write_or_fail(s, line);
    }
    if (n > BUFFER_SIZE) {
        /* Longer than the buffer: straight to the file. */
        int err = open_for_writing(s);
        if (err == 0) {
            err = write_all(s->fd, mx_text_chars(t), n - 1);
        }
        if (err == 0) {
            err = write_all(s->fd, "\n", 1);
        }
        if (err != 0) {
            drop(t, free_t);
            runtime_error(line, "can't write to %s (%s)", s->path, strerror(err));
        }
    } else {
        /* used grows only once the bytes are there, so a signal handler
         * (mx_scroll_rescue) never writes half a line. */
        memcpy(s->buffer + s->used, mx_text_chars(t), n - 1);
        s->buffer[s->used + n - 1] = '\n';
        s->used += (int)n;
    }
    drop(t, free_t);
    return 1;
}

int mx_scroll_save(MxScroll *s, int line) {
    others_first(s, line);
    write_or_fail(s, line);
    return 1;
}

/* Empty the file (making it if there is none), and read from its start
 * again. Lines waiting to be written would be erased anyway: dropped. */
int mx_scroll_wipe(MxScroll *s, int line) {
    others_first(s, line);
    s->used = 0;
    int fd = open(s->path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        runtime_error(line, "can't write to %s (%s)", s->path, strerror(errno));
    }
    close(fd);
    if (s->in != NULL) {
        rewind(s->in);
    }
    return 1;
}

/* ---------- reading ---------- */

/* Ready to read: every pushed line written, the read side open. Gives 0
 * when there is no file (yet), which reads as an empty one. */
static int ready_to_read(MxScroll *s, int line) {
    others_first(s, line);
    write_or_fail(s, line);
    if (s->in == NULL) {
        s->in = fopen(s->path, "r");
        if (s->in == NULL && errno == ENOENT) {
            return 0;
        }
        if (s->in == NULL) {
            runtime_error(line, "can't read %s (%s)", s->path, strerror(errno));
        }
    }
    clearerr(s->in);            /* lines may have been added since the end */
    return 1;
}

/* Read the next line into dst (without its "\n", or "\r\n"). 0 at the
 * end of the file. */
static int read_line(MxScroll *s, MxColl *dst, int line) {
    dst->len = 0;
    if (!ready_to_read(s, line)) {
        text_append(dst, "", 0);
        return 0;
    }
    int c = getc(s->in);
    if (c == EOF) {
        if (ferror(s->in)) {
            runtime_error(line, "can't read %s (%s)", s->path, strerror(errno));
        }
        text_append(dst, "", 0);
        return 0;
    }
    char chunk[512];
    int n = 0;
    while (c != EOF && c != '\n') {
        chunk[n++] = (char)c;
        if (n == (int)sizeof chunk) {
            text_append(dst, chunk, n);
            n = 0;
        }
        c = getc(s->in);
    }
    text_append(dst, chunk, n);
    if (dst->len > 0 && dst->chars[dst->len - 1] == '\r') {
        dst->len--;
        dst->chars[dst->len] = '\0';
    }
    return 1;
}

/* pull(s): the next line, as a new text ("" at the end of the file). */
MxColl *mx_scroll_pull(MxScroll *s, int line) {
    MxColl *t = mx_new(MX_TEXT, 0, line);
    read_line(s, t, line);
    return t;
}

/* has(s): is there a line left to read? */
int mx_scroll_has(MxScroll *s, int line) {
    if (!ready_to_read(s, line)) {
        return 0;
    }
    int c = getc(s->in);
    if (c == EOF) {
        return 0;
    }
    ungetc(c, s->in);
    return 1;
}

/* repeat line in s: the next line into the loop's text, 0 at the end. */
int mx_scroll_walk(MxScroll *s, MxColl *item, int line) {
    return read_line(s, item, line);
}
