/* colltext.c: collections with texts in them, or numbers other than i32s.
 *
 * trail(text), array(text) and atlases with text keys or text values use
 * the same MxColl as collections of ints (see collections.c), with each
 * text kept as the address of a text of the collection's own (NULL is "").
 * The generated code calls these functions for them instead of mx_get,
 * mx_set ...: a key or value travels as a long long, an int or a text's
 * address. A collection of another number type (trail(u8), atlas(text: f64))
 * uses them too: its numbers travel as elem_load and elem_store (numbers.c) have them.
 * Also split(t, sep) and join(list, sep).
 *
 * Who owns what:
 * - A text going in is copied, unless it is temporary (the result of
 *   upper(t), "${...}", a cell ...): then the collection takes it over.
 *   flags say which (1: the key, 2: the value).
 * - A text coming out (t[i], pull) is always a new text for the caller,
 *   never one the collection keeps, so changing or freeing it is safe. */

#include "runtime.h"

/* A value as the collection keeps it: an int, or a text of its own. */
static long long take(int is_text, long long x, int is_temp) {
    if (!is_text) {
        return (int)x;
    }
    return is_temp ? x : (long long)own_text((MxColl *)x);
}

/* An element (an atlas's value) as c keeps it: also a shape of its own,
 * for a collection of shapes. */
static long long take_value(MxColl *c, long long x, int is_temp) {
    if (c->shape) {
        return is_temp ? x : (long long)mx_shape_copy((MxShape *)x);
    }
    if (c->elem != MX_I32) {
        return x;
    }
    return take(c->text_values, x, is_temp);
}

/* pull would free a shape a repeat loop may be using (as its variable). */
static void check_not_walked(MxColl *c, int line) {
    if (c->shape && c->walking) {
        runtime_error(line, "can't pull from a collection of shapes while a "
                      "repeat loop goes through it");
    }
}

/* A value as the caller gets it: a number, or a new text (never NULL). */
static long long hand_out(int is_text, long long x) {
    if (!is_text) {
        return x;
    }
    MxColl *t = (MxColl *)x;
    return (long long)(t != NULL ? own_text(t) : text_make("", 0));
}

/* An empty value: 0, or "" for texts. What a missing key reads as. */
static long long nothing(int is_text) {
    return is_text ? (long long)text_make("", 0) : 0;
}

static void drop_key(MxColl *c, long long key, int free_key) {
    if (free_key && c->text_keys) {
        mx_free((MxColl *)key);
    }
}

/* c[key]: an element, or for an atlas the value of key ("" or 0 if it
 * isn't there). */
long long mx_get_any(MxColl *c, long long key, int free_key, int line) {
    long long result;
    if (c->kind == MX_ATLAS) {
        int at = find_key(c, key);
        result = at < 0 ? nothing(c->text_values)
                        : hand_out(c->text_values, elem_load(c, at));
    } else {
        check_index(c, (int)key, line);
        result = hand_out(c->text_values, elem_load(c, (int)key));
    }
    drop_key(c, key, free_key);
    return result;
}

/* c[key] = value. flags: 1 = the key is temporary, 2 = the value is. */
void mx_set_any(MxColl *c, long long key, long long value, int flags, int line) {
    if (c->kind == MX_ATLAS) {
        long long k = take(c->text_keys, key, flags & 1);
        put(c, k, take_value(c, value, flags & 2));
        return;
    }
    check_index(c, (int)key, line);
    long long v = take_value(c, value, flags & 2);
    if (c->text_values || c->shape) {
        mx_free((MxColl *)c->values[(int)key]);
    }
    elem_store(c, (int)key, v);
}

/* push(c, value): gives the new length. */
int mx_push_any(MxColl *c, long long value, int value_is_temp) {
    if (c->len == INT_MAX) {
        fatal("a trail can't hold more than 2147483647 elements");
    }
    reserve(c, c->len + 1);
    elem_store(c, c->len, take_value(c, value, value_is_temp));
    c->len++;
    return c->len;
}

/* pull(c): the last element of a trail, which the caller now owns. */
long long mx_pull_any(MxColl *c, int line) {
    if (c->len == 0) {
        runtime_error(line, "can't pull from an empty trail");
    }
    check_not_walked(c, line);
    long long v = elem_load(c, --c->len);
    if (c->shape) {
        return (long long)own_pulled((MxShape *)v);
    }
    if (!c->text_values) {
        return v;
    }
    return v != 0 ? v : (long long)text_make("", 0);
}

/* pull(a, key): remove a key and give its value ("" or 0 if it wasn't
 * there). */
long long mx_pull_key_any(MxColl *c, long long key, int free_key) {
    int s = find_slot(c, key);
    long long result;
    if (s < 0) {
        result = c->shape ? (long long)mx_shape_new(c->shape) : nothing(c->text_values);
    } else {
        int at = c->slots[s] - 1;
        long long v = elem_load(c, at);
        elem_store(c, at, 0);
        remove_key(c, at, s);
        result = c->shape ? (long long)own_pulled((MxShape *)v)
                 : !c->text_values ? v
                 : v != 0 ? v : (long long)text_make("", 0);
    }
    drop_key(c, key, free_key);
    return result;
}

static int same_text(MxColl *a, MxColl *b) {
    int la = a != NULL ? a->len : 0, lb = b != NULL ? b->len : 0;
    return la == lb && (la == 0 || memcmp(a->chars, b->chars, (size_t)la) == 0);
}

/* has(c, x): for an atlas, is x a key? Otherwise, is x one of the values? */
int mx_has_any(MxColl *c, long long x, int free_x) {
    int found = 0;
    int x_is_text;
    if (c->kind == MX_ATLAS) {
        found = find_key(c, x) >= 0;
        x_is_text = c->text_keys;
    } else {
        x_is_text = c->text_values;
        for (int i = 0; i < c->len && !found; i++) {
            found = c->shape ? same_shape((MxShape *)c->values[i], (MxShape *)x)
                  : x_is_text ? same_text((MxColl *)c->values[i], (MxColl *)x)
                  : same_number(c, elem_load(c, i), x);
        }
        x_is_text |= c->shape != NULL;      /* a temporary shape is freed too */
    }
    if (free_x && x_is_text) {
        mx_free((MxColl *)x);
    }
    return found;
}

/* repeat x in c, when x is a text (an element of a trail(text), or a key
 * of an atlas with text keys): like mx_walk, but puts a copy of the next
 * one in the loop's own text, item. */
int mx_walk_any(MxColl *c, int *pos, MxColl *item, int reversed) {
    int n = places(c);
    int at;
    if (!reversed) {
        while (*pos < n && is_dead(c, *pos)) {
            (*pos)++;
        }
        if (*pos >= n) {
            return 0;
        }
        at = (*pos)++;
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
        at = (*pos)--;
    }
    long long x = c->kind == MX_ATLAS ? c->keys[at] : c->values[at];
    mx_text_set(item, (MxColl *)hand_out(1, x));
    return 1;
}

/* ---------- split and join ---------- */

/* split(t, sep): the pieces of t between the seps, as a trail(text), like
 * Python's t.split(sep): "a,,b" gives ["a", "", "b"], "" gives [""].
 * flags: 1 = free t afterwards, 2 = free sep. */
MxColl *mx_text_split(MxColl *t, MxColl *sep, int flags, int line) {
    if (sep->len == 0) {
        runtime_error(line, "split needs a separator that isn't empty");
    }
    MxColl *list = mx_new(MX_TRAIL | MX_TEXT_VALUES, 0, line);
    int from = 0;
    while (1) {
        int at = text_index(t, sep, from);
        int end = at < 0 ? t->len : at;
        mx_push_any(list, (long long)text_make(t->chars + from, end - from), 1);
        if (at < 0) {
            break;
        }
        from = at + sep->len;
    }
    drop(t, flags & 1);
    drop(sep, flags & 2);
    return list;
}

/* join(list, sep): the texts of an array or trail with sep between them,
 * like Python's sep.join(list). flags: 1 = free the list, 2 = free sep. */
MxColl *mx_text_joined(MxColl *list, MxColl *sep, int flags, int line) {
    (void)line;
    MxColl *t = mx_new(MX_TEXT, 0, 0);
    for (int i = 0; i < list->len; i++) {
        if (i > 0) {
            text_append(t, sep->chars, sep->len);
        }
        MxColl *e = (MxColl *)list->values[i];
        if (e != NULL) {
            text_append(t, e->chars, e->len);
        }
    }
    if (flags & 1) {
        mx_free(list);
    }
    drop(sep, flags & 2);
    return t;
}
