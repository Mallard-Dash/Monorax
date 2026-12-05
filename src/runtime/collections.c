/* collections.c: array, trail and atlas.
 *
 * Making, growing, copying and freeing collections, the atlas hash table,
 * reading and changing elements (t[i], push, pull, has), and walking
 * through one in repeat x in t. */

#include "runtime.h"

static const char *kind_name(int kind) {
    return kind == MX_ARRAY ? "array" : kind == MX_TRAIL ? "trail"
         : kind == MX_ATLAS ? "atlas" : "text";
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
static void reserve(MxColl *c, int need) {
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
    c->values = checked(realloc(c->values, sizeof(int) * (size_t)cap));
    if (c->kind == MX_ATLAS) {
        c->keys = checked(realloc(c->keys, sizeof(int) * (size_t)cap));
        c->dead = checked(realloc(c->dead, (size_t)cap));
    }
    c->cap = (int)cap;
}

/* A new collection of `len` zeros (len must be 0 for an atlas). calloc
 * gives zeros without touching the memory, so a big array is quick to
 * make. */
MxColl *mx_new(int kind, int len, int line) {
    if (len < 0) {
        runtime_error(line, "an %s can't have a negative size (%d)",
                      kind_name(kind), len);
    }
    MxColl *c = checked(calloc(1, sizeof *c));
    c->kind = kind;
    if (kind == MX_TEXT) {
        c->chars = checked(calloc(1, 1));       /* "" */
        return c;
    }
    if (len > 0) {
        c->values = checked(calloc((size_t)len, sizeof(int)));
        c->cap = len;
    }
    c->len = len;
    return c;
}

void mx_free(MxColl *c) {
    if (c == NULL) {
        return;
    }
    free(c->values);
    free(c->keys);
    free(c->dead);
    free(c->slots);
    free(c->chars);
    free(c);
}

/* ---------- the atlas hash table ---------- */

static unsigned hash(int key) {
    unsigned h = (unsigned)key;
    h ^= h >> 16;
    h *= 0x45d9f3bu;
    h ^= h >> 16;
    return h;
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
                c->values[to] = c->values[from];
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
        unsigned s = hash(c->keys[i]) & (unsigned)(count - 1);
        while (c->slots[s] != 0) {
            s = (s + 1) & (unsigned)(count - 1);
        }
        c->slots[s] = i + 1;
        c->slot_fill++;
    }
}

/* The slot that holds key, or -1 if it isn't there. */
static int find_slot(MxColl *c, int key) {
    if (c->slot_count == 0) {
        return -1;
    }
    unsigned mask = (unsigned)(c->slot_count - 1);
    unsigned s = hash(key) & mask;
    while (c->slots[s] != 0) {
        int i = c->slots[s] - 1;
        if (i >= 0 && c->keys[i] == key) {
            return (int)s;
        }
        s = (s + 1) & mask;
    }
    return -1;
}

/* The position of key in keys[], or -1 if it isn't there. */
static int find_key(MxColl *c, int key) {
    int s = find_slot(c, key);
    return s < 0 ? -1 : c->slots[s] - 1;
}

static void put(MxColl *c, int key, int value) {
    int i = find_key(c, key);
    if (i >= 0) {
        c->values[i] = value;
        return;
    }
    if (c->len >= MAX_ATLAS_KEYS || c->used == INT_MAX) {
        fatal("an atlas can't hold more than 268435456 keys");
    }
    reserve(c, c->used + 1);
    c->keys[c->used] = key;
    c->values[c->used] = value;
    c->dead[c->used] = 0;
    c->used++;
    c->len++;
    if ((long long)(c->slot_fill + 1) * 2 > c->slot_count) {
        rebuild(c);     /* puts the new key in the table too */
        return;
    }
    unsigned mask = (unsigned)(c->slot_count - 1);
    unsigned s = hash(key) & mask;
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
 * opposite order. */
MxColl *mx_copy(MxColl *src, int kind, int reversed) {
    MxColl *c = mx_new(kind, 0, 0);
    int n = places(src);
    if (kind != MX_ATLAS) {
        reserve(c, src->len);
    }
    for (int k = 0; k < n; k++) {
        int from = reversed ? n - 1 - k : k;
        if (is_dead(src, from)) {
            continue;
        }
        if (kind == MX_ATLAS) {
            put(c, src->kind == MX_ATLAS ? src->keys[from] : from,
                src->values[from]);
        } else {
            c->values[c->len++] = src->values[from];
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
    MxColl *copy = mx_copy(src, dst->kind, 0);
    free(dst->values);
    free(dst->keys);
    free(dst->dead);
    free(dst->slots);
    copy->kind = dst->kind;
    copy->walking = dst->walking;   /* loops going through dst go on */
    *dst = *copy;
    free(copy);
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
    if (kind != MX_ATLAS && c->kind != MX_ATLAS) {
        c->kind = kind;
    }
    return c;
}

/* ---------- reading and changing ---------- */

int mx_len(MxColl *c) {
    return c->len;
}

static void check_index(MxColl *c, int i, int line) {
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
        return at < 0 ? 0 : c->values[at];
    }
    check_index(c, i, line);
    return c->values[i];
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
    return c->values[--c->len];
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
    int value = c->values[at];
    c->dead[at] = 1;
    c->slots[s] = -1;
    c->len--;
    if (c->walking == 0 && c->used > 16 && c->used - c->len > c->len) {
        rebuild(c);
    }
    return value;
}

/* has(c, x): for an atlas, is x a key? Otherwise, is x one of the values? */
int mx_has(MxColl *c, int x) {
    if (c->kind == MX_ATLAS) {
        return find_key(c, x) >= 0;
    }
    for (int i = 0; i < c->len; i++) {
        if (c->values[i] == x) {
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
        *item = c->kind == MX_ATLAS ? c->keys[*pos] : c->values[*pos];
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
        *item = c->kind == MX_ATLAS ? c->keys[*pos] : c->values[*pos];
        (*pos)--;
    }
    return 1;
}
