/* runtime.h: the runtime library, the part of every Monorax program that
 * isn't generated.
 *
 * The compiler turns a .rax file into assembly; `monorax` links it with the
 * files in src/runtime/ (built into build/runtime.o): errors.c,
 * collections.c, colltext.c, shape.c, borrow.c, scroll.c, menu.c, keys.c,
 * text.c, textfn.c, numbers.c, io.c, args.c, stats.c and trace.c. It holds the collections (array, trail, atlas) and text:
 * making them, growing them, finding keys, joining and cutting text,
 * printing, reading input with scan, and the runtime errors that go with
 * them. The generated code calls these functions with the normal
 * x86-64 C calling convention, so they are plain C.
 *
 * Every collection is a MxColl on the heap. A variable holds its address.
 * Elements are ints (32-bit ints) or texts, each kept in a 64-bit place:
 * an int as it is, a text as the address of a text of the collection's
 * own (NULL is ""). An atlas's keys work the same way. text_values and
 * text_keys say which; they come from the kind given to mx_new (the
 * compiler's type, with MX_TEXT_VALUES / MX_TEXT_KEYS added). Elements of
 * the other number types are packed, each in as many bytes as its type
 * takes: elem says which one (numbers.c: elem_load, elem_store).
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

#include "smallfloat.h"

/* The same numbers as the compiler's T_ARRAY ... T_TEXT and T_SHAPE. */
enum { MX_ARRAY = 1, MX_TRAIL = 2, MX_ATLAS = 3, MX_TEXT = 4, MX_SHAPE = 10,
       MX_SCROLL = 11 };

/* Added to a kind: the elements (an atlas's values) are texts, and an
 * atlas's keys are texts. The same numbers as the compiler's TEXT_VALUES
 * and TEXT_KEYS. */
enum { MX_TEXT_VALUES = 0x100, MX_TEXT_KEYS = 0x200, MX_KIND_MASK = 0xff };

/* What the elements (an atlas's values) are when they are numbers: added to
 * a kind as MX_ELEM(...). The same numbers as the compiler's element codes
 * (NUMBERS in compiler/numbers.c). */
enum { MX_I32, MX_I8, MX_I16, MX_I64, MX_U8, MX_U16, MX_U32, MX_U64,
       MX_F8, MX_F16, MX_F32, MX_F64,
       MX_ENUM = 16 };          /* and up: enum number elem - MX_ENUM     */
#define KIND_ELEM(kind) ((kind) >> 12 & 0x7f)

/* A shape (shape.c): a value with named fields. The compiler writes a
 * MxShapeInfo for every shape of the program (gen_shape_data in
 * gen_shape.c), so this layout must stay as it is there. Each field is
 * kept in a 64-bit place: an int (sign-extended), an i64, a float's 64
 * bits, or the address of a text, collection or shape of the shape's own
 * (never NULL). */
typedef struct MxShapeInfo MxShapeInfo;

enum { MX_FIELD_NUM, MX_FIELD_NUM64, MX_FIELD_DEC, MX_FIELD_TEXT,
       MX_FIELD_COLL, MX_FIELD_SHAPE };

typedef struct {
    const char *name;
    int kind;                   /* MX_FIELD_NUM ...                      */
    int bits;                   /* a number: its width code (1 for a flag,
                                 * see smallfloat.h)                     */
    int coll_kind;              /* a collection: its kind for mx_new     */
    int enum_id;                /* an enum: its number + 1, else 0       */
    const MxShapeInfo *shape;   /* a shape: its info; a collection of
                                 * shapes: theirs; else NULL             */
    long long start;            /* a number: its start value (a float's
                                 * bits); a text: its characters or NULL */
    int start_len;              /* a text: how many characters           */
    int unused2;
} MxField;

struct MxShapeInfo {
    const char *name;
    int count;
    int unused;
    const MxField *fields;
};

/* The same first field (kind) as a MxColl, so mx_free can tell them apart.
 * The generated code reads field k at offset 16 + 8 * k. */
typedef struct {
    int kind;                   /* MX_SHAPE */
    int borrows;                /* see borrow.c */
    const MxShapeInfo *info;
    long long f[];
} MxShape;

/* An atlas never removes a key's place right away: pull marks it dead,
 * so the places of the other keys stay where they are (a repeat loop
 * going through the atlas keeps its position). The dead places are
 * cleared out when the hash table is rebuilt and no loop is going
 * through the atlas. */
typedef struct {
    int kind;
    int len;            /* elements (or live keys)                      */
    int cap;            /* room in values (and keys, dead)              */
    long long *values;  /* an int, or a text (MxColl *) for text_values;
                         * packed when elem isn't MX_I32 (elem_load ...)   */
    long long *keys;    /* atlas only: an int, or a text for text_keys    */
    int text_values;    /* the elements (values) are texts               */
    int text_keys;      /* an atlas's keys are texts                     */
    int elem;           /* numbers: which type they are, MX_I32 ...      */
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
    const MxShapeInfo *shape;   /* array, trail, atlas: the elements (an
                                 * atlas's values) are shapes of this kind,
                                 * kept as their addresses; else NULL    */
    int borrows;        /* see borrow.c                                 */
} MxColl;

/* An atlas holds at most this many keys, so its hash table (four slots
 * per key) still has a size that fits in an int. */
#define MAX_ATLAS_KEYS (1 << 28)

/* ---------- what the generated code calls (and the files share) ---------- */

/* collections.c */
MxColl *mx_new(int kind, int len, int line);
void mx_free(MxColl *c);

/* borrow.c */
MxColl *mx_borrow(MxColl *c);
void mx_give_back(MxColl *c);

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

/* colltext.c: the same for collections with texts in them. A key or
 * value is passed as a long long: an int, or a text's address. */
long long mx_get_any(MxColl *c, long long key, int free_key, int line);
void mx_set_any(MxColl *c, long long key, long long value, int flags, int line);
int mx_push_any(MxColl *c, long long value, int value_is_temp);
long long mx_pull_any(MxColl *c, int line);
long long mx_pull_key_any(MxColl *c, long long key, int free_key);
int mx_has_any(MxColl *c, long long x, int free_x);
int mx_walk_any(MxColl *c, int *pos, MxColl *item, int reversed);
MxColl *mx_text_split(MxColl *t, MxColl *sep, int flags, int line);
MxColl *mx_text_joined(MxColl *list, MxColl *sep, int flags, int line);

/* shape.c */
MxShape *mx_shape_new(const MxShapeInfo *info);
MxShape *mx_shape_copy(MxShape *s);
void mx_shape_assign(MxShape *dst, MxShape *src);
void mx_shape_assign_free(MxShape *dst, MxShape *src);
void mx_shape_put(MxShape *s, int k, long long value, int temp);
int mx_shape_equal(MxShape *a, MxShape *b, int flags);
void mx_print_shape(MxShape *s, int free_s);
void mx_text_add_shape(MxColl *t, MxShape *s, int free_s);
MxColl *mx_shapes_of(MxColl *c, const MxShapeInfo *info);
long long *mx_place(MxColl *c, long long key, int free_key, int line);
int mx_walk_shape(MxColl *c, int *pos, MxShape **item, int reversed);
void shape_free(MxShape *s);
int same_shape(MxShape *a, MxShape *b);
void text_add_shape(MxColl *t, MxShape *s);

/* scroll.c: files. A MxScroll starts with its kind (MX_SCROLL), like a
 * MxColl, so mx_free can close it. */
typedef struct MxScroll MxScroll;
MxScroll *mx_scroll_open(MxColl *path, int free_path, int line);
int mx_scroll_found(MxColl *path, int free_path, int line);
int mx_scroll_push(MxScroll *s, MxColl *t, int free_t, int line);
MxColl *mx_scroll_pull(MxScroll *s, int line);
int mx_scroll_has(MxScroll *s, int line);
int mx_scroll_save(MxScroll *s, int line);
int mx_scroll_wipe(MxScroll *s, int line);
int mx_scroll_walk(MxScroll *s, MxColl *item, int line);
void scroll_close(MxScroll *s);
void mx_scroll_rescue(void);

/* menu.c */
int mx_menu(MxColl *options, int free_options, int line);

/* keys.c (called from lib/keys.rax through extern cells) */
const char *mx_key_read(int wait);
int mx_keys_stop(void);

/* text.c */
MxColl *mx_text_from(const char *s, int n);
const char *mx_text_chars(MxColl *t);
MxColl *mx_text_from_c(const char *s);
void mx_text_add(MxColl *t, const char *s, int n);
void mx_text_add_int(MxColl *t, long long value, int base, int width, int zero_pad, int bits);
void mx_text_add_dec(MxColl *t, double value, int width, int decimals, int zero_pad,
                     int bits);
void mx_text_add_text(MxColl *t, MxColl *src, int width, int free_src);
void mx_text_add_coll(MxColl *t, MxColl *c, int flags, int base, int width, int zero_pad);
MxColl *mx_text_copy(MxColl *t);
void mx_text_set(MxColl *dst, MxColl *src);
void mx_text_append(MxColl *t, MxColl *more, int free_more);
MxColl *mx_text_join(MxColl *a, MxColl *b, int free_a, int free_b);
MxColl *mx_text_repeat(MxColl *t, int count, int free_t);
int mx_text_compare(MxColl *a, MxColl *b, int free_a, int free_b);

/* route on a text: the values of its arms, as the compiler writes them
 * (gen_route.c), and where t is among them, or -1. */
typedef struct {
    const char *chars;
    long long len;
} MxRouteText;
int mx_route_text(MxColl *t, const MxRouteText *values, int count, int free_t);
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
int mx_text_i8(MxColl *t, int flags, int line);
int mx_text_i16(MxColl *t, int flags, int line);
int mx_text_i32(MxColl *t, int flags, int line);
long long mx_text_i64(MxColl *t, int flags, int line);
double mx_text_f64(MxColl *t, int flags, int line);

int mx_text_u8(MxColl *t, int flags, int line);
int mx_text_u16(MxColl *t, int flags, int line);
long long mx_text_u32(MxColl *t, int flags, int line);
unsigned long long mx_text_u64(MxColl *t, int flags, int line);
double mx_text_f8(MxColl *t, int flags, int line);
double mx_text_f16(MxColl *t, int flags, int line);
double mx_text_f32(MxColl *t, int flags, int line);

/* numbers.c */
double mx_round_dec(double v, int bits, int line);
unsigned long long mx_dec_to_u64(double d, int line);
int mx_walk_number(MxColl *c, int *pos, long long *item, int reversed);

/* io.c */
void mx_print_dec(double value, int bits);
double mx_dec_mod(double a, double b);
double mx_dec_pow(double a, double b);
void mx_text_print(MxColl *t, int free_t);
void mx_emit_end(void);
void mx_print(MxColl *c, int reversed, int base, int width, int zero_pad, int free_after);
int mx_scan_text(MxColl *dst, MxColl *prompt, int free_prompt);
int mx_scan_int(void *dst, MxColl *prompt, int free_prompt, int bits);
int mx_scan_dec(double *dst, MxColl *prompt, int free_prompt, int bits);

/* ---------- helpers shared by the runtime's files ---------- */

/* errors.c */
__attribute__((noreturn, format(printf, 2, 3)))
void runtime_error(int line, const char *format, ...);
__attribute__((noreturn)) void fatal(const char *message);
void *checked(void *p);

/* borrow.c */
MxShape *own_pulled(MxShape *s);

/* collections.c */
int places(MxColl *c);
int is_dead(MxColl *c, int i);
void reserve(MxColl *c, int need);
int find_key(MxColl *c, long long key);
void put(MxColl *c, long long key, long long value);
void check_index(MxColl *c, int i, int line);
void remove_key(MxColl *c, int at, int slot);
int find_slot(MxColl *c, long long key);
MxColl *own_text(MxColl *t);

/* text.c */
void text_append(MxColl *t, const char *s, long long n);
MxColl *text_make(const char *s, long long n);
void drop(MxColl *t, int free_it);
void text_add_collection(MxColl *t, MxColl *c, int reversed, int base, int width, int zero_pad);

/* numbers.c */
extern const char *const *const *mx_enums;
const char *number_name(int bits);
MxColl *mx_enum_text(int id, int value);
int elem_size(const MxColl *c);
int elem_bits(const MxColl *c);
int elem_is_dec(const MxColl *c);
long long elem_load(const MxColl *c, int i);
void elem_store(MxColl *c, int i, long long x);
int same_number(const MxColl *c, long long a, long long b);

/* io.c */
int format_dec(char *buf, size_t size, double d, int bits);

/* textfn.c */
int parse_int(const char *s, long long len, int bits, long long *out);
int int_in_8_bytes(int bits);
int parse_dec(const char *s, long long len, double *out);

/* args.c: a program's command-line options (its Args { ... } block). The
 * compiler writes these tables (gen_args_data in gen_program.c), so their
 * layout must stay as it is here. */
typedef struct {
    const char *short_name;     /* "l" for -l, or ""                     */
    const char *long_name;      /* "loud" for --loud, or ""              */
    const char *help;           /* its line in the cheat sheet           */
    void *place;                /* its variable's 8 bytes                */
    int kind;                   /* 0 flag, 1 int, 2 float, 3 text          */
    int bits;                   /* a number: its width code               */
} MxOption;

typedef struct {
    const char *about;          /* the description, or ""                */
    const char *rest_name;      /* the trail for the other arguments ... */
    const char *rest_help;      /* ... what they are, or ""              */
    MxColl **rest;              /* ... and where it is, or NULL          */
    void (*end)(void);          /* frees the orbits before an early exit */
    int count;
    int unused;
    const MxOption *options;
} MxArgs;

void mx_args(int argc, char **argv, const MxArgs *args);
int text_index(MxColl *t, MxColl *part, int from);

/* stats.c: what the program did, for monorax --stats (see stats.c). */
typedef struct {
    long long made[MX_SHAPE + 1];   /* by kind: [MX_ARRAY] ... [MX_SHAPE] */
    long long freed;
    long long alive;                /* made and not freed yet             */
    long long peak_alive;           /* the most alive at one time         */
    long long grown;                /* times a collection or text grew    */
} MxStats;
extern MxStats mx_stats;

/* trace.c: @memory trace. Only call these when mx_tracing is set. */
extern int mx_tracing;
extern int mx_trace_line;
extern const char *mx_trace_cell;
void trace_made(void *at, int kind, const char *name);
void trace_freed(void *at);
void trace_waits(void *at);
void trace_grew(void *at, long long room);
void trace_swap(void *a, void *b);
void trace_pause(void);
void mx_trace_go_on(void);

#endif
