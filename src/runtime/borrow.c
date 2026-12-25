/* borrow.c: keeping an element alive while it is in use.
 *
 * A cell that gets t[i] (or a collection in it, like t[i].path) shares it
 * with t, and so does a repeat loop that goes through t[i].path. The
 * cell, or the loop's body, may take that element out of t (pull, or a
 * new value for t), and then t frees it. So the generated code borrows
 * the element meanwhile: mx_borrow before the call or the loop,
 * mx_give_back after it. mx_free of a borrowed value only marks it; the
 * last mx_give_back frees it.
 *
 * A value's `borrows` counts them in steps of 2. Its lowest bit is that
 * mark: the owner has let go. */

#include "runtime.h"

/* How many values are borrowed right now, in the whole program. */
static int borrowed;

static int *borrows_of(MxColl *c) {
    return c->kind == MX_SHAPE ? &((MxShape *)c)->borrows : &c->borrows;
}

/* Gives c back, so the generated code can use it as the argument. */
MxColl *mx_borrow(MxColl *c) {
    *borrows_of(c) += 2;
    borrowed++;
    return c;
}

void mx_give_back(MxColl *c) {
    int *borrows = borrows_of(c);
    *borrows -= 2;
    borrowed--;
    if (*borrows == 1) {               /* freed meanwhile: do it now */
        *borrows = 0;
        mx_free(c);
    }
}

/* Is s, or a text, collection or shape somewhere in it, borrowed? */
static int any_borrowed(MxShape *s) {
    if (s->borrows) {
        return 1;
    }
    for (int k = 0; k < s->info->count; k++) {
        int kind = s->info->fields[k].kind;
        MxColl *c = (MxColl *)s->f[k];
        if (kind == MX_FIELD_SHAPE) {
            if (any_borrowed((MxShape *)c)) {
                return 1;
            }
        } else if (kind == MX_FIELD_TEXT || kind == MX_FIELD_COLL) {
            if (c->borrows) {
                return 1;
            }
            for (int i = 0; c->shape != NULL && i < places(c); i++) {
                if (!is_dead(c, i) && any_borrowed((MxShape *)c->values[i])) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* A shape pull takes out of a collection gets a new owner, who may change
 * it. Whoever still borrows it (or something in it) must keep seeing the
 * old one, so then the new owner gets a copy. */
MxShape *own_pulled(MxShape *s) {
    if (borrowed == 0 || !any_borrowed(s)) {
        return s;
    }
    MxShape *copy = mx_shape_copy(s);
    mx_free((MxColl *)s);
    return copy;
}
