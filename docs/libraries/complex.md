# complex: complex numbers

Complex numbers `a + bi`: arithmetic, size and angle, `exp`, `log`,
square roots, powers, `sin` and `cos`, and second-degree equations whose
solutions aren't real. It fetches [math](math.md).

Source: [`lib/complex.rax`](../../lib/complex.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch complex` at the top of a
file makes every cell available as `complex.<cell>`.

```
fetch complex;                              ## then complex.<name>

## making and showing (z.re and z.im are the parts)
Complex complex.of(f64 re, f64 im);         ## of(3.0, 4.0) is 3 + 4i
Complex complex.polar(f64 size, f64 angle);
Complex complex.i();
text    complex.show(Complex z);            ## "3 + 4i"

## arithmetic
Complex complex.add(a, b); complex.sub(a, b); complex.mul(a, b); complex.div(a, b);
Complex complex.scale(Complex z, f64 k);   complex.conj(Complex z);
f64     complex.size(z);                    ## |z|
f64     complex.arg(z);                     ## the angle, -PI to PI
flag    complex.close(a, b, f64 tolerance);

## functions
Complex complex.exp(z); complex.log(z); complex.sqrt(z); complex.sin(z); complex.cos(z);
Complex complex.power(Complex z, i32 n);    ## whole power, also negative
Complex complex.pow(Complex z, f64 p);

## equations
Pair    complex.quad(f64 a, f64 b, f64 c);  ## .z1 and .z2
Complex complex.root(Complex z, i32 n, i32 k); ## the k-th n-th root
```

## Reference

```
fetch complex;
fetch math;

cell i32 main() {
    complex.Complex z = complex.of(3.0, 4.0);
    print(complex.show(complex.mul(z, z)));
    print(complex.size(z));
    print(complex.show(complex.exp(complex.of(0.0, math.PI))));
    complex.Pair r = complex.quad(1.0, 2.0, 5.0);
    print("${complex.show(r.z1)} and ${complex.show(r.z2)}");
}
```

```output
-7 + 24i
5.0
-1
-1 + 2i and -1 - 2i
```

A `complex.Complex` has `re` and `im`. Angles are in radians.

| Cell | Gives |
|---|---|
| `complex.of(re, im)` `complex.polar(r, angle)` `complex.i()` | a complex number |
| `complex.show(z)` | `"3 + 4i"`, `"-2i"`, `"1.5"`, `"2 - i"` |
| `complex.add(a, b)` `complex.sub(a, b)` `complex.mul(a, b)` `complex.div(a, b)` | arithmetic |
| `complex.scale(z, k)` `complex.conj(z)` | times an `f64`; the conjugate |
| `complex.size(z)` `complex.arg(z)` | the size `|z|`; the angle, from -PI to PI |
| `complex.exp(z)` `complex.log(z)` `complex.sqrt(z)` | e^z, the natural logarithm, the square root (main branch) |
| `complex.power(z, n)` `complex.pow(z, p)` | `z` to a whole power (also negative); to an `f64` power |
| `complex.sin(z)` `complex.cos(z)` | sine and cosine |
| `complex.close(a, b, tolerance)` | 1 when they differ by at most `tolerance` |
| `complex.quad(a, b, c)` | both solutions of `ax^2 + bx + c = 0`, also complex ones: a `complex.Pair` (`z1`, `z2`) |
| `complex.root(z, n, k)` | the `k`-th of the `n` n-th roots of `z` |
