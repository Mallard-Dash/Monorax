/* trace.c: @memory trace, every allocation and free while the program runs.
 *
 * A program with `@memory trace` at its top sets mx_tracing when it
 * starts, and before every statement mx_trace_line and mx_trace_cell, so
 * the lines can say where something happened. The runtime calls trace_...
 * wherever it makes, frees or moves a value. The lines go to stderr:
 *
 *     [memory] ln 4 in main: made trail #1
 *     [memory] ln 7 in main: freed trail #1, made on ln 4 (3 elements)
 *
 * Every value gets a number when it is made. This table finds it again by
 * its address, with where it was made. (The program without the setting
 * pays one test of mx_tracing per value.) */

#include "runtime.h"

int mx_tracing;
int mx_trace_line;              /* 0: before the first statement, or ... */
const char *mx_trace_cell;      /* ... (when this isn't NULL) after the last */

typedef struct Entry Entry;
struct Entry {
    void *at;                   /* the value                       */
    long long number;           /* its #                           */
    int kind;
    const char *name;           /* a shape's name, else NULL       */
    int line;                   /* where it was made               */
    const char *cell;
    Entry *next;                /* the next one in the same bucket */
};

static Entry **buckets;
static size_t bucket_count;     /* a power of two */
static long long made, freed;

static Entry **bucket_of(void *at) {
    size_t h = (size_t)at >> 4;
    return &buckets[(h ^ (h >> 16)) & (bucket_count - 1)];
}

static void add_entry(Entry *e) {
    Entry **b = bucket_of(e->at);
    e->next = *b;
    *b = e;
}

/* Take the entry of `at` out of the table: NULL if it has none. */
static Entry *take_entry(void *at) {
    if (bucket_count == 0) {
        return NULL;
    }
    for (Entry **p = bucket_of(at); *p != NULL; p = &(*p)->next) {
        if ((*p)->at == at) {
            Entry *e = *p;
            *p = e->next;
            return e;
        }
    }
    return NULL;
}

static void grow_table(void) {
    Entry **old = buckets;
    size_t old_count = bucket_count;
    bucket_count = old_count ? old_count * 2 : 256;
    buckets = checked(calloc(bucket_count, sizeof *buckets));
    for (size_t i = 0; i < old_count; i++) {
        while (old[i] != NULL) {
            Entry *e = old[i];
            old[i] = e->next;
            add_entry(e);
        }
    }
    free(old);
}

/* ---------- the lines ---------- */

/* Where the lines go: stderr, or while a value is being printed, a buffer.
 * print(x) frees x before it writes the line break; its line must not
 * come in the middle of what is printed. */
static FILE *lines;
static int paused;
static char *waiting;
static size_t waiting_size;

void trace_pause(void) {
    if (!paused) {
        paused = 1;
        lines = checked(open_memstream(&waiting, &waiting_size));
    }
}

/* After the line break (the generated code calls it after every print and
 * emit). */
void mx_trace_go_on(void) {
    if (paused) {
        paused = 0;
        fclose(lines);
        lines = stderr;
        fflush(stdout);
        fwrite(waiting, 1, waiting_size, stderr);
        free(waiting);
    }
}


static const char *kind_word(int kind) {
    return kind == MX_ARRAY ? "array" : kind == MX_TRAIL ? "trail"
         : kind == MX_ATLAS ? "atlas" : kind == MX_SHAPE ? "shape"
         : kind == MX_SCROLL ? "scroll" : "text";
}

static void put_place(int line, const char *cell) {
    if (line > 0) {
        fprintf(lines, "ln %d in %s", line, cell);
    } else {
        fprintf(lines, "at the %s", cell != NULL ? "end" : "start");
    }
}

/* "[memory] ln 4 in main: <what> trail #1", without the line break. What
 * the program printed so far goes first, so both come in the right order. */
static void start_line(const char *what, Entry *e) {
    if (lines == NULL) {
        lines = stderr;
    }
    if (!paused) {
        fflush(stdout);
    }
    fprintf(lines, "[memory] ");
    put_place(mx_trace_line, mx_trace_cell);
    fprintf(lines, ": %s %s #%lld", what, kind_word(e->kind), e->number);
    if (e->name != NULL) {
        fprintf(lines, " (%s)", e->name);
    }
}

/* What is in a value that goes, to recognize it: a text's first 30
 * characters, or how many elements. */
static void put_contents(MxColl *c) {
    if (c->kind == MX_TEXT) {
        fprintf(lines, " (\"");
        for (int i = 0; i < c->len && i < 30; i++) {
            unsigned char ch = (unsigned char)c->chars[i];
            fputc(ch < 32 || ch == 127 ? '.' : ch, lines);
        }
        fprintf(lines, c->len > 30 ? "...\")" : "\")");
    } else if (c->kind <= MX_ATLAS) {
        fprintf(lines, " (%d %s%s)", c->len, c->kind == MX_ATLAS ? "key" : "element",
                c->len == 1 ? "" : "s");
    }
}

/* ---------- what the runtime tells ---------- */

void trace_made(void *at, int kind, const char *name) {
    if ((size_t)(made - freed) >= bucket_count) {
        grow_table();
    }
    Entry *e = checked(malloc(sizeof *e));
    *e = (Entry){ at, ++made, kind, name, mx_trace_line, mx_trace_cell, NULL };
    add_entry(e);
    start_line("made", e);
    fputc('\n', lines);
}

/* Right before `at` is freed. */
void trace_freed(void *at) {
    Entry *e = take_entry(at);
    if (e == NULL) {
        return;
    }
    freed++;
    start_line("freed", e);
    fprintf(lines, ", made ");
    if (e->line > 0) {
        fprintf(lines, "on ");
    }
    put_place(e->line, e->cell);
    put_contents(at);
    fputc('\n', lines);
    free(e);
}

/* Freed while it is borrowed (borrow.c), so it stays a little longer. */
void trace_waits(void *at) {
    Entry *e = take_entry(at);
    if (e == NULL) {
        return;
    }
    start_line("not yet freed (still in use)", e);
    fputc('\n', lines);
    add_entry(e);
}

/* A collection or text needs more room than it had. */
void trace_grew(void *at, long long room) {
    Entry *e = take_entry(at);
    if (e == NULL) {
        return;
    }
    start_line("grew", e);
    fprintf(lines, " to room for %lld\n", room);
    add_entry(e);
}

/* t = value: t stays at its address, but what is there is another value
 * now. The numbers follow the values. */
void trace_swap(void *a, void *b) {
    Entry *ea = take_entry(a), *eb = take_entry(b);
    if (ea != NULL) {
        ea->at = b;
        add_entry(ea);
    }
    if (eb != NULL) {
        eb->at = a;
        add_entry(eb);
    }
}

/* ---------- the end ---------- */

static int by_number(const void *a, const void *b) {
    long long x = (*(Entry *const *)a)->number, y = (*(Entry *const *)b)->number;
    return (x > y) - (x < y);
}

/* The totals, and the first ten values that were never freed: a runtime
 * error or exit() ends the program without freeing what it has. */
__attribute__((destructor))
static void trace_end(void) {
    if (!mx_tracing) {
        return;
    }
    mx_trace_go_on();
    lines = stderr;
    fflush(stdout);
    fprintf(stderr, "[memory] %lld made, %lld freed", made, freed);
    size_t left = (size_t)(made - freed), n = 0;
    if (left > 0) {
        fprintf(stderr, ", %zu never freed:", left);
        Entry **all = checked(malloc(left * sizeof *all));
        for (size_t i = 0; i < bucket_count; i++) {
            for (Entry *e = buckets[i]; e != NULL; e = e->next) {
                all[n++] = e;
            }
        }
        qsort(all, n, sizeof *all, by_number);
        for (size_t i = 0; i < n && i < 10; i++) {
            fprintf(stderr, "%s %s #%lld (", i > 0 ? "," : "", kind_word(all[i]->kind),
                    all[i]->number);
            put_place(all[i]->line, all[i]->cell);
            fputc(')', stderr);
        }
        fprintf(stderr, n > 10 ? ", ...\n" : "\n");
        for (size_t i = 0; i < n; i++) {
            free(all[i]);
        }
        free(all);
    } else {
        fputc('\n', stderr);
    }
    free(buckets);
    buckets = NULL;
    bucket_count = 0;
}
