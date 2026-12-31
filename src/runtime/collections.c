/* collections.c: array, trail and atlas.
 *
 * Making, growing, copying and freeing collections, the atlas hash table,
 * reading and changing elements of collections of ints (t[i], push, pull,
 * has), and walking through one in repeat x in t. Collections with texts
 * in them use the same table; their own functions are in colltext.c. */

#include "runtime.h"

static const char *kind_name(int kind) {
    kind &= MX_KIND_MASK;
    return kind == MX_ARRAY ? "array" : kind == MX_TRAIL ? "trail"
         : kind == MX_ATLAS ? "atlas" : kind == MX_SHAPE ? "shape" : "text";
}

/* How many places to look at: dead ones included for an atlas. */
int places(MxColl *c) {
    return c->kind == MX_ATLAS ? c->used : c->len;
}

int is_dead(MxColl *c, int i) {
    return c->kind == MX_ATLAS && c->dead[i];
}

/* ---------- making, copying, freeing ---------- */

/* Make sure there is room for at least `need` elements. The size doubles,
 * counted in a long long so it can't wrap around, and stops at INT_MAX. */
void reserve(MxColl *c, int need) {
    if (need <= c->cap) {
        return;
    }
    long long cap = c->cap < 4 ? 4 : c->cap;
    while (cap < need) {
        cap *= 2;
    }
    if (cap > INT_MAX) {
        cap = INT_MAX;
    }
    c->values = checked(realloc(c->values, (size_t)elem_size(c) * (size_t)cap));
    mx_stats.grown++;
    if (c->kind == MX_ATLAS) {
        c->keys = checked(realloc(c->keys, sizeof(long long) * (size_t)cap));
        c->dead = checked(realloc(c->dead, (size_t)cap));
    }
    if (mx_tracing && c->cap > 0) {
        trace_grew(c, cap);
    }
    c->cap = (int)cap;
}

/* A new collection of `len` zeros (len must be 0 for an atlas), or of
 * `len` empty texts (NULL is ""). calloc gives zeros without touching the
 * memory, so a big array is quick to make. kind may have MX_TEXT_VALUES
 * and MX_TEXT_KEYS added. */
MxColl *mx_new(int kind, int len, int line) {
    if (len < 0) {
        runtime_error(line, "an %s can't have a negative size (%d)",
                      kind_name(kind), len);
    }
    MxColl *c = checked(calloc(1, sizeof *c));
    c->kind = kind & MX_KIND_MASK;
    mx_stats.made[c->kind]++;
    if (++mx_stats.alive > mx_stats.peak_alive) {
        mx_stats.peak_alive = mx_stats.alive;
    }
    if (mx_tracing) {
        trace_made(c, c->kind, NULL);
    }
    c->text_values = (kind & MX_TEXT_VALUES) != 0;
    c->text_keys = (kind & MX_TEXT_KEYS) != 0;
    c->elem = KIND_ELEM(kind);
    if (c->kind == MX_TEXT) {
        c->chars = checked(calloc(1, 1));       /* "" */
        return c;
    }
    if (len > 0) {
        c->values = checked(calloc((size_t)len, (size_t)elem_size(c)));
        c->cap = len;
    }
    c->len = len;
    return c;
}

void mx_free(MxColl *c) {
    if (c == NULL) {
        return;
    }
    if (c->kind == MX_SHAPE) {
        shape_free((MxShape *)c);
        return;
    }
    if (c->kind == MX_SCROLL) {
        scroll_close((MxScroll *)c);    /* writes what waits, closes the file */
        return;
    }
    if (c->borrows) {
        c->borrows |= 1;           /* in use: mx_give_back frees it (borrow.c) */
        if (mx_tracing) {
            trace_waits(c);
        }
        return;
    }
    if (mx_tracing) {
        trace_freed(c);
    }
    mx_stats.freed++;
    mx_stats.alive--;
    if (c->text_values || c->text_keys || c->shape) {
        int n = places(c);
        for (int i = 0; i < n; i++) {
            if (is_dead(c, i)) {
                continue;               /* freed when it was pulled */
            }
            if (c->text_values || c->shape) {
                mx_free((MxColl *)c->values[i]);
            }
            if (c->text_keys) {
                mx_free((MxColl *)c->keys[i]);
            }
        }
    }
    free(c->values);
    free(c->keys);
    free(c->dead);
    free(c->slots);
    free(c->chars);
    free(c);
}

/* A text of the collection's own: a copy of t (NULL stays NULL, "" too). */
MxColl *own_text(MxColl *t) {
    return t == NULL ? NULL : text_make(t->chars, t->len);
}

/* ---------- the atlas hash table ---------- */

static unsigned hash(MxColl *c, long long key) {
    if (c->text_keys) {
        /* FNV-1a over the characters; NULL is "". */
        MxColl *t = (MxColl *)key;
        unsigned h = 2166136261u;
        for (int i = 0; t != NULL && i < t->len; i++) {
            h = (h ^ (unsigned char)t->chars[i]) * 16777619u;
        }
        return h;
    }
    unsigned h = (unsigned)(int)key;
    h ^= h >> 16;
    h *= 0x45d9f3bu;
    h ^= h >> 16;
    return h;
}

/* Are two keys the same? Texts are compared by their characters. */
static int same_key(MxColl *c, long long a, long long b) {
    if (!c->text_keys) {
        return (int)a == (int)b;
    }
    MxColl *x = (MxColl *)a, *y = (MxColl *)b;
    int lx = x != NULL ? x->len : 0, ly = y != NULL ? y->len : 0;
    return lx == ly && (lx == 0 || memcmp(x->chars, y->chars, (size_t)lx) == 0);
}

/* Build the hash table again from keys[]: when it gets too full. When no
 * loop is going through the atlas, the dead places are cleared out first.
 * The new table is at most a quarter full, so it takes many more keys
 * before it is rebuilt again. */
static void rebuild(MxColl *c) {
    if (c->walking == 0 && c->used > c->len) {
        int to = 0;
        for (int from = 0; from < c->used; from++) {
            if (!c->dead[from]) {
                c->keys[to] = c->keys[from];
                elem_store(c, to, elem_load(c, from));
                c->dead[to] = 0;
                to++;
            }
        }
        c->used = to;
    }
    int count = 8;
    while (count < c->len * 4) {
        count *= 2;
    }
    free(c->slots);
    c->slots = checked(calloc((size_t)count, sizeof(int)));
    c->slot_count = count;
    c->slot_fill = 0;
    for (int i = 0; i < c->used; i++) {
        if (c->dead[i]) {
            continue;
        }
        unsigned s = hash(c, c->keys[i]) & (unsigned)(count - 1);
        while (c->slots[s] != 0) {
            s = (s + 1) & (unsigned)(count - 1);
        }
        c->slots[s] = i + 1;
        c->slot_fill++;
    }
}

/* The slot that holds key, or -1 if it isn't there. */
int find_slot(MxColl *c, long long key) {
    if (c->slot_count == 0) {
        return -1;
    }
    unsigned mask = (unsigned)(c->slot_count - 1);
    unsigned s = hash(c, key) & mask;
    while (c->slots[s] != 0) {
        int i = c->slots[s] - 1;
        if (i >= 0 && same_key(c, c->keys[i], key)) {
            return (int)s;
        }
        s = (s + 1) & mask;
    }
    return -1;
}

/* The position of key in keys[], or -1 if it isn't there. */
int find_key(MxColl *c, long long key) {
    int s = find_slot(c, key);
    return s < 0 ? -1 : c->slots[s] - 1;
}

/* a[key] = value. The atlas takes over a text key and a text value (they
 * must be its own: copies, or temporary texts nobody else uses). */
void put(MxColl *c, long long key, long long value) {
    int i = find_key(c, key);
    if (i >= 0) {
        if (c->text_keys) {
            mx_free((MxColl *)key);         /* it has this key already */
        }
        if (c->text_values || c->shape) {
            mx_free((MxColl *)c->values[i]);
        }
        elem_store(c, i, value);
        return;
    }
    if (c->len >= MAX_ATLAS_KEYS || c->used == INT_MAX) {
        fatal("an atlas can't hold more than 268435456 keys");
    }
    reserve(c, c->used + 1);
    c->keys[c->used] = key;
    elem_store(c, c->used, value);
    c->dead[c->used] = 0;
    c->used++;
    c->len++;
    if ((long long)(c->slot_fill + 1) * 2 > c->slot_count) {
        rebuild(c);     /* puts the new key in the table too */
        return;
    }
    unsigned mask = (unsigned)(c->slot_count - 1);
    unsigned s = hash(c, key) & mask;
    while (c->slots[s] > 0) {   /* a pulled key's slot (-1) can be reused */
        s = (s + 1) & mask;
    }
    if (c->slots[s] == 0) {
        c->slot_fill++;
    }
    c->slots[s] = c->used;
}

/* ---------- copying ---------- */

/* A copy of src as a collection of `kind`: an array can become a trail
 * and the other way round. With reversed, the elements are in the
 * opposite order. Texts in it are copied too. */
MxColl *mx_copy(MxColl *src, int kind, int reversed) {
    MxColl *c = mx_new(kind, 0, 0);
    c->text_values = src->text_values;
    c->text_keys = c->kind == MX_ATLAS && src->kind == MX_ATLAS && src->text_keys;
    c->shape = src->shape;
    c->elem = src->elem;
    int n = places(src);
    if (kind != MX_ATLAS) {
        reserve(c, src->len);
    }
    if (c->elem != MX_I32 && c->kind != MX_ATLAS && src->kind != MX_ATLAS && !reversed) {
        if (n > 0) {
            memcpy(c->values, src->values, (size_t)elem_size(c) * (size_t)n);
        }
        c->len = n;
        return c;
    }
    for (int k = 0; k < n; k++) {
        int from = reversed ? n - 1 - k : k;
        if (is_dead(src, from)) {
            continue;
        }
        long long value = elem_load(src, from);
        if (src->text_values) {
            value = (long long)own_text((MxColl *)value);
        } else if (src->shape) {
            value = (long long)mx_shape_copy((MxShape *)value);
        }
        if (c->kind == MX_ATLAS) {
            long long key = src->kind == MX_ATLAS ? src->keys[from] : from;
            if (c->text_keys) {
                key = (long long)own_text((MxColl *)key);
            }
            put(c, key, value);
        } else {
            elem_store(c, c->len++, value);
        }
    }
    return c;
}

/* dst = src: dst gets a copy of src's elements but stays the same
 * collection, so every cell that shares it sees the new elements. */
void mx_assign(MxColl *dst, MxColl *src) {
    if (dst == src) {
        return;
    }
    if (dst->shape && dst->walking) {
        fatal("a collection of shapes got a new value while a repeat loop "
              "was going through it");
    }
    MxColl *copy = mx_copy(src, dst->kind, 0);
    /* dst's own elements go: free them as mx_free would, keeping dst. */
    MxColl old = *dst;
    old.chars = NULL;
    old.borrows = 0;
    MxColl *gone = checked(malloc(sizeof *gone));
    *gone = old;
    if (mx_tracing) {
        trace_swap(dst, gone);
    }
    mx_free(gone);
    copy->kind = dst->kind;
    copy->text_values = dst->text_values;   /* src may be an empty [] */
    copy->text_keys = dst->text_keys;
    copy->shape = dst->shape;
    copy->elem = dst->elem;
    copy->walking = dst->walking;   /* loops going through dst go on, */
    copy->borrows = dst->borrows;   /* and whoever borrows it too   */
    *dst = *copy;
    if (mx_tracing) {
        trace_swap(copy, dst);
    }
    free(copy);     /* for mx_stats: copy counted as made, gone as freed */
}

/* The same, for a src nobody else uses (a [...] or a cell's result):
 * free it afterwards. */
void mx_assign_free(MxColl *dst, MxColl *src) {
    mx_assign(dst, src);
    mx_free(src);
}

/* A cell's result or a [...] becomes an array or a trail: they are stored
 * the same way, so only the label changes. */
MxColl *mx_take(MxColl *c, int kind) {
    if ((kind & MX_KIND_MASK) != MX_ATLAS && c->kind != MX_ATLAS) {
        c->kind = kind & MX_KIND_MASK;
    }
    /* An empty [] gets the kind of texts it will hold. */
    if (kind & MX_TEXT_VALUES) {
        c->text_values = 1;
    }
    if (kind & MX_TEXT_KEYS) {
        c->text_keys = 1;
    }
    if (c->cap == 0) {
        c->elem = KIND_ELEM(kind);
    }
    return c;
}

/* ---------- reading and changing ---------- */

int mx_len(MxColl *c) {
    return c->len;
}

void check_index(MxColl *c, int i, int line) {
    if (i < 0 || i >= c->len) {
        if (c->len == 0) {
            runtime_error(line, "index %d is outside the %s (it is empty)",
                          i, kind_name(c->kind));
        }
        runtime_error(line, "index %d is outside the %s (indexes 0 to %d)",
                      i, kind_name(c->kind), c->len - 1);
    }
}

/* c[i]: an element, or for an atlas the value of key i (0 if missing). */
int mx_get(MxColl *c, int i, int line) {
    if (c->kind == MX_ATLAS) {
        int at = find_key(c, i);
        return at < 0 ? 0 : (int)c->values[at];
    }
    check_index(c, i, line);
    return (int)c->values[i];
}

/* c[i] = value. For an atlas this adds the key if it is new. */
void mx_set(MxColl *c, int i, int value, int line) {
    if (c->kind == MX_ATLAS) {
        put(c, i, value);
        return;
    }
    check_index(c, i, line);
    c->values[i] = value;
}

/* push(c, value): add to the end of a trail. Gives the new length. */
int mx_push(MxColl *c, int value) {
    if (c->len == INT_MAX) {
        fatal("a trail can't hold more than 2147483647 elements");
    }
    reserve(c, c->len + 1);
    c->values[c->len++] = value;
    return c->len;
}

/* pull(c): remove the last element of a trail and give it. */
int mx_pull(MxColl *c, int line) {
    if (c->len == 0) {
        runtime_error(line, "can't pull from an empty trail");
    }
    return (int)c->values[--c->len];
}

/* Take the key at place `at` (found in hash slot `slot`) out of an atlas:
 * its place is marked dead, its text key (if any) freed. Its value is
 * left for the caller. */
void remove_key(MxColl *c, int at, int slot) {
    if (c->text_keys) {
        mx_free((MxColl *)c->keys[at]);
        c->keys[at] = 0;
    }
    c->dead[at] = 1;
    c->slots[slot] = -1;
    c->len--;
    if (c->walking == 0 && c->used > 16 && c->used - c->len > c->len) {
        rebuild(c);
    }
}

/* pull(c, key): remove a key from an atlas and give its value (0 if it
 * wasn't there). Its place is marked dead, so the other keys keep theirs
 * and their order. When most places are dead and no loop is going through
 * the atlas, they are cleared out. */
int mx_pull_key(MxColl *c, int key) {
    int s = find_slot(c, key);
    if (s < 0) {
        return 0;
    }
    int at = c->slots[s] - 1;
    int value = (int)c->values[at];
    remove_key(c, at, s);
    return value;
}

/* has(c, x): for an atlas, is x a key? Otherwise, is x one of the values? */
int mx_has(MxColl *c, int x) {
    if (c->kind == MX_ATLAS) {
        return find_key(c, x) >= 0;
    }
    for (int i = 0; i < c->len; i++) {
        if ((int)c->values[i] == x) {
            return 1;
        }
    }
    return 0;
}

/* ---------- repeat x in c ----------
 *
 * The loop calls mx_walk_start, then mx_walk for every round, then
 * mx_walk_end when it is done (also when stop or return leaves it).
 * While a loop is going through an atlas, its dead places are not
 * cleared out, so every key keeps its place and pull in the loop doesn't
 * make it skip keys. */
void mx_walk_start(MxColl *c) {
    c->walking++;
}

void mx_walk_end(MxColl *c) {
    if (c->walking > 0) {
        c->walking--;
    }
}

/* The next element: *pos is the next place to look at (it starts at 0,
 * or at INT_MAX to go backwards). Stores the element (an atlas gives its
 * key) in *item and gives 1, or gives 0 when there are no more. The
 * length is read again every round, so push and pull in the loop are
 * safe. */
int mx_walk(MxColl *c, int *pos, int *item, int reversed) {
    int n = places(c);
    if (!reversed) {
        while (*pos < n && is_dead(c, *pos)) {
            (*pos)++;
        }
        if (*pos >= n) {
            return 0;
        }
        *item = (int)(c->kind == MX_ATLAS ? c->keys[*pos] : c->values[*pos]);
        (*pos)++;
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
        *item = (int)(c->kind == MX_ATLAS ? c->keys[*pos] : c->values[*pos]);
        (*pos)--;
    }
    return 1;
}
