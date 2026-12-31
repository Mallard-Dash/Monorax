/* shape.c: shapes, values with named fields.
 *
 * A shape is a MxShape on the heap: its MxShapeInfo (written by the
 * compiler: the shape's name and fields), then one 64-bit place per field.
 * A number field holds the number; a text, collection or shape field
 * holds the address of one of the shape's own, never NULL, so the
 * generated code can use a field like a variable (see where() in
 * gen_util.c). Making, copying (deep: texts, collections and shapes in it
 * too), assigning (=), freeing, comparing (==) and showing shapes
 * (print, ${...}), and the collections that hold shapes: their elements
 * are shapes of their own, kept as addresses (MxColl.shape says which
 * kind). */

#include "runtime.h"

static void count_made(MxShape *s) {
    mx_stats.made[MX_SHAPE]++;
    if (++mx_stats.alive > mx_stats.peak_alive) {
        mx_stats.peak_alive = mx_stats.alive;
    }
    if (mx_tracing) {
        trace_made(s, MX_SHAPE, s->info->name);
    }
}

/* ---------- making, copying, freeing ---------- */

/* A new empty collection of a field's kind (a collection of shapes knows
 * which). */
static MxColl *new_collection(int kind, const MxShapeInfo *shape) {
    MxColl *c = mx_new(kind, 0, 0);
    c->shape = shape;
    return c;
}

/* A field's start value. */
static long long field_start(const MxField *f) {
    switch (f->kind) {
    case MX_FIELD_TEXT: {
        const char *chars = (const char *)f->start;
        return (long long)text_make(chars != NULL ? chars : "", f->start_len);
    }
    case MX_FIELD_COLL:
        return (long long)new_collection(f->coll_kind, f->shape);
    case MX_FIELD_SHAPE:
        return (long long)mx_shape_new(f->shape);
    default:
        return f->start;
    }
}

/* Enemy e, or Enemy(...) before its fields are set: every field at its
 * start value. */
MxShape *mx_shape_new(const MxShapeInfo *info) {
    MxShape *s = checked(malloc(sizeof *s + sizeof(long long) * (size_t)info->count));
    s->kind = MX_SHAPE;
    s->borrows = 0;
    s->info = info;
    count_made(s);
    for (int k = 0; k < info->count; k++) {
        s->f[k] = field_start(&info->fields[k]);
    }
    return s;
}

static long long copy_field(const MxField *f, long long v) {
    switch (f->kind) {
    case MX_FIELD_TEXT:
        return (long long)mx_text_copy((MxColl *)v);
    case MX_FIELD_COLL:
        return (long long)mx_copy((MxColl *)v, ((MxColl *)v)->kind, 0);
    case MX_FIELD_SHAPE:
        return (long long)mx_shape_copy((MxShape *)v);
    default:
        return v;
    }
}

/* A copy of s with copies of everything in it. */
MxShape *mx_shape_copy(MxShape *s) {
    const MxShapeInfo *info = s->info;
    MxShape *c = checked(malloc(sizeof *c + sizeof(long long) * (size_t)info->count));
    c->kind = MX_SHAPE;
    c->borrows = 0;
    c->info = info;
    count_made(c);
    for (int k = 0; k < info->count; k++) {
        c->f[k] = copy_field(&info->fields[k], s->f[k]);
    }
    return c;
}

/* mx_free of a shape: its texts, collections and shapes, then itself. */
void shape_free(MxShape *s) {
    if (s->borrows) {
        s->borrows |= 1;           /* in use: mx_give_back frees it (borrow.c) */
        if (mx_tracing) {
            trace_waits(s);
        }
        return;
    }
    if (mx_tracing) {
        trace_freed(s);
    }
    mx_stats.freed++;
    mx_stats.alive--;
    const MxShapeInfo *info = s->info;
    for (int k = 0; k < info->count; k++) {
        int kind = info->fields[k].kind;
        if (kind == MX_FIELD_TEXT || kind == MX_FIELD_COLL || kind == MX_FIELD_SHAPE) {
            mx_free((MxColl *)s->f[k]);
        }
    }
    free(s);
}

/* dst takes over what src holds, and src is used up. dst's texts,
 * collections and shapes stay the same objects (only what is in them
 * changes), so whoever shares one of them (a cell it was passed to, a
 * repeat going through it) still has the right one. */
static void shape_move(MxShape *dst, MxShape *src) {
    const MxShapeInfo *info = dst->info;
    for (int k = 0; k < info->count; k++) {
        long long v = src->f[k];
        switch (info->fields[k].kind) {
        case MX_FIELD_TEXT:
            mx_text_set((MxColl *)dst->f[k], (MxColl *)v);
            break;
        case MX_FIELD_COLL:
            mx_assign_free((MxColl *)dst->f[k], (MxColl *)v);
            break;
        case MX_FIELD_SHAPE:
            shape_move((MxShape *)dst->f[k], (MxShape *)v);
            break;
        default:
            dst->f[k] = v;
        }
    }
    if (mx_tracing) {
        trace_swap(dst, src);       /* dst is the new one now ...  */
        trace_freed(src);           /* ... and the old one is gone */
    }
    mx_stats.freed++;
    mx_stats.alive--;
    free(src);
}

/* dst = src. src is copied first, so e = e.next (a part of dst) works. */
void mx_shape_assign(MxShape *dst, MxShape *src) {
    if (dst != src) {
        shape_move(dst, mx_shape_copy(src));
    }
}

/* The same, for a src nobody else has (a cell's result, Enemy(...)). */
void mx_shape_assign_free(MxShape *dst, MxShape *src) {
    shape_move(dst, src);
}

/* Field k of a shape being made (Enemy(x: 1, ...)) gets a value: a
 * number, or a text, collection or shape that is copied unless it is
 * temporary (then the shape takes it over). */
void mx_shape_put(MxShape *s, int k, long long value, int temp) {
    switch (s->info->fields[k].kind) {
    case MX_FIELD_TEXT:
        mx_text_set((MxColl *)s->f[k], temp ? (MxColl *)value
                                            : mx_text_copy((MxColl *)value));
        break;
    case MX_FIELD_COLL:
        if (temp) {
            mx_assign_free((MxColl *)s->f[k], (MxColl *)value);
        } else {
            mx_assign((MxColl *)s->f[k], (MxColl *)value);
        }
        break;
    case MX_FIELD_SHAPE:
        if (temp) {
            mx_shape_assign_free((MxShape *)s->f[k], (MxShape *)value);
        } else {
            mx_shape_assign((MxShape *)s->f[k], (MxShape *)value);
        }
        break;
    default:
        s->f[k] = value;
    }
}

/* ---------- comparing ---------- */

static int same_text(MxColl *a, MxColl *b) {
    int la = a != NULL ? a->len : 0, lb = b != NULL ? b->len : 0;
    return la == lb && (la == 0 || memcmp(a->chars, b->chars, (size_t)la) == 0);
}

/* Two keys of atlases of the same kind. */
static int same_key(long long a, long long b, int is_text) {
    return is_text ? same_text((MxColl *)a, (MxColl *)b) : (int)a == (int)b;
}

/* Element x of a and element y of b, collections of the same kind. */
static int same_element(MxColl *a, int x, MxColl *b, int y) {
    long long p = elem_load(a, x), q = elem_load(b, y);
    if (a->shape != NULL) {
        return same_shape((MxShape *)p, (MxShape *)q);
    }
    if (a->text_values) {
        return same_text((MxColl *)p, (MxColl *)q);
    }
    return same_number(a, p, q);
}

/* The next live place of c from *at on, or -1. */
static int next_live(MxColl *c, int *at) {
    int n = places(c);
    while (*at < n && is_dead(c, *at)) {
        (*at)++;
    }
    return *at < n ? (*at)++ : -1;
}

/* The same elements in the same order (an atlas: the same keys too). */
static int same_collection(MxColl *a, MxColl *b) {
    if (a->len != b->len) {
        return 0;
    }
    int pa = 0, pb = 0;
    for (int i = 0; i < a->len; i++) {
        int x = next_live(a, &pa), y = next_live(b, &pb);
        if (a->kind == MX_ATLAS &&
            !same_key(a->keys[x], b->keys[y], a->text_keys)) {
            return 0;
        }
        if (!same_element(a, x, b, y)) {
            return 0;
        }
    }
    return 1;
}

/* Every field the same (texts by their characters, collections element
 * by element). */
int same_shape(MxShape *a, MxShape *b) {
    const MxShapeInfo *info = a->info;
    for (int k = 0; k < info->count; k++) {
        long long x = a->f[k], y = b->f[k];
        int same;
        switch (info->fields[k].kind) {
        case MX_FIELD_NUM:
            same = (int)x == (int)y;
            break;
        case MX_FIELD_DEC: {
            double dx, dy;
            memcpy(&dx, &x, sizeof dx);
            memcpy(&dy, &y, sizeof dy);
            same = dx == dy;
            break;
        }
        case MX_FIELD_TEXT:
            same = same_text((MxColl *)x, (MxColl *)y);
            break;
        case MX_FIELD_COLL:
            same = same_collection((MxColl *)x, (MxColl *)y);
            break;
        case MX_FIELD_SHAPE:
            same = same_shape((MxShape *)x, (MxShape *)y);
            break;
        default:
            same = x == y;
        }
        if (!same) {
            return 0;
        }
    }
    return 1;
}

/* a == b. flags: 1 = free a afterwards, 2 = free b (temporary shapes). */
int mx_shape_equal(MxShape *a, MxShape *b, int flags) {
    int same = same_shape(a, b);
    if (flags & 1) {
        mx_free((MxColl *)a);
    }
    if (flags & 2) {
        mx_free((MxColl *)b);
    }
    return same;
}

/* ---------- showing ---------- */

/* Enemy(x: 3, name: "drone", path: [1, 2], pos: Point(x: 0, y: 0)) */
void text_add_shape(MxColl *t, MxShape *s) {
    const MxShapeInfo *info = s->info;
    text_append(t, info->name, (long long)strlen(info->name));
    text_append(t, "(", 1);
    for (int k = 0; k < info->count; k++) {
        const MxField *f = &info->fields[k];
        long long v = s->f[k];
        if (k > 0) {
            text_append(t, ", ", 2);
        }
        text_append(t, f->name, (long long)strlen(f->name));
        text_append(t, ": ", 2);
        char digits[400];
        int n = 0;
        switch (f->kind) {
        case MX_FIELD_NUM:
            if (f->enum_id > 0) {
                const char *name = mx_enums[f->enum_id - 1][v];
                text_append(t, name, (long long)strlen(name));
                break;
            }
            n = snprintf(digits, sizeof digits, "%d", (int)v);
            break;
        case MX_FIELD_NUM64:
            n = snprintf(digits, sizeof digits, f->bits == -64 ? "%llu" : "%lld", v);
            break;
        case MX_FIELD_DEC: {
            double d;
            memcpy(&d, &v, sizeof d);
            n = format_dec(digits, sizeof digits, d, f->bits);
            break;
        }
        case MX_FIELD_TEXT:
            text_append(t, "\"", 1);
            text_append(t, ((MxColl *)v)->chars, ((MxColl *)v)->len);
            text_append(t, "\"", 1);
            break;
        case MX_FIELD_COLL:
            text_add_collection(t, (MxColl *)v, 0, 10, 0, 0);
            break;
        default:
            text_add_shape(t, (MxShape *)v);
        }
        if (n > 0) {
            text_append(t, digits, n < (int)sizeof digits ? n : (int)sizeof digits - 1);
        }
    }
    text_append(t, ")", 1);
}

/* print(e), without the line break (the generated code adds it). */
void mx_print_shape(MxShape *s, int free_s) {
    if (mx_tracing) {
        trace_pause();
    }
    MxColl *t = mx_new(MX_TEXT, 0, 0);
    text_add_shape(t, s);
    fwrite(t->chars, 1, (size_t)t->len, stdout);
    mx_free(t);
    if (free_s) {
        mx_free((MxColl *)s);
    }
}

/* "${e}" */
void mx_text_add_shape(MxColl *t, MxShape *s, int free_s) {
    text_add_shape(t, s);
    if (free_s) {
        mx_free((MxColl *)s);
    }
}

/* ---------- collections of shapes ---------- */

/* A collection just made (by mx_new) holds shapes of this kind. An
 * array a[10] gets 10 shapes at their start values. */
MxColl *mx_shapes_of(MxColl *c, const MxShapeInfo *info) {
    c->shape = info;
    for (int i = 0; i < c->len; i++) {
        if (c->values[i] == 0) {
            c->values[i] = (long long)mx_shape_new(info);
        }
    }
    return c;
}

/* Where element c[key] is kept, for t[i].x and the like (the generated
 * code reads or changes the shape at this address right away). A key an
 * atlas doesn't have yet is added, with a shape at its start values, as
 * a missing key reads 0 or "" elsewhere. free_key: the key is a
 * temporary text. */
long long *mx_place(MxColl *c, long long key, int free_key, int line) {
    if (c->kind != MX_ATLAS) {
        check_index(c, (int)key, line);
        return &c->values[(int)key];
    }
    int at = find_key(c, key);
    if (at < 0) {
        long long k = key;
        if (c->text_keys && !free_key) {
            k = (long long)own_text((MxColl *)key);
        }
        put(c, k, (long long)mx_shape_new(c->shape));
        return &c->values[find_key(c, key)];
    }
    if (free_key && c->text_keys) {
        mx_free((MxColl *)key);
    }
    return &c->values[at];
}

/* repeat e in t, for a collection of shapes: e is the element itself
 * (the loop shares it), so changing e.x changes the shape in t. Like
 * mx_walk, with the shape's address in *item. */
int mx_walk_shape(MxColl *c, int *pos, MxShape **item, int reversed) {
    int n = places(c);
    if (!reversed) {
        while (*pos < n && is_dead(c, *pos)) {
            (*pos)++;
        }
        if (*pos >= n) {
            return 0;
        }
        *item = (MxShape *)c->values[(*pos)++];
    } else {
        if (*pos >= n) {
            *pos = n - 1;
        }
        while (*pos >= 0 && is_dead(c, *pos)) {
            (*pos)--;
        }
        if (*pos < 0) {
            return 0;
        }
        *item = (MxShape *)c->values[(*pos)--];
    }
    return 1;
}
