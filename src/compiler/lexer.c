#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "token.h"
 
/* ============================================================
 * This section defines how Monorax is spelled.
 * ============================================================ */
 
static const char *KEYWORDS[] = {
    "if", "else", "chase", "repeat", "sym", "stop", "skip", "none",
    "print", "emit", "flag", "mass", "fetch", "route", "shape", "cell",
    "array", "trail", "atlas", "rev", "text", "scan",
    "i8", "i16", "i32", "i64", "f64",
    "return", "extern", "latch", "Orbit", "Args", "scroll", NULL
};
 
/* 2. One-character symbols. ';' is handled on its own: it works like a
 *    line break (see 6). */
static const char *SYMBOLS = "(){}[]<>*+=-|/!,%:&^~";
 
/* 3. What starts a comment? "" means no comments yet. */
static const char *COMMENT_START = "##";

/* 2b. Two-character operators. Checked before SYMBOLS so "==" wins over "=". */
static const char *OPERATORS[] = { "==", "+=", "-=", "!=", ">=", "<=", "**", "->",
                                   "&&", "||", "<<", ">>", NULL };

/* 4. Which characters may START a name? */
static int is_name_start(int c) {
    return isalpha(c) || c == '_';
}
 
/* 5. Which characters may come AFTER the first one? */
static int is_name_part(int c) {
    return isalnum(c) || c == '_';
}
 
/* 6. Which tokens may END a statement? A line break after one of these
 *    becomes a NEWLINE token. After anything else (like '{' or '+') the
 *    statement simply continues on the next line. Names and numbers can
 *    always end a statement. A ';' ends a statement where a line break
 *    would; anywhere else it does nothing (an error inside ( ) and [ ]). */
static const char *ENDING_KEYWORDS[] = { "return", "print", "emit", "stop", "skip", "none", NULL };
static const char *ENDING_SYMBOLS = ")]}";

/* 7. Inside these brackets line breaks are ignored, so a long call or
 *    list can be split over several lines. */
static const char *OPEN_BRACKETS  = "([";
static const char *CLOSE_BRACKETS = ")]";

 
/* ============================================================
 * THE MACHINERY
 * ============================================================ */
 
/* Is the word (len characters from start) in the given word list? */
static int in_list(const char **list, const char *start, int len) {
    for (int i = 0; list[i] != NULL; i++) {
        if ((int)strlen(list[i]) == len &&
            strncmp(start, list[i], len) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_keyword(const char *start, int len) {
    return in_list(KEYWORDS, start, len);
}

/* Does an operator from OPERATORS start at p? Returns its length, or 0. */
static int match_operator(const char *p) {
    for (int i = 0; OPERATORS[i] != NULL; i++) {
        size_t n = strlen(OPERATORS[i]);
        if (strncmp(p, OPERATORS[i], n) == 0) return (int)n;
    }
    return 0;
}

/* The lexer's error codes are 8, 9 and 21; the parser uses the others
 * (see docs/parser.md for the full list). */
const char *lex_file_name = NULL;

static void lex_error(int code, const char *expected, const char *got,
                      int len, int line) {
    fprintf(stderr, "[ERROR %d - Expected %s, Got %.*s on ln %d%s%s]\n",
            code, expected, len, got, line,
            lex_file_name ? " in " : "", lex_file_name ? lex_file_name : "");
}

/* Where a text and a ${...} in it end. A ${...} may hold texts of its
 * own, with ${...} in them: "total: ${upper("x${n}")}". */

const char *skip_value(const char *p) {
    int depth = 1;
    while (*p != '\0' && *p != '\n') {
        if (*p == '"') {
            p = skip_text(p);
            if (p == NULL) {
                return NULL;
            }
            continue;
        }
        if (*p == '{') {
            depth++;
        } else if (*p == '}' && --depth == 0) {
            return p;
        }
        p++;
    }
    return NULL;
}

const char *skip_text(const char *p) {
    p++;                                    /* the opening quote */
    while (*p != '"') {
        if (*p == '\0' || *p == '\n') {
            return NULL;
        }
        if (*p == '\\' && p[1] != '\0' && p[1] != '\n') {
            p += 2;                         /* \" doesn't end the text */
            continue;
        }
        if (*p == '$' && p[1] == '{') {
            const char *close = skip_value(p + 2);
            /* An unclosed ${ is plain text here; the parser reports it. */
            p = close != NULL ? close + 1 : p + 2;
            continue;
        }
        p++;
    }
    return p + 1;
}

/* Walk through the text and store one Token per piece in out[]. */
int lex(const char *p, Token *out, int max) {
    return lex_from_line(p, out, max, 1);
}

int lex_from_line(const char *p, Token *out, int max, int first_line) {
    size_t comment_len = strlen(COMMENT_START);
    int can_end = 0;   /* could the last token end a statement? */
    int depth = 0;     /* how many ( or [ are open right now */
    int line = first_line;  /* which line we are on, for error messages */
    int n = 0;         /* how many tokens are stored so far */

/* Store one token. One slot is always kept free for the final TOK_EOF. */
#define EMIT(kind, from, length)                                         \
    do {                                                                 \
        if (n >= max - 1) {                                              \
            lex_error(9, "a shorter program", "too many tokens", 15,     \
                      line);                                             \
            return -1;                                                   \
        }                                                                \
        out[n++] = (Token){ (kind), (from), (length), line };            \
    } while (0)

    while (*p != '\0') {
        unsigned char c = (unsigned char)*p;

        if (c == '\n') {
            if (can_end && depth == 0) {
                EMIT(TOK_NEWLINE, p, 1);
                can_end = 0;
            }
            line++;
            p++;

        } else if (isspace(c)) {
            p++;

        } else if (comment_len > 0 &&
                   strncmp(p, COMMENT_START, comment_len) == 0) {
            /* skip to the end of the line */
            while (*p != '\0' && *p != '\n') {
                p++;
            }

        } else if (isdigit(c)) {
            /* A whole number (42), or a decimal one (3.14): a dot counts
             * only with a digit on both sides, so 1. and .5 aren't numbers.
             * 0x starts a hex number (0xFF), 0b a binary one (0b101); the
             * parser works out their values (parse_number). */
            const char *start = p;
            if (c == '0' && (p[1] == 'x' || p[1] == 'X')) {
                p += 2;
                while (isxdigit((unsigned char)*p)) {
                    p++;
                }
                if (p == start + 2 || is_name_part((unsigned char)*p)) {
                    lex_error(8, "a hex digit after 0x (like 0xFF)", start,
                              (int)(p - start) + (p != start + 2), line);
                    return -1;
                }
                EMIT(TOK_NUMBER, start, (int)(p - start));
                can_end = 1;
                continue;
            }
            if (c == '0' && (p[1] == 'b' || p[1] == 'B')) {
                p += 2;
                while (*p == '0' || *p == '1') {
                    p++;
                }
                if (p == start + 2 || is_name_part((unsigned char)*p)) {
                    lex_error(8, "a binary digit after 0b (like 0b101)", start,
                              (int)(p - start) + (p != start + 2), line);
                    return -1;
                }
                EMIT(TOK_NUMBER, start, (int)(p - start));
                can_end = 1;
                continue;
            }
            while (isdigit((unsigned char)*p)) {
                p++;
            }
            if (*p == '.' && isdigit((unsigned char)p[1])) {
                p++;
                while (isdigit((unsigned char)*p)) {
                    p++;
                }
                if (*p == '.' && isdigit((unsigned char)p[1])) {
                    lex_error(8, "a number with one dot (like 3.14)", start,
                              (int)(p - start) + 2, line);
                    return -1;
                }
            }
            EMIT(TOK_NUMBER, start, (int)(p - start));
            can_end = 1;

        } else if (is_name_start(c)) {
            const char *start = p;
            p++;
            while (*p != '\0' && is_name_part((unsigned char)*p)) {
                p++;
            }
            int len = (int)(p - start);
            int keyword = is_keyword(start, len);
            EMIT(keyword ? TOK_KEYWORD : TOK_NAME, start, len);
            can_end = !keyword || in_list(ENDING_KEYWORDS, start, len);

        } else if (c == '"') {
            /* Text in quotes. It must end on the same line. A backslash
             * escapes the next character, so \" doesn't end the text, and
             * a ${...} may hold texts of its own (see skip_text); the
             * parser works out the rest. */
            const char *start = p;
            p = skip_text(p);
            if (p == NULL) {
                lex_error(21, "\" to close the text", "end of line", 11,
                          line);
                return -1;
            }
            EMIT(TOK_STRING, start, (int)(p - start));
            can_end = 1;

        } else if (match_operator(p) > 0) {
            int len = match_operator(p);
            EMIT(TOK_SYMBOL, p, len);
            can_end = 0;          /* an operator never ends a statement */
            p += len;

        } else if (strchr(SYMBOLS, c) != NULL) {
            EMIT(TOK_SYMBOL, p, 1);
            if (strchr(OPEN_BRACKETS, c) != NULL) {
                depth++;
            } else if (strchr(CLOSE_BRACKETS, c) != NULL && depth > 0) {
                depth--;
            }
            can_end = strchr(ENDING_SYMBOLS, c) != NULL;
            p++;

        } else if (c == '.' && n > 0 && (out[n - 1].type == TOK_NAME ||
                   (out[n - 1].type == TOK_SYMBOL && out[n - 1].start[0] == ']')) &&
                   out[n - 1].start + out[n - 1].len == p &&
                   is_name_start((unsigned char)p[1])) {
            /* math.abs or e.x: a dot right between two names; t[i].x: after
             * a ]. Whether the first is a fetched file is up to the parser. */
            EMIT(TOK_SYMBOL, p, 1);
            can_end = 0;
            p++;

        } else if (c == '.' && n > 0 && out[n - 1].type == TOK_SYMBOL &&
                   out[n - 1].start[0] == ')' && out[n - 1].start + 1 == p &&
                   is_name_start((unsigned char)p[1])) {
            /* f().x: a field of a value that isn't in a variable */
            lex_error(8, "a valid character (to use a field, store the shape in "
                      "a variable first: Point p = f(), then p.x)", p, 1, line);
            return -1;
        } else if (c == '.' && p[1] == '.') {
            /* A range from Rust, Kotlin or Ruby: 0..3 */
            lex_error(8, "a valid character (write a range with ->, like "
                      "repeat i in 1->10)", p, 2, line);
            return -1;
        } else if (c == '.') {
            /* Python's t.append(5) or t.pop(): Monorax has no methods. */
            lex_error(8, "a valid character (Monorax has no methods: write "
                      "push(t, 5) instead of t.push(5))", p, 1, line);
            return -1;
        } else if (c == ';') {
            if (depth > 0) {
                lex_error(8, "a line break or ; outside ( ) and [ ]", p, 1, line);
                return -1;
            }
            if (can_end) {
                EMIT(TOK_NEWLINE, p, 1);
                can_end = 0;
            }
            p++;
        } else {
            lex_error(8, "a valid character", p, 1, line);
            return -1;
        }
    }

    /* The file may not end with a line break: close the last statement. */
    if (can_end && depth == 0) {
        EMIT(TOK_NEWLINE, p, 0);
    }
#undef EMIT

    /* EMIT always leaves this last slot free. */
    out[n++] = (Token){ TOK_EOF, p, 0, line };
    return n;
}

char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }

    /* 1. How big is the file? */
    fseek(f, 0, SEEK_END);          /* jump to the end */
    long size = ftell(f);           /* position = number of bytes */
    fseek(f, 0, SEEK_SET);          /* jump back to the start */
    if (size < 0) {
        fclose(f);
        return NULL;
    }

    /* 2. Reserve memory, plus 1 byte for '\0' */
    char *text = malloc(size + 1);
    if (text == NULL) {
        fclose(f);
        return NULL;
    }

    /* 3. Copy the file into that memory */
    size_t got = fread(text, 1, size, f);
    text[got] = '\0';               /* mark where the text ends */

    fclose(f);
    return text;
}
/* ============================================================
 * STAND-ALONE MODE: print the tokens of a file.
 * Build with:  gcc -Wall -Wextra -DLEXER_MAIN -o lexer lexer.c
 * (The parser build leaves this out and uses its own main.)
 * ============================================================ */
#ifdef LEXER_MAIN

int main(int argc, char **argv) {
    static const char *NAMES[] = { "KEYWORD", "NAME", "NUMBER",
                                   "SYMBOL", "NEWLINE", "EOF", "STRING" };

    if (argc != 2) {
        fprintf(stderr, "usage: %s <file.mx>\n", argv[0]);
        return 1;
    }

    char *source = read_file(argv[1]);
    if (source == NULL) {
        fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    /* Every token but the last two takes at least one character, so this
     * many always fit. */
    int max = (int)strlen(source) + 2;
    Token *tokens = malloc(sizeof(Token) * max);
    int count = tokens == NULL ? -1 : lex(source, tokens, max);
    for (int i = 0; i < count; i++) {
        Token t = tokens[i];
        if (t.type == TOK_NEWLINE || t.type == TOK_EOF) {
            printf("%s\n", NAMES[t.type]);
        } else {
            printf("%-8s %.*s\n", NAMES[t.type], t.len, t.start);
        }
    }

    free(tokens);
    free(source);
    return count < 0 ? 1 : 0;
}

#endif
/*  (\___/)          (\___/)
    (o   o)          (o   o)
     \   /            \   /
      \ /  _.-""""-._  \ /
       `.-"  .-""-.  "-.'
    Yer fond of me lobster!*/

