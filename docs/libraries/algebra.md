# algebra: polynomials and functions

Polynomials worked on exactly, and any function worked on numerically.
Write a polynomial as text (`algebra.poly("3x^2 - 1")`), then derive,
integrate, add, multiply or solve it; or pass any cell that takes and
gives an `f64` to find its slope, zeros and area. It fetches
[math](math.md).

Source: [`lib/algebra.rax`](../../lib/algebra.rax).

## Cheat sheet

The type before each cell is what it gives. `fetch algebra` at the top of a
file makes every cell available as `algebra.<cell>`.

```
fetch algebra;                              ## then algebra.<name>

## polynomials (algebra.Poly): exact
Poly   algebra.poly(text formula);          ## poly("3x^3 - 2x + 1")
Poly   algebra.term(f64 k, i32 power);      ## term(3.0, 2) is 3x^2
text   algebra.show(Poly p);                ## "3x^3 - 2x + 1"
f64    algebra.eval(Poly p, f64 x);         ## the value at x
i32    algebra.degree(Poly p);
f64    algebra.coef(Poly p, i32 power);
Poly   algebra.add(p, q);  algebra.sub(p, q);  algebra.mul(p, q);
Poly   algebra.scale(Poly p, f64 k);
Poly   algebra.derive(Poly p);              ## 9x^2 - 2
Poly   algebra.integrate(Poly p);           ## constant 0
f64    algebra.area_of(Poly p, f64 a, f64 b);
math.Roots  algebra.zeros(Poly p);          ## degree 2 or less
math.Roots  algebra.zero_in(Poly p, f64 a, f64 b);

## functions: f is any cell f64(f64), passed by name (math.sin, square)
f64    algebra.slope(f, f64 x);             ## f'(x)
f64    algebra.bend(f, f64 x);              ## f''(x)
math.Roots  algebra.solve(f, f64 a, f64 b); ## a zero between a and b
math.Roots  algebra.newton(f, f64 guess);   ## a zero near the guess
f64    algebra.area(f, f64 a, f64 b);       ## the integral
i32    algebra.table(f, f64 a, f64 b, f64 step); ## prints x and f(x)
```

## Reference

```
fetch algebra;

cell i32 main() {
    algebra.Poly p = algebra.poly("3x^3 - 2x + 1");
    print(algebra.show(algebra.derive(p)));
    print(algebra.show(algebra.integrate(p)));
    print(algebra.eval(p, 2.0));
}
```

```output
9x^2 - 2
0.75x^4 - x^2 + x
21.0
```

### Polynomials

An `algebra.Poly` holds its terms (`algebra.Term`: a coefficient `k` and a
`power`), the highest power first. `algebra.poly(formula)` reads one from
text in `x`: `"3x^3 - 2x + 1"`, `"-0.5x^2"`, `"2*x + 4"` (spaces and `*`
may be left out). A part it can't read, like `"3x2"`, stops the program
with a runtime error that shows that part.

| Cell | Gives |
|---|---|
| `algebra.poly(formula)` | the polynomial written in `formula` |
| `algebra.term(k, power)` | the polynomial `k * x^power` |
| `algebra.show(p)` | `p` as text: `"3x^3 - 2x + 1"` (`"0"` for 0) |
| `algebra.eval(p, x)` | the value at `x` |
| `algebra.degree(p)` `algebra.coef(p, power)` | the highest power; the coefficient of `x^power` |
| `algebra.add(p, q)` `algebra.sub(p, q)` `algebra.mul(p, q)` | the sum, difference, product |
| `algebra.scale(p, k)` | every coefficient times `k` |
| `algebra.derive(p)` | the derivative, exactly |
| `algebra.integrate(p)` | the antiderivative (constant 0) |
| `algebra.area_of(p, a, b)` | the integral from `a` to `b`, exactly |
| `algebra.zeros(p)` | the zeros of a `p` of degree 2 or less, a `math.Roots` (`count` is `-1` for a higher degree) |
| `algebra.zero_in(p, a, b)` | a zero between `a` and `b`, where `p(a)` and `p(b)` have different signs (`count` 0 when they don't) |

### Functions

Any cell that takes an `f64` and gives an `f64` (a
[cell value](../reference/language.md#cells-as-values) of type `cell f64(f64)`) can be
worked on numerically:

```
fetch math;
fetch algebra;

cell f64 f(f64 x) {
    return x * x - 2.0;
}

cell i32 main() {
    print("${algebra.slope(f, 3.0)|.4}");
    math.Roots r = algebra.solve(f, 0.0, 2.0);
    print(r.x1);
    print("${algebra.area(math.sin, 0.0, math.PI)|.6}");
    algebra.table(f, 0.0, 2.0, 1.0);
}
```

```output
6.0000
1.414213562373095
2.000000
     0.000         -2.000000
     1.000         -1.000000
     2.000          2.000000
```

| Cell | Gives |
|---|---|
| `algebra.slope(f, x)` | the derivative `f'(x)` (central difference) |
| `algebra.bend(f, x)` | the second derivative `f''(x)` |
| `algebra.solve(f, a, b)` | a zero between `a` and `b` where `f(a)` and `f(b)` have different signs (bisection), a `math.Roots` with `count` 1, or 0 |
| `algebra.newton(f, x)` | a zero near the guess `x` (Newton's method): faster, but `count` 0 when it misses |
| `algebra.area(f, a, b)` | the integral from `a` to `b` (Simpson's rule, 1000 strips) |
| `algebra.table(f, a, b, step)` | prints `x` and `f(x)` from `a` to `b`; gives the number of rows |

The numeric answers are close, not exact: `slope` is good to about 9
digits, `area` exact for polynomials up to `x^3`.
