/* runtime.h: the runtime library, the part of every Monorax program that
 * isn't generated.
 *
 * The compiler turns a .mx file into assembly; `monorax` links it with the
 * files in src/runtime/ (built into build/runtime.a): errors.c,
 * collections.c, text.c, textfn.c and io.c. It holds the collections (array, trail, atlas) and text:
 * making them, growing them, finding keys, joining and cutting text,
 * printing, reading input with scan, and the runtime errors that go with
 * them. The generated code calls these functions with the normal
 * x86-64 C calling convention, so they are plain C.
 *
 * Every collection is a MxColl on the heap. A variable holds its address.
 * Elements are nums (32-bit ints).
 *
 *   array  fixed length: values[0..len)
 *   trail  grows and shrinks at the end: values[0..len), room for cap
 *   atlas  key -> value, in the order the keys were added:
 *          keys[i] -> values[i] for i in 0..used), skipping the places
 *          marked dead (pulled keys), plus a hash table (slots) to find
 *          a key's position quickly
 *   text   characters (bytes) chars[0..len), always followed by a '\0';
 *          room for cap characters. A text never changes once made,
 *          except by = (mx_text_set) and repeat c in t, which work on a
 *          variable's own copy.
 */

#ifndef MONORAX_RUNTIME_H
#define MONORAX_RUNTIME_H

#define _GNU_SOURCE         /* memmem */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

/* The same numbers as the compiler's T_ARRAY ... T_TEXT. */
enum { MX_ARRAY = 1, MX_TRAIL = 2, MX_ATLAS = 3, MX_TEXT = 4 };

/* An atlas never removes a key's place right away: pull marks it dead,
 * so the places of the other keys stay where they are (a repeat loop
 * going through the atlas keeps its position). The dead places are
 * cleared out when the hash table is rebuilt and no loop is going
 * through the atlas. */
typedef struct {
    int kind;
    int len;            /* elements (or live keys)                      */
    int cap;            /* room in values (and keys, dead)              */
    int *values;
    int *keys;          /* atlas only                                   */
    unsigned char *dead;/* atlas only: 1 where a key was pulled         */
    int used;           /* atlas only: places in keys[] taken, dead
                         * ones included                                */
    int *slots;         /* atlas only: hash table of position + 1;
                         * 0 = empty, -1 = a pulled key (keep probing);
                         * slot_count is a power of two                 */
    int slot_count;
    int slot_fill;      /* slots that aren't 0                          */
    int walking;        /* repeat loops going through it right now      */
    char *chars;        /* text only: the characters, then a '\0'       */
} MxColl;

/* An atlas holds at most this many keys, so its hash table (four slots
 * per key) still has a size that fits in an int. */
#define MAX_ATLAS_KEYS (1 << 28)

/* ---------- what the generated code calls (and the files share) ---------- */

/* collections.c */
MxColl *mx_new(int kind, int len, int line);
void mx_free(MxColl *c);
MxColl *mx_copy(MxColl *src, int kind, int reversed);
void mx_assign(MxColl *dst, MxColl *src);
void mx_assign_free(MxColl *dst, MxColl *src);
MxColl *mx_take(MxColl *c, int kind);
int mx_len(MxColl *c);
int mx_get(MxColl *c, int i, int line);
void mx_set(MxColl *c, int i, int value, int line);
int mx_push(MxColl *c, int value);
int mx_pull(MxColl *c, int line);
int mx_pull_key(MxColl *c, int key);
int mx_has(MxColl *c, int x);
void mx_walk_start(MxColl *c);
void mx_walk_end(MxColl *c);
int mx_walk(MxColl *c, int *pos, int *item, int reversed);

/* text.c */
MxColl *mx_text_from(const char *s, int n);
void mx_text_add(MxColl *t, const char *s, int n);
void mx_text_add_int(MxColl *t, long long value, int base, int width, int zero_pad, int bits);
void mx_text_add_dec(MxColl *t, double value, int width, int decimals, int zero_pad);
void mx_text_add_text(MxColl *t, MxColl *src, int width, int free_src);
void mx_text_add_coll(MxColl *t, MxColl *c, int flags, int base, int width, int zero_pad);
MxColl *mx_text_copy(MxColl *t);
void mx_text_set(MxColl *dst, MxColl *src);
void mx_text_append(MxColl *t, MxColl *more, int free_more);
MxColl *mx_text_join(MxColl *a, MxColl *b, int free_a, int free_b);
MxColl *mx_text_repeat(MxColl *t, int count, int free_t);
int mx_text_compare(MxColl *a, MxColl *b, int free_a, int free_b);
int mx_text_len(MxColl *t, int free_t);
int mx_text_has(MxColl *t, MxColl *part, int free_t, int free_part);
MxColl *mx_text_at(MxColl *t, int i, int line, int free_t);
MxColl *mx_text_slice(MxColl *t, int a, int b, int which, int free_t);
MxColl *mx_text_rev(MxColl *t, int free_t);
int mx_walk_text(MxColl *t, int *pos, MxColl *c, int reversed);
void mx_text_add_codes(MxColl *dst, MxColl *t, int base, int width, int zero_pad, int free_t);

/* textfn.c */
MxColl *mx_text_upper(MxColl *t, int flags, int line);
MxColl *mx_text_lower(MxColl *t, int flags, int line);
MxColl *mx_text_strip(MxColl *t, int flags, int line);
MxColl *mx_text_lstrip(MxColl *t, int flags, int line);
MxColl *mx_text_rstrip(MxColl *t, int flags, int line);
int mx_text_find(MxColl *t, MxColl *part, int flags, int line);
int mx_text_count(MxColl *t, MxColl *part, int flags, int line);
int mx_text_startswith(MxColl *t, MxColl *part, int flags, int line);
int mx_text_endswith(MxColl *t, MxColl *part, int flags, int line);
MxColl *mx_text_replace(MxColl *t, MxColl *old, MxColl *new_part, int flags, int line);
int mx_text_ord(MxColl *t, int flags, int line);
MxColl *mx_text_chr(int code, int flags, int line);
int mx_text_isdigit(MxColl *t, int flags, int line);
int mx_text_isalpha(MxColl *t, int flags, int line);
int mx_text_isalnum(MxColl *t, int flags, int line);
int mx_text_isspace(MxColl *t, int flags, int line);
int mx_text_isupper(MxColl *t, int flags, int line);
int mx_text_islower(MxColl *t, int flags, int line);
int mx_text_isnum(MxColl *t, int flags, int line);
int mx_text_num(MxColl *t, int flags, int line);
double mx_text_dec(MxColl *t, int flags, int line);

/* io.c */
void mx_print_dec(double value);
double mx_dec_mod(double a, double b);
double mx_dec_pow(double a, double b);
void mx_text_print(MxColl *t, int free_t);
void mx_print(MxColl *c, int reversed, int base, int width, int zero_pad, int free_after);
int mx_scan_text(MxColl *dst, MxColl *prompt, int free_prompt);
int mx_scan_int(void *dst, MxColl *prompt, int free_prompt, int bits);
int mx_scan_dec(double *dst, MxColl *prompt, int free_prompt);

/* ---------- helpers shared by the runtime's files ---------- */

/* errors.c */
__attribute__((noreturn, format(printf, 2, 3)))
void runtime_error(int line, const char *format, ...);
__attribute__((noreturn)) void fatal(const char *message);
void *checked(void *p);

/* collections.c */
int places(MxColl *c);
int is_dead(MxColl *c, int i);

/* text.c */
void text_append(MxColl *t, const char *s, long long n);
MxColl *text_make(const char *s, long long n);
void drop(MxColl *t, int free_it);
void text_add_collection(MxColl *t, MxColl *c, int reversed, int base, int width, int zero_pad);

/* io.c */
int format_dec(char *buf, size_t size, double d);

/* textfn.c */
int parse_int(const char *s, long long len, int bits, long long *out);
int parse_dec(const char *s, long long len, double *out);
int text_index(MxColl *t, MxColl *part, int from);

#endif
