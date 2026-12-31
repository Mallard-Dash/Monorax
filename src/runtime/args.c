/* args.c: the command line of a program with an Args { ... } block.
 *
 * Before main runs, mx_args reads argv into the option variables (whose
 * defaults the start cell has just set), and the other arguments into the
 * rest trail. -h and --help print the cheat sheet, made from the
 * declarations, and end the program; a mistake (an unknown option, a
 * missing or wrong value) prints what is wrong, a "did you mean" when an
 * option is close, and the cheat sheet, and ends it with exit code 2. */

#include "runtime.h"

enum { OPT_FLAG, OPT_NUM, OPT_DEC, OPT_TEXT };

static const char *program;     /* the program's name, from argv[0] */
static const MxArgs *spec;
static char (*defaults)[64];    /* each option's default, as shown in the
                                 * cheat sheet: taken before the command
                                 * line changes the variables */

static const char *TYPE_WORDS[] = { "", "int", "float", "text" };

/* "-l, --loud <text>": an option's left column in the cheat sheet. */
static int left_column(const MxOption *o, char *buf, size_t size) {
    int n = snprintf(buf, size, "%s%s%s%s%s%s%s", o->short_name[0] ? "-" : "  ",
                     o->short_name, o->short_name[0] && o->long_name[0] ? ", " :
                     o->short_name[0] ? "" : "  ",
                     o->long_name[0] ? "--" : "", o->long_name,
                     o->kind == OPT_FLAG ? "" : " <",
                     o->kind == OPT_FLAG ? "" : TYPE_WORDS[o->kind]);
    if (o->kind != OPT_FLAG && n < (int)size - 1) {
        n += snprintf(buf + n, size - (size_t)n, ">");
    }
    return n;
}

/* An option's default, from its variable (the start cell set it), or ""
 * when there is nothing worth showing. */
static void shown_default(const MxOption *o, char *buf, size_t size) {
    buf[0] = '\0';
    if (o->kind == OPT_NUM) {
        long long v = int_in_8_bytes(o->bits) ? *(long long *)o->place : *(int *)o->place;
        snprintf(buf, size, o->bits == -64 ? "%llu" : "%lld", v);
    } else if (o->kind == OPT_DEC) {
        format_dec(buf, size, *(double *)o->place, o->bits);
    } else if (o->kind == OPT_TEXT) {
        MxColl *t = *(MxColl **)o->place;
        if (t->len > 0) {
            snprintf(buf, size, "%s", t->chars);
        }
    }
}

static void cheat_sheet(FILE *out) {
    if (spec->about[0]) {
        fprintf(out, "%s\n\n", spec->about);
    }
    fprintf(out, "Usage: %s [options]", program);
    if (spec->rest) {
        fprintf(out, " [%s...]", spec->rest_name);
    }
    fprintf(out, "\n");
    if (spec->rest && spec->rest_help[0]) {
        fprintf(out, "\nArguments:\n  %-20s%s\n", spec->rest_name, spec->rest_help);
    }
    int width = (int)strlen("-h, --help");
    char left[200];
    for (int i = 0; i < spec->count; i++) {
        int n = left_column(&spec->options[i], left, sizeof left);
        if (n > width) {
            width = n;
        }
    }
    fprintf(out, "\nOptions:\n");
    for (int i = 0; i < spec->count; i++) {
        const MxOption *o = &spec->options[i];
        left_column(o, left, sizeof left);
        fprintf(out, "  %-*s   %s", width, left, o->help);
        if (defaults[i][0]) {
            fprintf(out, " (default: %s)", defaults[i]);
        }
        fprintf(out, "\n");
    }
    fprintf(out, "  %-*s   Show this help\n", width, "-h, --help");
}

/* End the program: free what the orbits hold (so --stats and the memory
 * checks see everything freed), then exit. */
static void finish(int code) {
    fflush(stdout);
    free(defaults);
    spec->end();
    exit(code);
}

/* How many single-letter changes turn a into b (Levenshtein distance). */
static int distance(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b);
    if (la > 60 || lb > 60) {
        return 99;
    }
    int row[61];
    for (int j = 0; j <= lb; j++) {
        row[j] = j;
    }
    for (int i = 1; i <= la; i++) {
        int diagonal = row[0];
        row[0] = i;
        for (int j = 1; j <= lb; j++) {
            int above = row[j];
            int best = diagonal + (a[i - 1] != b[j - 1]);
            if (above + 1 < best) best = above + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            row[j] = best;
            diagonal = above;
        }
    }
    return row[lb];
}

/* The option name closest to `given` ("--nmae"), if one is close enough:
 * at most 2 changes, and fewer than half its length (every -x is one
 * change from every other -y, which says nothing). */
static void suggest(const char *given, char *buf, size_t size) {
    int best = 3;
    int most = ((int)strlen(given) - 1) / 2;
    if (most < best - 1) {
        best = most + 1;
    }
    buf[0] = '\0';
    char name[200];
    for (int i = 0; i < spec->count + 1; i++) {
        const char *s = i < spec->count ? spec->options[i].short_name : "h";
        const char *l = i < spec->count ? spec->options[i].long_name : "help";
        for (int k = 0; k < 2; k++) {
            const char *n = k == 0 ? s : l;
            if (!n[0]) {
                continue;
            }
            snprintf(name, sizeof name, "%s%s", k == 0 ? "-" : "--", n);
            int d = distance(given, name);
            if (d < best) {
                best = d;
                snprintf(buf, size, "%s", name);
            }
        }
    }
}

/* A mistake on the command line: say what, then show the cheat sheet. */
static void mistake(const char *format, const char *a, const char *b) {
    fflush(stdout);
    fprintf(stderr, "%s: ", program);
    fprintf(stderr, format, a, b);
    fprintf(stderr, "\n\n");
    cheat_sheet(stderr);
    finish(2);
}

static const MxOption *find_option(const char *name, size_t len, int is_long) {
    for (int i = 0; i < spec->count; i++) {
        const char *n = is_long ? spec->options[i].long_name : spec->options[i].short_name;
        if (n[0] && strlen(n) == len && strncmp(n, name, len) == 0) {
            return &spec->options[i];
        }
    }
    return NULL;
}

static void store(const MxOption *o, const char *shown, const char *value) {
    if (o->kind == OPT_NUM) {
        long long v;
        if (!parse_int(value, (long long)strlen(value), o->bits, &v)) {
            char what[80];
            snprintf(what, sizeof what, "%%s needs a whole number that fits in "
                     "%s, not \"%%s\"", number_name(o->bits));
            mistake(what, shown, value);
        }
        if (int_in_8_bytes(o->bits)) {
            *(long long *)o->place = v;
        } else {
            *(int *)o->place = (int)v;
        }
    } else if (o->kind == OPT_DEC) {
        double d;
        if (!parse_dec(value, (long long)strlen(value), &d)) {
            mistake("%s needs a number like 2.5, not \"%s\"", shown, value);
        }
        if (is_small_float(o->bits) && !round_small_float(d, o->bits, &d)) {
            char what[80];
            snprintf(what, sizeof what, "%%s needs a number that fits in %s, not \"%%s\"",
                     number_name(o->bits));
            mistake(what, shown, value);
        }
        *(double *)o->place = d;
    } else {
        MxColl *t = *(MxColl **)o->place;
        t->len = 0;
        text_append(t, value, (long long)strlen(value));
    }
}

void mx_args(int argc, char **argv, const MxArgs *args) {
    spec = args;
    program = argc > 0 && argv[0] ? argv[0] : "program";
    if (strrchr(program, '/')) {
        program = strrchr(program, '/') + 1;
    }
    defaults = checked(calloc((size_t)spec->count + 1, sizeof *defaults));
    for (int i = 0; i < spec->count; i++) {
        shown_default(&spec->options[i], defaults[i], sizeof defaults[i]);
    }
    int options_end = 0;            /* after --, everything is an argument */
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (options_end || a[0] != '-' || a[1] == '\0') {
            /* an argument, not an option ("-" alone is one too) */
            if (!spec->rest) {
                mistake("unexpected argument \"%s\"%s (this program takes "
                        "options only)", a, "");
            }
            mx_push_any(*spec->rest, (long long)text_make(a, (long long)strlen(a)), 1);
            continue;
        }
        if (strcmp(a, "--") == 0) {
            options_end = 1;
            continue;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            cheat_sheet(stdout);
            finish(0);
        }
        int is_long = a[1] == '-';
        const char *name = a + (is_long ? 2 : 1);
        const char *equals = is_long ? strchr(name, '=') : NULL;
        size_t len = equals ? (size_t)(equals - name) : strlen(name);
        const MxOption *o = find_option(name, len, is_long);
        char shown[200];
        snprintf(shown, sizeof shown, "%s%.*s", is_long ? "--" : "-", (int)len, name);
        if (o == NULL) {
            char close[200];
            suggest(shown, close, sizeof close);
            char hint[260] = "";
            if (close[0]) {
                snprintf(hint, sizeof hint, " (did you mean %s?)", close);
            }
            mistake("unknown option %s%s", shown, hint);
        }
        if (o->kind == OPT_FLAG) {
            if (equals) {
                mistake("%s takes no value%s (give it or leave it out)", shown, "");
            }
            *(int *)o->place = 1;
            continue;
        }
        const char *value = equals ? equals + 1 : NULL;
        if (value == NULL) {
            if (i + 1 >= argc) {
                mistake("%s needs a value (a %s)", shown, TYPE_WORDS[o->kind]);
            }
            value = argv[++i];
        }
        store(o, shown, value);
    }
    free(defaults);
    defaults = NULL;
}
