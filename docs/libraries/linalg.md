# linalg: matrices and vectors

Linear algebra with matrices and vectors of decimals: arithmetic,
determinants, inverses, systems of equations, rank, least-squares fits,
eigenvalues, and vector operations such as dot and cross products. Write
a matrix as text: `linalg.matrix("1 2; 3 4")`. It fetches [math](math.md),
and [stats](stats.md) uses its vectors as data.

Source: [`lib/linalg.rax`](../../lib/linalg.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch linalg` at the top of a
file makes every cell available as `linalg.<cell>`.

```
fetch linalg;                               ## then linalg.<name>

## making (a vector is a matrix with one column)
Matrix linalg.matrix(text rows);            ## matrix("1 2; 3 4")
Matrix linalg.vec(text numbers);            ## vec("1 2 3")
Matrix linalg.vec2(f64 x, f64 y);   linalg.vec3(f64 x, f64 y, f64 z);
Matrix linalg.zeros(i32 rows, i32 cols);   linalg.identity(i32 n);

## reading and changing (rows and columns count from 0)
f64    linalg.at(Matrix m, i32 r, i32 c);
i32    linalg.put(Matrix m, i32 r, i32 c, f64 v); ## changes m
f64    linalg.item(Matrix v, i32 i);
i32    linalg.size(Matrix m);               ## how many numbers
Matrix linalg.row(m, i32 r);   linalg.column(m, i32 c);
text   linalg.show(Matrix m);               ## a row a line
i32    m.rows    m.cols;                    ## fields

## arithmetic
Matrix linalg.add(a, b); linalg.sub(a, b); linalg.mul(a, b);
Matrix linalg.scale(Matrix m, f64 k);   linalg.power(Matrix m, i32 n);
Matrix linalg.transpose(Matrix m);
flag   linalg.close(a, b, f64 tolerance);

## square matrices and equations
f64    linalg.det(m);   linalg.trace(m);
i32    linalg.rank(m);
Matrix linalg.inverse(Matrix m);
Matrix linalg.solve(Matrix a, Matrix b);    ## x with a x = b
Matrix linalg.least_squares(Matrix a, Matrix b);
Matrix linalg.eigenvalues(Matrix m);        ## biggest first (real ones)
Eigen  linalg.dominant(Matrix m);           ## .value and .vector

## vectors
f64    linalg.dot(a, b);   linalg.norm(v);   linalg.angle(a, b);
Matrix linalg.cross(a, b); linalg.unit(v);   linalg.project(a, b);
```

## Reference

```
fetch linalg;

cell i32 main() {
    linalg.Matrix a = linalg.matrix("2 1; 1 3");
    print(linalg.det(a));
    print(linalg.show(linalg.inverse(a)));
    linalg.Matrix x = linalg.solve(a, linalg.vec("3 5"));
    print(linalg.show(linalg.transpose(x)));
    print(linalg.show(linalg.transpose(linalg.eigenvalues(a))));
}
```

```output
5.0
[ 0.6  -0.2]
[-0.2   0.4]
[0.8  1.4]
[3.618033988749895  1.3819660112501055]
```

A `linalg.Matrix` has `rows`, `cols` and the numbers, row after row (in
`at`, a `trail(linalg.Entry)`, since collections hold no `f64`s). A vector
is a matrix with one column. Rows and columns count from 0. Every cell
gives a new matrix and leaves its arguments as they were; only `put`
changes one. A size that doesn't fit (adding a 2x2 to a 3x3, the inverse
of a matrix that has none) stops the program with
`[RUNTIME ERROR - linalg.<cell>: ...]`.

| Cell | Gives |
|---|---|
| `linalg.matrix(text)` | a matrix written as text: rows split by `;`, numbers by spaces or commas: `"1 2; 3 4"` |
| `linalg.vec(text)` `linalg.vec2(x, y)` `linalg.vec3(x, y, z)` | a vector: `vec("1 2 3")` |
| `linalg.zeros(rows, cols)` `linalg.identity(n)` | all zeros; the n x n identity |
| `linalg.at(m, r, c)` `linalg.put(m, r, c, v)` | read one number; change one (changes `m`) |
| `linalg.item(v, i)` `linalg.size(m)` | number `i` of a vector; how many numbers |
| `linalg.row(m, r)` `linalg.column(m, c)` | one row (1 x cols) or column (a vector) |
| `linalg.show(m)` | the matrix as text, a row a line, columns lined up |
| `linalg.add(a, b)` `linalg.sub(a, b)` `linalg.scale(m, k)` | sum, difference, every number times `k` |
| `linalg.mul(a, b)` `linalg.power(m, n)` | the matrix product; `m` times itself `n` times |
| `linalg.transpose(m)` `linalg.trace(m)` | rows as columns; the sum of the diagonal |
| `linalg.det(m)` `linalg.inverse(m)` `linalg.rank(m)` | determinant, inverse, rank (Gaussian elimination with pivoting) |
| `linalg.solve(a, b)` | the `x` with `a x = b`: a system of linear equations |
| `linalg.least_squares(a, b)` | the best `x` for more equations than unknowns (a fit) |
| `linalg.close(a, b, tolerance)` | 1 when every number differs by at most `tolerance` |
| `linalg.dot(a, b)` `linalg.cross(a, b)` | dot product; cross product of 3-vectors |
| `linalg.norm(v)` `linalg.unit(v)` | the length; the same direction with length 1 |
| `linalg.angle(a, b)` `linalg.project(a, b)` | the angle between them in radians; the part of `a` along `b` |
| `linalg.eigenvalues(m)` | every eigenvalue, biggest first (QR algorithm; real eigenvalues only, so any symmetric matrix) |
| `linalg.dominant(m)` | the biggest eigenvalue and its eigenvector, a `linalg.Eigen` (`value`, `vector`), by power iteration |
